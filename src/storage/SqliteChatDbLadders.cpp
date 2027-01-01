#include "storage/SqliteChatDbLadders.h"

#include "storage/SqliteCallSessionStore.h"
#include "storage/SqliteGroupRosterStore.h"
#include "storage/SqlitePeerSessionStore.h"
#include "storage/SqliteThreadLocalPrefsStore.h"
#include "storage/SqliteThreadSchema.h"
#include "common/Utilities.h"

#include <sqlite3.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {

namespace {

Roe<void> CreateProfileDb(const SqliteMigrationContext& context) {
  sqlite3* db = context.db;
  if (auto schema = SqliteThreadExecSql(db, kSqliteThreadProfileSchemaV1); !schema) {
    return schema.error();
  }
  if (auto groups = SqliteGroupRosterStore::EnsureSchema(db); !groups) {
    return groups.error();
  }
  if (auto prefs = SqliteThreadLocalPrefsStore::EnsureSchema(db); !prefs) {
    return prefs.error();
  }
  if (auto sessions = SqlitePeerSessionStore::EnsureSchema(db); !sessions) {
    return sessions.error();
  }
  return SqliteCallSessionStore::EnsureSchema(db);
}

/**
 * thread.db 4 → 5: `messages.relays` (a JSON array of relay keys; NULL: none known). Every row of a version-4 file
 * has none.
 */
Roe<void> AddMessageRelaysColumn(const SqliteMigrationContext& context) {
  auto has = SqliteColumnExists(context.db, "messages", "relays");
  if (!has) {
    return has.error();
  }
  if (*has) {
    return {};
  }
  return SqliteThreadExecSql(context.db, "ALTER TABLE messages ADD COLUMN relays TEXT;");
}

/**
 * profile.db 9 → 10: `call_participants.removal_n` (MC007: odd removed, even let back in, 0 neither). Every row of a
 * version-9 file has 0; comms counts a `removed` row stored with 0 as 1.
 */
Roe<void> AddCallRemovalCountColumn(const SqliteMigrationContext& context) {
  auto has = SqliteColumnExists(context.db, "call_participants", "removal_n");
  if (!has) {
    return has.error();
  }
  if (*has) {
    return {};
  }
  return SqliteThreadExecSql(context.db,
                             "ALTER TABLE call_participants ADD COLUMN removal_n INTEGER NOT NULL DEFAULT 0;");
}

/**
 * profile.db 10 → 11 (OT003): the chats' places kept from before a place was held to this device's clock keep the
 * order they have, a place ahead of now held to now. From the top down, each place ahead of now, or not below the one
 * above it, goes to just below that one (the first to now); the walk stops at the first place below all of that. Once
 * per file: from this version on no place is written ahead of the clock, so a later start, with its clock right or
 * not, writes none.
 */
Roe<void> HoldThreadPlacesToNow(const SqliteMigrationContext& context) {
  sqlite3* db = context.db;
  std::vector<std::pair<int64_t, int64_t>> held; // (rowid, place)
  sqlite3_stmt* read = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT rowid, updated_at FROM threads ORDER BY updated_at DESC, rowid ASC;", -1, &read,
                         nullptr) != SQLITE_OK) {
    sqlite3_finalize(read);
    return Error("profile.db: the chats' places could not be read");
  }
  int64_t cap = util::NowUnixMs();
  while (sqlite3_step(read) == SQLITE_ROW) {
    if (sqlite3_column_int64(read, 1) <= cap) {
      break;
    }
    held.emplace_back(sqlite3_column_int64(read, 0), cap);
    --cap;
  }
  sqlite3_finalize(read);
  sqlite3_stmt* write = nullptr;
  if (sqlite3_prepare_v2(db, "UPDATE threads SET updated_at = ? WHERE rowid = ?;", -1, &write, nullptr) != SQLITE_OK) {
    sqlite3_finalize(write);
    return Error("profile.db: the chats' places could not be held");
  }
  for (const auto& [rowid, place] : held) {
    sqlite3_reset(write);
    sqlite3_bind_int64(write, 1, place);
    sqlite3_bind_int64(write, 2, rowid);
    if (sqlite3_step(write) != SQLITE_DONE) {
      sqlite3_finalize(write);
      return Error("profile.db: a chat's place could not be held");
    }
  }
  sqlite3_finalize(write);
  return {};
}

std::filesystem::path ResetNotePath(const std::string& profile_data_dir) {
  return std::filesystem::path(profile_data_dir) / "chat_store_reset";
}

} // namespace

const SqliteSchemaLadder& ProfileDbLadder() {
  static const SqliteSchemaLadder ladder{
      "profile.db",
      kSqliteThreadProfileFloorVersion,
      kSqliteThreadProfileUserVersion,
      CreateProfileDb,
      {
          {9, AddCallRemovalCountColumn},
          {10, HoldThreadPlacesToNow},
      },
  };
  return ladder;
}

const SqliteSchemaLadder& ThreadDbLadder() {
  static const SqliteSchemaLadder ladder{
      "thread.db",
      kSqliteThreadFloorVersion,
      kSqliteThreadUserVersion,
      [](const SqliteMigrationContext& context) { return SqliteThreadExecSql(context.db, kSqliteThreadSchemaV2); },
      {
          {4, AddMessageRelaysColumn},
      },
  };
  return ladder;
}

Roe<std::vector<PeerSessionRecord>> ReadSessionsKeptBelowFloor(sqlite3* old_db) {
  auto stored = SqlitePeerSessionStore::ReadStored(old_db);
  if (!stored) {
    return stored.error();
  }
  return SessionsAChatResetKeeps(std::move(*stored));
}

Roe<void> WriteSessionsKeptBelowFloor(sqlite3* new_db, const std::vector<PeerSessionRecord>& kept) {
  if (auto begun = SqliteThreadExecSql(new_db, "BEGIN IMMEDIATE;"); !begun) {
    return begun.error();
  }
  for (const PeerSessionRecord& sealed : kept) {
    if (auto written = SqlitePeerSessionStore::WriteStored(new_db, sealed); !written) {
      (void)SqliteThreadExecSql(new_db, "ROLLBACK;");
      return written.error();
    }
  }
  if (auto committed = SqliteThreadExecSql(new_db, "COMMIT;"); !committed) {
    (void)SqliteThreadExecSql(new_db, "ROLLBACK;");
    return committed.error();
  }
  return {};
}

std::optional<ChatStoreProblem> ChatStoreProblemFor(const Roe<SqliteLadderOutcome>& outcome) {
  if (!outcome) {
    return ChatStoreProblem::NotUpgraded;
  }
  if (*outcome == SqliteLadderOutcome::Newer) {
    return ChatStoreProblem::Newer;
  }
  return std::nullopt;
}

void NoteChatStoreReset(const std::string& profile_data_dir, const std::string& what) {
  std::ofstream out(ResetNotePath(profile_data_dir), std::ios::app);
  out << what << "\n";
}

bool TakeChatStoreResetNotice(const std::string& profile_data_dir) {
  std::error_code ec;
  return std::filesystem::remove(ResetNotePath(profile_data_dir), ec) && !ec;
}

} // namespace pp::dude::storage
