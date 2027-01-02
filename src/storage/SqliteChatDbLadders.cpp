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
 * thread.db 5 → 6: `messages.received_at`, when this device got the message. Every row of a version-5 file has 0: a
 * row kept from before, whose time of receipt is its `timestamp` held to now (MessageGotMs).
 */
Roe<void> AddMessageReceivedAtColumn(const SqliteMigrationContext& context) {
  auto has = SqliteColumnExists(context.db, "messages", "received_at");
  if (!has) {
    return has.error();
  }
  if (*has) {
    return {};
  }
  return SqliteThreadExecSql(context.db, "ALTER TABLE messages ADD COLUMN received_at INTEGER NOT NULL DEFAULT 0;");
}

/** A mentions table of a version-10 file: its one time (`created_at`, the message's) becomes both, got held to now. */
Roe<void> GiveMentionsTheirTwoTimes(sqlite3* db, const std::string& table, const int64_t now_ms) {
  auto exists = SqliteTableExists(db, table);
  if (!exists) {
    return exists.error();
  }
  if (!*exists) {
    return {}; // made with today's shape when first used
  }
  auto has_sent = SqliteColumnExists(db, table, "sent_at");
  if (!has_sent) {
    return has_sent.error();
  }
  if (!*has_sent) {
    const std::string rename = "ALTER TABLE " + table + " RENAME COLUMN created_at TO sent_at;";
    if (auto renamed = SqliteThreadExecSql(db, rename.c_str()); !renamed) {
      return renamed.error();
    }
  }
  auto has_received = SqliteColumnExists(db, table, "received_at");
  if (!has_received) {
    return has_received.error();
  }
  if (*has_received) {
    return {};
  }
  const std::string add = "ALTER TABLE " + table + " ADD COLUMN received_at INTEGER NOT NULL DEFAULT 0; UPDATE " +
                          table + " SET received_at = MIN(sent_at, " + std::to_string(now_ms) + ");";
  return SqliteThreadExecSql(db, add.c_str());
}

/**
 * profile.db 10 → 11: `threads.last_sent_at`, kept as the chat's `updated_at` (a version-10 file's one time of the
 * chat's last message, never ahead of the clock); a mention's two times.
 */
Roe<void> AddSentTimes(const SqliteMigrationContext& context) {
  auto has = SqliteColumnExists(context.db, "threads", "last_sent_at");
  if (!has) {
    return has.error();
  }
  if (!*has) {
    if (auto added = SqliteThreadExecSql(context.db,
                                         "ALTER TABLE threads ADD COLUMN last_sent_at INTEGER NOT NULL DEFAULT 0; "
                                         "UPDATE threads SET last_sent_at = updated_at;");
        !added) {
      return added.error();
    }
  }
  const int64_t now_ms = util::NowUnixMs();
  for (const char* table : {"thread_mentions", "thread_mentions_read"}) {
    if (auto given = GiveMentionsTheirTwoTimes(context.db, table, now_ms); !given) {
      return given.error();
    }
  }
  return {};
}

/**
 * profile.db 11 → 12: `chat_targets.history_floor_seq`, a private chat's floor at the target's epoch (as a signed 64-bit
 * value, the way the store keeps numbers). Every row of a version-11 file has 0; a floor an earlier clear left in the
 * chat's receive state still counts (SqliteThreadStore::GetPeerSyncState takes the higher of the two).
 */
Roe<void> AddChatTargetFloorColumn(const SqliteMigrationContext& context) {
  auto has = SqliteColumnExists(context.db, "chat_targets", "history_floor_seq");
  if (!has) {
    return has.error();
  }
  if (*has) {
    return {};
  }
  return SqliteThreadExecSql(context.db,
                             "ALTER TABLE chat_targets ADD COLUMN history_floor_seq INTEGER NOT NULL DEFAULT 0;");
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
          {10, AddSentTimes},
          {11, AddChatTargetFloorColumn},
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
          {5, AddMessageReceivedAtColumn},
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
