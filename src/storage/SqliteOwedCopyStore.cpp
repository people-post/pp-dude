#include "storage/SqliteOwedCopyStore.h"

#include "storage/SqliteChatStoreGate.h"

#include <sqlite3.h>

#include <functional>
#include <memory>
#include <utility>
#include "storage/types/Names.h"

namespace pp::dude::storage {

namespace {

constexpr const char* kSchemaSql = R"SQL(
CREATE TABLE IF NOT EXISTS owed_copies (
  account_id TEXT NOT NULL,
  device TEXT NOT NULL,
  group_id TEXT NOT NULL,
  message_id TEXT NOT NULL,
  sent_at INTEGER NOT NULL,
  PRIMARY KEY (account_id, device, message_id)
);
CREATE INDEX IF NOT EXISTS owed_copies_sent_at ON owed_copies (sent_at);
)SQL";

// Newest first, as the port orders them: by time, then message id, account and device.
constexpr const char* kNewestFirst = "ORDER BY sent_at DESC, message_id DESC, account_id DESC, device DESC";

struct DbCloser {
  void operator()(sqlite3* db) const { sqlite3_close(db); }
};

struct StmtCloser {
  void operator()(sqlite3_stmt* stmt) const { sqlite3_finalize(stmt); }
};

using Stmt = std::unique_ptr<sqlite3_stmt, StmtCloser>;

std::string ColumnText(sqlite3_stmt* stmt, const int column) {
  const unsigned char* text = sqlite3_column_text(stmt, column);
  return text ? reinterpret_cast<const char*>(text) : std::string();
}

bool Exec(sqlite3* db, const char* sql) {
  return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

Stmt Prepare(sqlite3* db, const std::string& sql) {
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db, sql.c_str(), -1, &raw, nullptr) != SQLITE_OK) {
    sqlite3_finalize(raw);
    return nullptr;
  }
  return Stmt(raw);
}

void BindText(sqlite3_stmt* stmt, const int n, const std::string& text) {
  sqlite3_bind_text(stmt, n, text.c_str(), -1, SQLITE_TRANSIENT);
}

} // namespace

SqliteOwedCopyStore::SqliteOwedCopyStore(std::string profile_db_path) : profile_db_path_(std::move(profile_db_path)) {}

Roe<sqlite3*> SqliteOwedCopyStore::OpenDb() const {
  if (auto gate = chat_store_gate::RequireOpen(profile_db_path_); !gate) {
    return gate.error();
  }
  sqlite3* db = nullptr;
  if (sqlite3_open(profile_db_path_.c_str(), &db) != SQLITE_OK) {
    sqlite3_close(db);
    return Error("Failed to open profile.db for owed copies");
  }
  sqlite3_busy_timeout(db, 5000);
  // The table once per opening of the file (a reset or a recovery makes the file again), not on every open.
  const uint64_t generation = chat_store_gate::OpenGeneration(profile_db_path_);
  if (schema_generation_.load() != generation) {
    char* err = nullptr;
    if (sqlite3_exec(db, kSchemaSql, nullptr, nullptr, &err) != SQLITE_OK) {
      const std::string message = err ? err : "owed_copies schema failed";
      sqlite3_free(err);
      sqlite3_close(db);
      return Error(message);
    }
    schema_generation_.store(generation);
  }
  return db;
}

