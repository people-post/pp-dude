#pragma once

#include "common/Error.h"

#include <cstddef>
#include <filesystem>
#include <string>

#include "storage/types/Names.h"

struct sqlite3;

namespace pp::dude::storage {

/**
 * profile.db / thread.db `user_version`: this build's schema, and the floor — the oldest still migrated (D102,
 * D104; DATA_LAYOUT § Schema versions). Release 1 starts clean (release-compatibility RC017: every tester
 * reinstalls), so each floor is release 1's schema and no step from before it is kept. A change to a table's shape
 * is a step of the ladder (SqliteChatDbLadders.h): bump the version, add the step, keep the floor unless a milestone
 * moves it.
 */
// 9: the signed-format cutover (release-compatibility SIGNED_FORMATS § 2.4–2.5): roster statements and changes v4 /
// v2, relay grants v2 (`relay_grants.ext_b64`). A milestone: the floor moves with it, and an older file starts clean.
// 10: `call_participants.removal_n`, a guest's removals from a call (MC007; CallParticipant::removal_n). Step 9 → 10.
// 11: `threads.last_sent_at` (Thread::last_sent_at), and a mention's two times (`thread_mentions` and
// `thread_mentions_read`: `received_at`, `sent_at`, IThreadMentionsStore::Mention). Step 10 → 11.
// 12: `chat_targets.history_floor_seq`, a private chat's floor at the target's epoch (IThreadSync::GetPeerSyncState).
// Step 11 → 12.
inline constexpr int kSqliteThreadProfileUserVersion = 12;
inline constexpr int kSqliteThreadProfileFloorVersion = 9;
// thread.db 5: `messages.relays`, the relays that carried a message (ThreadMessage::relays). Step 4 → 5 adds it.
// 6: `messages.received_at`, when this device got the message (ThreadMessage::received_at). Step 5 → 6 adds it.
inline constexpr int kSqliteThreadUserVersion = 6;
inline constexpr int kSqliteThreadFloorVersion = 4;

inline constexpr const char* kSqliteThreadMessageSelectColumns =
    "id, display_order, sender_contact_id, content_enc, content_type, control_type, timestamp, relay_visible, "
    "delivery, transport, sender_seq, session_epoch, target_message_id, generation, seq_owner_contact_id, "
    "ai_invoke_mode, sender_device, relays, received_at";

inline constexpr const char* kSqliteThreadProfileSchemaV1 = R"sql(
CREATE TABLE IF NOT EXISTS threads (
  id TEXT PRIMARY KEY,
  kind TEXT NOT NULL,
  channel TEXT NOT NULL DEFAULT '',
  group_id TEXT,
  peer_identity_kind TEXT,
  peer_identity_value TEXT,
  title TEXT NOT NULL,
  local_title TEXT NOT NULL DEFAULT '',
  participant_contact_ids TEXT NOT NULL,
  preview_enc BLOB,
  updated_at INTEGER NOT NULL,
  last_sent_at INTEGER NOT NULL DEFAULT 0,
  unread_count INTEGER NOT NULL DEFAULT 0,
  session_epoch INTEGER,
  listed INTEGER NOT NULL DEFAULT 1
);
CREATE INDEX IF NOT EXISTS idx_threads_updated ON threads(updated_at DESC);
CREATE INDEX IF NOT EXISTS idx_threads_direct ON threads(kind, channel, peer_identity_kind, peer_identity_value);

CREATE TABLE IF NOT EXISTS outbox (
  message_id TEXT PRIMARY KEY,
  thread_id TEXT NOT NULL,
  delivery TEXT NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_outbox_thread ON outbox(thread_id);
CREATE INDEX IF NOT EXISTS idx_outbox_updated ON outbox(updated_at ASC);

CREATE TABLE IF NOT EXISTS chat_targets (
  peer_identity_kind TEXT NOT NULL,
  peer_identity_value TEXT NOT NULL,
  channel TEXT NOT NULL,
  participant_contact_id TEXT,
  local_thread_id TEXT NOT NULL,
  session_epoch INTEGER NOT NULL DEFAULT 1,
  next_outgoing_seq INTEGER NOT NULL DEFAULT 1,
  master_psk_b64 TEXT,
  psk_fingerprint TEXT,
  psk_verified_at INTEGER,
  retired_psks_json TEXT,
  key_scope TEXT NOT NULL DEFAULT 'account',
  thread_kem_pk_b64 TEXT,
  thread_kem_sk_b64 TEXT,
  peer_thread_kem_pk_b64 TEXT,
  last_psk_rotate_at INTEGER,
  psk_rotate_msg_count INTEGER NOT NULL DEFAULT 0,
  last_rotation_id TEXT,
  auto_key_session_id TEXT,
  auto_key_init_pending TEXT,
  auto_key_peer_heard_ms INTEGER,
  restart_pending INTEGER NOT NULL DEFAULT 0,
  history_floor_seq INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (peer_identity_kind, peer_identity_value, channel)
);
CREATE UNIQUE INDEX IF NOT EXISTS idx_chat_targets_local_thread ON chat_targets(local_thread_id);
)sql";

/**
 * profile.db: the (sender, id) of the messages of a chat cleared or deleted here (SqliteThreadStore::WasMessageRemoved),
 * so a copy the relay still holds is not taken in again. Per sender (chat-storage D107): `sender` as the row held it,
 * an Account ID or `local:self`. Pruned by `removed_at` (unix ms). Created on every open (DATA_LAYOUT § Schema
 * versions), no version step; an older app ignores it. `removed_messages` (one global id list, #724, before release 1)
 * is dropped: its ids are not carried over.
 */
inline constexpr const char* kSqliteRemovedMessagesSchema = R"sql(
DROP TABLE IF EXISTS removed_messages;
CREATE TABLE IF NOT EXISTS removed_message_ids (
  sender TEXT NOT NULL,
  message_id TEXT NOT NULL,
  removed_at INTEGER NOT NULL,
  PRIMARY KEY (sender, message_id)
);
CREATE INDEX IF NOT EXISTS idx_removed_message_ids_at ON removed_message_ids(removed_at);
)sql";

