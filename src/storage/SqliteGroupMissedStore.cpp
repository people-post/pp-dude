#include "storage/SqliteGroupMissedStore.h"

#include "storage/SqliteChatStoreGate.h"

#include <sqlite3.h>

#include <memory>
#include <utility>
#include "storage/types/Names.h"

namespace pp::dude::storage {

namespace {

constexpr const char* kSchemaSql = R"SQL(
CREATE TABLE IF NOT EXISTS group_missed (
  group_id TEXT NOT NULL,
  member_identity TEXT NOT NULL,
  message_id TEXT NOT NULL,
  sent_at INTEGER NOT NULL,
  PRIMARY KEY (group_id, member_identity, message_id)
);
CREATE INDEX IF NOT EXISTS group_missed_member ON group_missed (member_identity, sent_at);
CREATE INDEX IF NOT EXISTS group_missed_sent_at ON group_missed (sent_at);
)SQL";

struct DbCloser {
  void operator()(sqlite3* db) const { sqlite3_close(db); }
};

struct StmtCloser {
  void operator()(sqlite3_stmt* stmt) const { sqlite3_finalize(stmt); }
};

std::string ColumnText(sqlite3_stmt* stmt, const int column) {
  const unsigned char* text = sqlite3_column_text(stmt, column);
  return text ? reinterpret_cast<const char*>(text) : std::string();
}

/** Runs `sql` (no rows, nothing bound) on `db`. */
bool Exec(sqlite3* db, const char* sql) {
  return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

} // namespace

SqliteGroupMissedStore::SqliteGroupMissedStore(std::string profile_db_path)
    : profile_db_path_(std::move(profile_db_path)) {}

Roe<sqlite3*> SqliteGroupMissedStore::OpenDb() const {
  if (auto gate = chat_store_gate::RequireOpen(profile_db_path_); !gate) {
    return gate.error();
  }
  sqlite3* db = nullptr;
  if (sqlite3_open(profile_db_path_.c_str(), &db) != SQLITE_OK) {
    sqlite3_close(db);
    return Error("Failed to open profile.db for missed group copies");
  }
  sqlite3_busy_timeout(db, 5000);
  // The table once per opening of the file (a reset or a recovery makes the file again), not on every open.
  const uint64_t generation = chat_store_gate::OpenGeneration(profile_db_path_);
  if (schema_generation_.load() != generation) {
    char* err = nullptr;
    if (sqlite3_exec(db, kSchemaSql, nullptr, nullptr, &err) != SQLITE_OK) {
      const std::string message = err ? err : "group_missed schema failed";
      sqlite3_free(err);
      sqlite3_close(db);
      return Error(message);
    }
    schema_generation_.store(generation);
  }
  return db;
}

Roe<void> SqliteGroupMissedStore::Write(const char* sql, const std::vector<std::string>& args) const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db.get(), sql, -1, &raw, nullptr) != SQLITE_OK) {
    sqlite3_finalize(raw);
    return Error("group_missed write prepare failed");
  }
  std::unique_ptr<sqlite3_stmt, StmtCloser> stmt(raw);
  for (size_t n = 0; n < args.size(); ++n) {
    sqlite3_bind_text(raw, static_cast<int>(n + 1), args[n].c_str(), -1, SQLITE_TRANSIENT);
  }
  if (sqlite3_step(raw) != SQLITE_DONE) {
    return Error("group_missed write failed");
  }
  return {};
}