Roe<void> SqliteOwedCopyStore::Put(const OwedCopy& copy) const {
  if (copy.account_id.empty() || copy.device.empty() || copy.message_id.empty()) {
    return Error("an owed copy names its account, device and message");
  }
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  // The row and the cuts to the newest in one step: no reader sees more than the most.
  if (!Exec(db.get(), "BEGIN IMMEDIATE")) {
    return Error("owed_copies put could not begin");
  }
  const auto step = [&](const std::string& sql, const std::function<void(sqlite3_stmt*)>& bind) {
    const Stmt stmt = Prepare(db.get(), sql);
    if (!stmt) {
      return false;
    }
    bind(stmt.get());
    return sqlite3_step(stmt.get()) == SQLITE_DONE;
  };
  // A row kept already stays as it is, whatever `sent_at` says. Then, of that device, all but the newest go; then of
  // all rows.
  const bool kept =
      step(
          "INSERT OR IGNORE INTO owed_copies (account_id, device, group_id, message_id, sent_at) "
          "VALUES (?1, ?2, ?3, ?4, ?5)",
          [&](sqlite3_stmt* stmt) {
            BindText(stmt, 1, copy.account_id);
            BindText(stmt, 2, copy.device);
            BindText(stmt, 3, copy.group_id);
            BindText(stmt, 4, copy.message_id);
            sqlite3_bind_int64(stmt, 5, copy.sent_at);
          }) &&
      step(
          std::string("DELETE FROM owed_copies WHERE rowid IN (SELECT rowid FROM owed_copies WHERE account_id = ?1 AND "
                      "device = ?2 ") +
              kNewestFirst + " LIMIT -1 OFFSET ?3)",
          [&](sqlite3_stmt* stmt) {
            BindText(stmt, 1, copy.account_id);
            BindText(stmt, 2, copy.device);
            sqlite3_bind_int64(stmt, 3, static_cast<sqlite3_int64>(kMaxOwedToDevice));
          }) &&
      step(std::string("DELETE FROM owed_copies WHERE rowid IN (SELECT rowid FROM owed_copies ") + kNewestFirst +
               " LIMIT -1 OFFSET ?1)",
           [&](sqlite3_stmt* stmt) { sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(kMaxOwedCopies)); });
  if (!kept) {
    (void)Exec(db.get(), "ROLLBACK");
    return Error("owed_copies put failed");
  }
  if (!Exec(db.get(), "COMMIT")) {
    (void)Exec(db.get(), "ROLLBACK");
    return Error("owed_copies put could not commit");
  }
  return {};
}

Roe<std::vector<OwedCopy>> SqliteOwedCopyStore::ListFor(const std::string& account_id) const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  const Stmt stmt = Prepare(db.get(),
                            "SELECT account_id, device, group_id, message_id, sent_at FROM owed_copies "
                            "WHERE account_id = ?1 ORDER BY sent_at, message_id, device");
  if (!stmt) {
    return Error("owed_copies list prepare failed");
  }
  BindText(stmt.get(), 1, account_id);
  std::vector<OwedCopy> rows;
  int rc = SQLITE_ROW;
  while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
    rows.push_back({.account_id = ColumnText(stmt.get(), 0),
                    .device = ColumnText(stmt.get(), 1),
                    .group_id = ColumnText(stmt.get(), 2),
                    .message_id = ColumnText(stmt.get(), 3),
                    .sent_at = sqlite3_column_int64(stmt.get(), 4)});
  }
  if (rc != SQLITE_DONE) {
    return Error("owed_copies list failed");
  }
  return rows;
}

Roe<std::vector<std::string>> SqliteOwedCopyStore::ListAccounts() const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  const Stmt stmt = Prepare(db.get(), "SELECT DISTINCT account_id FROM owed_copies ORDER BY account_id");
  if (!stmt) {
    return Error("owed_copies accounts prepare failed");
  }
  std::vector<std::string> accounts;
  int rc = SQLITE_ROW;
  while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
    accounts.push_back(ColumnText(stmt.get(), 0));
  }
  if (rc != SQLITE_DONE) {
    return Error("owed_copies accounts failed");
  }
  return accounts;
}

Roe<void> SqliteOwedCopyStore::Forget(const OwedCopy& copy) const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  const Stmt stmt =
      Prepare(db.get(), "DELETE FROM owed_copies WHERE account_id = ?1 AND device = ?2 AND message_id = ?3");
  if (!stmt) {
    return Error("owed_copies forget prepare failed");
  }
  BindText(stmt.get(), 1, copy.account_id);
  BindText(stmt.get(), 2, copy.device);
  BindText(stmt.get(), 3, copy.message_id);
  if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
    return Error("owed_copies forget failed");
  }
  return {};
}

Roe<void> SqliteOwedCopyStore::ForgetBefore(const int64_t before_ms) const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  const Stmt stmt = Prepare(db.get(), "DELETE FROM owed_copies WHERE sent_at < ?1");
  if (!stmt) {
    return Error("owed_copies prune prepare failed");
  }
  sqlite3_bind_int64(stmt.get(), 1, before_ms);
  if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
    return Error("owed_copies prune failed");
  }
  return {};
}

} // namespace pp::dude::storage