/**
 * The chats that were removed while a file of their folder stayed (chat-storage: a removed chat stays gone). A row is
 * written in the same transaction that deletes the chat's catalog row, and goes once the chat's folder is seen gone;
 * until then the folder is not taken back in as a chat, no catalog row is made for the id, and each start tries the
 * folder again. After a chat store reset that left files, every folder under `threads/` is listed here at the first
 * open. Created on every open, no version step; an older app ignores it.
 */
inline constexpr const char* kSqliteRemovedThreadsSchema = R"sql(
CREATE TABLE IF NOT EXISTS removed_threads (
  id TEXT PRIMARY KEY,
  removed_at INTEGER NOT NULL
);
)sql";

/**
 * profile.db `profile_steps_done`: the one-time steps on the data this file has taken (by name), which change no
 * table's shape and so are no version step: an older app ignores the table, and the file still opens there. Created on
 * every open. `places_held_to_now`: the chats' places kept ahead of this device's clock were held to now (OT003).
 */
inline constexpr const char* kSqliteProfileStepsDoneSchema = R"sql(
CREATE TABLE IF NOT EXISTS profile_steps_done (
  name TEXT PRIMARY KEY,
  done_at INTEGER NOT NULL
);
)sql";

inline constexpr const char* kSqliteThreadSchemaV2 = R"sql(
CREATE TABLE IF NOT EXISTS messages (
  id TEXT PRIMARY KEY,
  display_order INTEGER NOT NULL,
  sender_contact_id TEXT NOT NULL,
  content_enc BLOB NOT NULL,
  content_type TEXT NOT NULL,
  control_type TEXT,
  timestamp INTEGER NOT NULL,
  relay_visible INTEGER NOT NULL,
  delivery TEXT NOT NULL,
  transport TEXT,
  sender_seq INTEGER,
  session_epoch INTEGER,
  target_message_id TEXT,
  generation TEXT,
  seq_owner_contact_id TEXT,
  ai_invoke_mode TEXT,
  sender_device TEXT,
  relays TEXT,
  received_at INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_messages_display ON messages(display_order DESC);
CREATE INDEX IF NOT EXISTS idx_messages_seq ON messages(session_epoch, sender_contact_id, sender_seq)
  WHERE relay_visible = 1;
CREATE INDEX IF NOT EXISTS idx_messages_delivery ON messages(delivery) WHERE relay_visible = 1;

CREATE TABLE IF NOT EXISTS memory (
  key TEXT PRIMARY KEY,
  value_enc BLOB NOT NULL
);

CREATE TABLE IF NOT EXISTS sync_state (
  peer_identity_kind TEXT NOT NULL,
  peer_identity_value TEXT NOT NULL,
  session_epoch INTEGER NOT NULL,
  state_json TEXT NOT NULL,
  PRIMARY KEY (peer_identity_kind, peer_identity_value, session_epoch)
);
)sql";

inline std::string SqliteThreadsRoot(const std::string& data_dir) {
  return (std::filesystem::path(data_dir) / "threads").string();
}

inline std::string SqliteThreadProfileDbFile(const std::string& data_dir) {
  return (std::filesystem::path(SqliteThreadsRoot(data_dir)) / "profile.db").string();
}

inline std::string SqliteThreadDir(const std::string& data_dir, const std::string& thread_id) {
  return (std::filesystem::path(SqliteThreadsRoot(data_dir)) / thread_id).string();
}

inline std::string SqliteThreadDbFile(const std::string& data_dir, const std::string& thread_id) {
  return (std::filesystem::path(SqliteThreadDir(data_dir, thread_id)) / "thread.db").string();
}

/**
 * Removes the whole chat store (`threads/`: profile.db and every chat's folder), each file on its own: a file that is
 * refused stays alone and the rest goes. How many files stayed (0: all gone). Me → Storage → Reset chats and a
 * profile.db below its floor both remove it through here; every store on it is closed first.
 *
 * When a file stays, the reset mark (SqliteChatStoreResetMark) stays beside `threads/` until the next open finishes
 * the reset: the old profile.db is never opened again, and every chat folder left is listed in the new catalog's
 * `removed_threads`, so none of them comes back as a chat.
 */
size_t RemoveChatStoreFiles(const std::string& data_dir);

/** The reset mark: written before a chat store reset removes anything, gone once nothing of the old store is left. */
inline std::string SqliteChatStoreResetMark(const std::string& data_dir) {
  return (std::filesystem::path(data_dir) / "chat_store_reset_unfinished").string();
}

Roe<void> SqliteThreadExecSql(sqlite3* db, const char* sql);
Roe<void> SqliteThreadApplyUserVersion(sqlite3* db, int version);
Roe<void> SqliteThreadConfigureDb(sqlite3* db);

} // namespace pp::dude::storage