Roe<void> SqliteGroupMissedStore::Put(const GroupMissedCopy& copy) const {
  if (copy.group_id.empty() || copy.member_identity.empty() || copy.message_id.empty()) {
    return Error("a missed copy names its group, member and message");
  }
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  // The row and the cut to the newest of its group and member in one step: no reader sees more than the most.
  if (!Exec(db.get(), "BEGIN IMMEDIATE")) {
    return Error("group_missed put could not begin");
  }
  const auto step = [&](const char* sql, const bool with_row) -> bool {
    sqlite3_stmt* raw = nullptr;
    if (sqlite3_prepare_v2(db.get(), sql, -1, &raw, nullptr) != SQLITE_OK) {
      sqlite3_finalize(raw);
      return false;
    }
    std::unique_ptr<sqlite3_stmt, StmtCloser> stmt(raw);
    sqlite3_bind_text(raw, 1, copy.group_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(raw, 2, copy.member_identity.c_str(), -1, SQLITE_TRANSIENT);
    if (with_row) {
      sqlite3_bind_text(raw, 3, copy.message_id.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_int64(raw, 4, copy.sent_at);
    } else {
      sqlite3_bind_int64(raw, 3, static_cast<sqlite3_int64>(kMaxMissedCopies));
    }
    return sqlite3_step(raw) == SQLITE_DONE;
  };
  // A row kept already stays as it is, whatever `sent_at` says.
  const bool kept =
      step(
          "INSERT OR IGNORE INTO group_missed (group_id, member_identity, message_id, sent_at) VALUES (?1, ?2, ?3, ?4)",
          true) &&
      step(
          "DELETE FROM group_missed WHERE rowid IN (SELECT rowid FROM group_missed WHERE group_id = ?1 AND "
          "member_identity = ?2 ORDER BY sent_at DESC, message_id DESC LIMIT -1 OFFSET ?3)",
          false);
  if (!kept) {
    (void)Exec(db.get(), "ROLLBACK");
    return Error("group_missed put failed");
  }
  if (!Exec(db.get(), "COMMIT")) {
    (void)Exec(db.get(), "ROLLBACK");
    return Error("group_missed put could not commit");
  }
  return {};
}

Roe<std::vector<GroupMissedCopy>> SqliteGroupMissedStore::ListFor(const std::string& member_identity) const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db.get(),
                         "SELECT group_id, member_identity, message_id, sent_at FROM group_missed "
                         "WHERE member_identity = ?1 ORDER BY sent_at, message_id",
                         -1, &raw, nullptr) != SQLITE_OK) {
    sqlite3_finalize(raw);
    return Error("group_missed list prepare failed");
  }
  std::unique_ptr<sqlite3_stmt, StmtCloser> stmt(raw);
  sqlite3_bind_text(raw, 1, member_identity.c_str(), -1, SQLITE_TRANSIENT);
  std::vector<GroupMissedCopy> rows;
  int rc = SQLITE_ROW;
  while ((rc = sqlite3_step(raw)) == SQLITE_ROW) {
    rows.push_back({.group_id = ColumnText(raw, 0),
                    .member_identity = ColumnText(raw, 1),
                    .message_id = ColumnText(raw, 2),
                    .sent_at = sqlite3_column_int64(raw, 3)});
  }
  if (rc != SQLITE_DONE) {
    return Error("group_missed list failed");
  }
  return rows;
}

Roe<std::vector<std::string>> SqliteGroupMissedStore::ListMembers() const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db.get(), "SELECT DISTINCT member_identity FROM group_missed ORDER BY member_identity", -1,
                         &raw, nullptr) != SQLITE_OK) {
    sqlite3_finalize(raw);
    return Error("group_missed members prepare failed");
  }
  std::unique_ptr<sqlite3_stmt, StmtCloser> stmt(raw);
  std::vector<std::string> members;
  int rc = SQLITE_ROW;
  while ((rc = sqlite3_step(raw)) == SQLITE_ROW) {
    members.push_back(ColumnText(raw, 0));
  }
  if (rc != SQLITE_DONE) {
    return Error("group_missed members failed");
  }
  return members;
}

Roe<void> SqliteGroupMissedStore::Forget(const GroupMissedCopy& copy) const {
  return Write("DELETE FROM group_missed WHERE group_id = ?1 AND member_identity = ?2 AND message_id = ?3",
               {copy.group_id, copy.member_identity, copy.message_id});
}

Roe<void> SqliteGroupMissedStore::ForgetMember(const std::string& group_id, const std::string& member_identity) const {
  if (group_id.empty() || member_identity.empty()) {
    return Error("no group or member named");
  }
  return Write("DELETE FROM group_missed WHERE group_id = ?1 AND member_identity = ?2", {group_id, member_identity});
}

Roe<void> SqliteGroupMissedStore::ForgetGroup(const std::string& group_id) const {
  if (group_id.empty()) {
    return Error("no group named");
  }
  return Write("DELETE FROM group_missed WHERE group_id = ?1", {group_id});
}

Roe<void> SqliteGroupMissedStore::ForgetBefore(const int64_t before_ms) const {
  std::lock_guard lock(mutex_);
  auto opened = OpenDb();
  if (!opened) {
    return opened.error();
  }
  std::unique_ptr<sqlite3, DbCloser> db(*opened);
  sqlite3_stmt* raw = nullptr;
  if (sqlite3_prepare_v2(db.get(), "DELETE FROM group_missed WHERE sent_at < ?1", -1, &raw, nullptr) != SQLITE_OK) {
    sqlite3_finalize(raw);
    return Error("group_missed prune prepare failed");
  }
  std::unique_ptr<sqlite3_stmt, StmtCloser> stmt(raw);
  sqlite3_bind_int64(raw, 1, before_ms);
  if (sqlite3_step(raw) != SQLITE_DONE) {
    return Error("group_missed prune failed");
  }
  return {};
}

} // namespace pp::dude::storage
