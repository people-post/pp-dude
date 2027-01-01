#include "storage/ProfileStorage.h"

#include "storage/SqliteCallMediaKeyStore.h"
#include "storage/SqliteCallSessionStore.h"
#include "storage/SqliteControlLaneSeenStore.h"
#include "storage/SqliteRelayGrantStore.h"
#include "storage/SqliteGroupInviteLinkStore.h"
#include "storage/SqliteGroupMissedStore.h"
#include "storage/SqliteGroupRosterStore.h"
#include "storage/SqliteObjectIndex.h"
#include "storage/SqliteOwedCopyStore.h"
#include "storage/SqlitePeerCardStore.h"
#include "storage/SqlitePeerSessionStore.h"
#include "storage/SqliteThreadLocalPrefsStore.h"
#include "storage/SqliteThreadMentionsStore.h"
#include "storage/SqliteThreadSchema.h"
#include "storage/SqliteThreadStore.h"

#include <filesystem>
#include "storage/types/Names.h"

namespace pp::dude::storage {

namespace {

/** A SQLite database's bytes on disk: the file and its write-ahead log and shared-memory index. */
uint64_t SqliteFileBytes(const std::filesystem::path& db) {
  uint64_t total = 0;
  for (const char* suffix : {"", "-wal", "-shm"}) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(db.string() + suffix, ec);
    if (!ec) {
      total += size;
    }
  }
  return total;
}

/** The message databases of a profile: profile.db and every chat's thread.db. */
uint64_t SqliteMessageStoreBytes(const std::string& profile_data_dir) {
  uint64_t total = SqliteFileBytes(SqliteThreadProfileDbFile(profile_data_dir));
  std::error_code ec;
  for (std::filesystem::directory_iterator it(SqliteThreadsRoot(profile_data_dir), ec), end; !ec && it != end;
       it.increment(ec)) {
    std::error_code dir_ec;
    if (it->is_directory(dir_ec) && !dir_ec) {
      total += SqliteFileBytes(SqliteThreadDbFile(profile_data_dir, it->path().filename().string()));
    }
  }
  return total;
}

} // namespace

std::string SqliteProfileDbPath(const std::string& profile_data_dir) {
  return SqliteThreadProfileDbFile(profile_data_dir);
}

Roe<ProfileStores> OpenSqliteProfileStores(const std::string& profile_data_dir, const std::string& profile_id) {
  // Nothing is opened yet: the chat store opens (and its ladder runs) when the profile's data key arrives at unlock;
  // until then every store on the file refuses (chat_store_gate).
  auto threads = std::make_unique<SqliteThreadStore>(profile_data_dir);
  ProfileStores stores;
  const std::string profile_db = threads->ProfileDbPath();
  auto peer_sessions = std::make_unique<SqlitePeerSessionStore>(profile_db, profile_id);
  auto invite_links = std::make_unique<SqliteGroupInviteLinkStore>(profile_db, profile_id);
  stores.at_rest = {threads.get(), peer_sessions.get(), invite_links.get()};
  stores.invite_links = std::move(invite_links);
  stores.threads = std::move(threads);
  stores.peer_sessions = std::move(peer_sessions);
  stores.control_lane_seen = std::make_unique<SqliteControlLaneSeenStore>(profile_db);
  stores.relay_grants = std::make_unique<SqliteRelayGrantStore>(profile_db);
  stores.rosters = std::make_unique<SqliteGroupRosterStore>(profile_db);
  stores.group_missed = std::make_unique<SqliteGroupMissedStore>(profile_db);
  stores.owed_copies = std::make_unique<SqliteOwedCopyStore>(profile_db);
  stores.thread_prefs = std::make_unique<SqliteThreadLocalPrefsStore>(profile_db);
  stores.thread_mentions = std::make_unique<SqliteThreadMentionsStore>(profile_db);
  stores.peer_cards = std::make_unique<SqlitePeerCardStore>(profile_db);
  stores.message_store_bytes = [profile_data_dir]() { return SqliteMessageStoreBytes(profile_data_dir); };
  return stores;
}

std::unique_ptr<IObjectIndex> OpenSqliteObjectIndex(const std::string& profile_data_dir) {
  return std::make_unique<SqliteObjectIndex>(profile_data_dir);
}

Roe<CallStores> OpenSqliteCallStores(const std::string& profile_db_path, const std::string& profile_id) {
  CallStores stores;
  auto media_keys = std::make_unique<SqliteCallMediaKeyStore>(profile_db_path, profile_id);
  stores.at_rest = {media_keys.get()};
  stores.media_keys = std::move(media_keys);
  stores.sessions = std::make_unique<SqliteCallSessionStore>(profile_db_path);
  return stores;
}

} // namespace pp::dude::storage
