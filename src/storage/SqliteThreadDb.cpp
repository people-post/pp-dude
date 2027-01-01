#include "storage/SqliteThreadDb.h"

#include "storage/SqliteChatDbLadders.h"
#include "storage/SqliteChatStoreGate.h"
#include "storage/SqliteMigrations.h"
#include "storage/SqliteThreadSchema.h"
#include "conversation/types/IThreadTranscript.h"
#include "core/error/AppError.h"
#include "delivery/types/MessagingLimits.h"
#include "common/Utilities.h"
#include "core/base/PathUtf8.h"
#include "platform/RemoveEachFile.h"

#include <sqlite3.h>
#include <sodium.h>

#include <filesystem>
#include <iterator>
#include <utility>
#include <vector>

#include "storage/types/Names.h"

namespace pp::dude::storage {

namespace {

/**
 * Once per file (`profile_steps_done`, `places_held_to_now`), the chats' places kept from before a place was held to
 * this device's clock keep the order they have, a place ahead of now held to now (OT003): from the top down, each place
 * ahead of now, or not below the one above it, goes to just below that one (the first to now); the walk stops at the
 * first place below all of that. From then on no place is written ahead of the clock, so a later start, with its clock
 * right or not, writes none. A failure leaves the step undone, for the next open.
 */
Roe<void> HoldThreadPlacesToNowOnce(sqlite3* db) {
  if (auto made = SqliteThreadExecSql(db, kSqliteProfileStepsDoneSchema); !made) {
    return made;
  }
  if (sqlite3_exec(db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) {
    return Error("profile.db: the chats' places could not be held");
  }
  const auto fail = [db](const char* what) {
    sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
    return Roe<void>(Error(what));
  };
  sqlite3_stmt* done = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT 1 FROM profile_steps_done WHERE name = 'places_held_to_now';", -1, &done,
                         nullptr) != SQLITE_OK) {
    sqlite3_finalize(done);
    return fail("profile.db: its steps could not be read");
  }
  const int seen = sqlite3_step(done);
  sqlite3_finalize(done);
  if (seen == SQLITE_ROW) {
    sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
    return {};
  }
  if (seen != SQLITE_DONE) {
    return fail("profile.db: its steps could not be read");
  }
  const int64_t now_ms = util::NowUnixMs();
  std::vector<std::pair<int64_t, int64_t>> held; // (rowid, place)
  sqlite3_stmt* read = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT rowid, updated_at FROM threads ORDER BY updated_at DESC, rowid ASC;", -1, &read,
                         nullptr) != SQLITE_OK) {
    sqlite3_finalize(read);
    return fail("profile.db: the chats' places could not be read");
  }
  int64_t cap = now_ms;
  int step = SQLITE_DONE;
  while ((step = sqlite3_step(read)) == SQLITE_ROW) {
    if (sqlite3_column_int64(read, 1) <= cap) {
      step = SQLITE_DONE; // the rest are below: nothing more to hold
      break;
    }
    held.emplace_back(sqlite3_column_int64(read, 0), cap);
    --cap;
  }
  sqlite3_finalize(read);
  if (step != SQLITE_DONE) {
    return fail("profile.db: the chats' places could not be read");
  }
  sqlite3_stmt* write = nullptr;
  if (sqlite3_prepare_v2(db, "UPDATE threads SET updated_at = ? WHERE rowid = ?;", -1, &write, nullptr) != SQLITE_OK) {
    sqlite3_finalize(write);
    return fail("profile.db: the chats' places could not be held");
  }
  for (const auto& [rowid, place] : held) {
    sqlite3_reset(write);
    sqlite3_bind_int64(write, 1, place);
    sqlite3_bind_int64(write, 2, rowid);
    if (sqlite3_step(write) != SQLITE_DONE) {
      sqlite3_finalize(write);
      return fail("profile.db: a chat's place could not be held");
    }
  }
  sqlite3_finalize(write);
  sqlite3_stmt* mark = nullptr;
  const bool marked =
      sqlite3_prepare_v2(db, "INSERT INTO profile_steps_done (name, done_at) VALUES ('places_held_to_now', ?);", -1,
                         &mark, nullptr) == SQLITE_OK &&
      sqlite3_bind_int64(mark, 1, now_ms) == SQLITE_OK && sqlite3_step(mark) == SQLITE_DONE;
  sqlite3_finalize(mark);
  if (!marked || sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
    return fail("profile.db: the chats' places could not be held");
  }
  return {};
}

} // namespace

SqliteThreadDb::SqliteThreadDb(std::string data_dir) : data_dir_(std::move(data_dir)) {
  redirectLogger("SqliteThreadDb");
  profile_id_ = std::filesystem::path(data_dir_).filename().string();
  if (profile_id_.empty()) {
    profile_id_ = "default";
  }
  chat_store_gate::Hold(ProfileDbPath());
}

SqliteThreadDb::~SqliteThreadDb() {
  chat_store_gate::Release(ProfileDbPath());
  ClearDek();
  std::lock_guard profile_lock(profile_mutex_);
  for (auto& [thread_id, handle] : thread_dbs_) {
    (void)thread_id;
    if (handle.db) {
      sqlite3_close(handle.db);
      handle.db = nullptr;
    }
  }
  if (profile_db_) {
    sqlite3_close(profile_db_);
    profile_db_ = nullptr;
  }
}

Roe<void> SqliteThreadDb::SetDek(ByteVector dek) {
  if (dek.size() != 32u) {
    return Error("Invalid DEK size");
  }
  {
    std::lock_guard lock(dek_mutex_);
    if (!dek_.empty()) {
      sodium_memzero(dek_.data(), dek_.size());
    }
    dek_ = std::move(dek);
  }
  // The key is in: the chat store opens now, its ladder with it. A store that cannot be opened (newer than this
  // build, or a failed upgrade) does not fail the unlock — it stays shut, and says why (chat_store_gate::OpenFailure).
  if (auto opened = EnsureInitialized(); !opened) {
    log().error << "Chat store not opened after unlock: " << opened.error().message;
  }
  return {};
}

void SqliteThreadDb::ClearDek() {
  std::lock_guard lock(dek_mutex_);
  if (!dek_.empty()) {
    sodium_memzero(dek_.data(), dek_.size());
    dek_.clear();
  }
}

Roe<void> SqliteThreadDb::RequireDek() const {
  std::lock_guard lock(dek_mutex_);
  if (dek_.size() != 32u) {
    return AppError::Pin(Err::Pin::Required, "Transcript store DEK not set (unlock profile vault first)");
  }
  return {};
}

ByteVector SqliteThreadDb::CopyDek() const {
  std::lock_guard lock(dek_mutex_);
  return dek_;
}

std::string SqliteThreadDb::ProfileDbPath() const {
  return SqliteThreadProfileDbFile(data_dir_);
}

Roe<void> SqliteThreadDb::EnsureProfileOpen() const {
  return EnsureInitialized();
}

Roe<void> SqliteThreadDb::EnsureInitialized() const {
  std::vector<std::string> removed;
  {
    std::lock_guard lock(init_mutex_);
    if (initialized_) {
      return {};
    }
    if (open_failure_) {
      return *open_failure_;
    }
    // Nothing is opened, created or migrated before the profile is unlocked (D105).
    if (auto dek = RequireDek(); !dek) {
      return dek.error();
    }
    std::error_code ec;
    std::filesystem::create_directories(SqliteThreadsRoot(data_dir_), ec);
    if (auto open = OpenProfileDb(); !open) {
      return open.error();
    }
    if (auto repair = RepairOrphanThreadDirs(); !repair) {
      return repair.error();
    }
    removed = RemovedThreadIds();
    initialized_ = true;
    chat_store_gate::MarkOpen(ProfileDbPath());
  }
  // The folders of removed chats that stayed are tried again, after the lock (a refused file may be waited for); no
  // chat can be made under those ids meanwhile.
  for (const std::string& thread_id : removed) {
    if (const size_t stayed = platform::RemoveEachFile(PathFromUtf8(SqliteThreadDir(data_dir_, thread_id)));
        stayed > 0) {
      log().warning << "a removed chat's folder: " << stayed << " file(s) could not be removed";
    }
    ForgetRemovedThreadIfGone(thread_id);
  }
  return {};
}

Roe<void> SqliteThreadDb::OpenProfileDb() const {
  if (profile_db_) {
    return {};
  }
  auto opened = OpenProfileDbUnguarded();
  if (!opened && profile_db_) {
    // sqlite3_open() hands back a handle even when it fails, and every later
    // step leaves it assigned too. Leaving it set would make the next call take
    // the early return above and skip the schema-version check entirely, so the
    // store would go on to read an incompatible database. profile_db_ stays
    // non-null only once the database is fully usable.
    sqlite3_close(profile_db_);
    profile_db_ = nullptr;
  }
  return opened;
}

Error SqliteThreadDb::RecordOpenFailure(const ChatStoreProblem problem, std::string message) const {
  log().error << message;
  Error error = AppError::Storage(Err::Storage::Unavailable, message);
  open_failure_ = error;
  chat_store_gate::MarkFailed(ProfileDbPath(), ChatStoreOpenFailure{problem, std::move(message)});
  return error;
}

Roe<void> SqliteThreadDb::OpenProfileDbUnguarded(std::vector<PeerSessionRecord> carried) const {
  const std::string path = SqliteThreadProfileDbFile(data_dir_);
  std::error_code mark_ec;
  const bool finishing_reset = std::filesystem::exists(PathFromUtf8(SqliteChatStoreResetMark(data_dir_)), mark_ec);
  std::vector<PeerSessionRecord> kept_through_reset = std::move(carried);
  if (finishing_reset) {
    auto removed = RemoveOldCatalogBeforeOpen(path);
    if (!removed) {
      return removed.error();
    }
    kept_through_reset.insert(kept_through_reset.end(), std::make_move_iterator(removed->begin()),
                              std::make_move_iterator(removed->end()));
  }
  if (sqlite3_open(path.c_str(), &profile_db_) != SQLITE_OK) {
    return Error("Failed to open profile.db");
  }
  if (auto cfg = SqliteThreadConfigureDb(profile_db_); !cfg) {
    return cfg.error();
  }
  const ByteVector dek = CopyDek();
  auto outcome = RunSqliteLadder(profile_db_, path, ProfileDbLadder(), &dek);
  if (const auto problem = ChatStoreProblemFor(outcome)) {
    return RecordOpenFailure(*problem, *problem == ChatStoreProblem::Newer
                                           ? "Incompatible profile.db: it is from a newer version of the app "
                                             "(newer than schema " +
                                                 std::to_string(kSqliteThreadProfileUserVersion) + ")"
                                           : "Your chats could not be upgraded: " + outcome.error().message);
  }
  if (*outcome == SqliteLadderOutcome::Migrated) {
    log().info << "profile.db migrated to schema " << kSqliteThreadProfileUserVersion;
  }
  if (*outcome == SqliteLadderOutcome::BelowFloor) {
    return ResetBelowFloor(); // opens the new file through here again
  }
  if (auto removed = SqliteThreadExecSql(profile_db_, kSqliteRemovedMessagesSchema); !removed) {
    return removed;
  }
  if (auto removed = SqliteThreadExecSql(profile_db_, kSqliteRemovedThreadsSchema); !removed) {
    return removed;
  }
  // The kept sessions first: the old catalog is gone, so from here on a start that redoes the reset reads them here.
  if (!kept_through_reset.empty()) {
    if (auto written = WriteSessionsKeptBelowFloor(profile_db_, kept_through_reset); !written) {
      log().warning << "chat store reset: public sessions not kept: " << written.error().message;
    }
  }
  if (finishing_reset) {
    if (auto listed = ListLeftFoldersAsRemoved(); !listed) {
      return listed;
    }
    if (auto taken = TakeResetMark(); !taken) { // last: until then a next start redoes all of it
      return taken;
    }
  }
  if (auto held = HoldThreadPlacesToNowOnce(profile_db_); !held) {
    log().warning << held.error().message << "; tried again at the next open";
  }
  // The ids no relay can still hold a record of go (they are also pruned at every removal).
  sqlite3_stmt* prune = nullptr;
  if (sqlite3_prepare_v2(profile_db_, "DELETE FROM removed_message_ids WHERE removed_at < ?;", -1, &prune, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_int64(prune, 1, util::NowUnixMs() - kRemovedMessageIdKeepMs);
    (void)sqlite3_step(prune);
  }
  sqlite3_finalize(prune);
  return {};
}

Roe<void> SqliteThreadDb::ResetBelowFloor() const {
  // Older than the floor: too old to upgrade. The whole chat store goes (its thread.db files belong to this
  // catalog), as Me → Storage → Reset chats does — the public sessions kept, as it keeps them (D014, #378); the
  // account, contacts and settings live beside it.
  auto kept = ReadSessionsKeptBelowFloor(profile_db_);
  if (!kept) {
    log().warning << "chat store reset: public sessions not kept: " << kept.error().message;
  }
  sqlite3_close(profile_db_);
  profile_db_ = nullptr;
  log().error << "profile.db is from a version too old to upgrade (below schema " << kSqliteThreadProfileFloorVersion
              << "): the chats were reset";
  // Each file on its own: one that is refused leaves only itself, and the reset goes on (the public sessions are kept,
  // the person is told). What stays is kept out by the reset mark: the reopen below lists every folder left as removed.
  // Only the catalog itself staying stops it: it would be read again, and reset again.
  if (const size_t stayed = RemoveChatStoreFiles(data_dir_); stayed > 0) {
    log().warning << "chat store reset: " << stayed << " file(s) stayed";
  }
  // Said now: if the catalog stays below, the reset mark finishes the reset at the next start (with these sessions).
  NoteChatStoreReset(data_dir_, "profile.db");
  std::error_code stayed_ec;
  if (std::filesystem::exists(ProfileDbPath(), stayed_ec) || stayed_ec) {
    return RecordOpenFailure(ChatStoreProblem::NotUpgraded,
                             "profile.db too old to upgrade, and it could not be removed: the reset finishes at the "
                             "next start");
  }
  std::error_code ec;
  std::filesystem::create_directories(SqliteThreadsRoot(data_dir_), ec);
  // A new, empty file at the current schema, with the kept sessions written in it before the rest of the finishing.
  return OpenProfileDbUnguarded(kept ? std::move(*kept) : std::vector<PeerSessionRecord>{});
}

Roe<void> SqliteThreadDb::EnsureThreadDirectory(const std::string& thread_id) const {
  std::error_code ec;
  std::filesystem::create_directories(SqliteThreadDir(data_dir_, thread_id), ec);
  if (ec) {
    return Error("Failed to create thread directory: " + thread_id + " (" + ec.message() + ")");
  }
  std::filesystem::create_directories(std::filesystem::path(SqliteThreadDir(data_dir_, thread_id)) / "blobs", ec);
  if (ec) {
    return Error("Failed to create thread blobs directory: " + thread_id + " (" + ec.message() + ")");
  }
  return {};
}

Roe<sqlite3*> SqliteThreadDb::OpenThreadDb(const std::string& thread_id) const {
  auto opened = OpenThreadDbIfListed(thread_id);
  if (!opened) {
    return opened.error();
  }
  if (*opened == nullptr) {
    return Error("No chat " + thread_id + " in the catalog (removed, or not made yet): nothing is written for it");
  }
  return *opened;
}

Roe<sqlite3*> SqliteThreadDb::OpenThreadDbIfListed(const std::string& thread_id) const {
  if (auto init = EnsureInitialized(); !init) {
    return init.error();
  }
  {
    // An open handle answers without the catalog: DeleteThread closes a chat's handle under the profile lock in the
    // same step that deletes its row, so a handle here always has its row. A change that lets a row go another way
    // closes the handle there too.
    std::lock_guard lock(thread_cache_mutex_);
    if (auto it = thread_dbs_.find(thread_id); it != thread_dbs_.end() && it->second.db != nullptr) {
      TouchThreadLru(thread_id);
      return it->second.db;
    }
  }
  // Not open: the catalog says whether the chat is there, and the lock stays held while its file is made, so a
  // removal cannot come in between.
  std::lock_guard profile_lock(profile_mutex_);
  auto listed = HasThreadRowUnlocked(thread_id);
  if (!listed) {
    return listed.error();
  }
  if (!*listed) {
    return static_cast<sqlite3*>(nullptr);
  }
  return OpenThreadDbMaking(thread_id);
}

Roe<sqlite3*> SqliteThreadDb::OpenThreadDbForNewRow(const std::string& thread_id) const {
  if (auto init = EnsureInitialized(); !init) {
    return init.error();
  }
  auto removed = IsThreadRemovedUnlocked(thread_id);
  if (!removed) {
    return removed.error();
  }
  if (*removed) {
    return Error("Chat " + thread_id + " was removed and its folder is still there: no chat is made under its id");
  }
  return OpenThreadDbMaking(thread_id);
}

Roe<sqlite3*> SqliteThreadDb::OpenThreadDbMaking(const std::string& thread_id) const {
  std::lock_guard lock(thread_cache_mutex_);
  auto it = thread_dbs_.find(thread_id);
  if (it == thread_dbs_.end() || it->second.db == nullptr) {
    if (auto dir = EnsureThreadDirectory(thread_id); !dir) {
      return dir.error();
    }
    auto opened = OpenThreadDbFile(thread_id);
    if (!opened) {
      return opened.error();
    }
    ThreadDbHandle handle;
    handle.db = *opened;
    thread_dbs_[thread_id] = handle;
    it = thread_dbs_.find(thread_id);
  }
  TouchThreadLru(thread_id);
  EvictThreadDbsIfNeeded();
  return it->second.db;
}

Roe<sqlite3*> SqliteThreadDb::OpenThreadDbFile(const std::string& thread_id) const {
  const std::string path = SqliteThreadDbFile(data_dir_, thread_id);
  sqlite3* db = nullptr;
  if (sqlite3_open(path.c_str(), &db) != SQLITE_OK) {
    const std::string detail = db ? sqlite3_errmsg(db) : "sqlite3_open failed";
    if (db) {
      sqlite3_close(db);
    }
    return Error("Failed to open thread.db: " + thread_id + " (" + detail + ")");
  }
  if (auto cfg = SqliteThreadConfigureDb(db); !cfg) {
    sqlite3_close(db);
    return cfg.error();
  }
  const ByteVector dek = CopyDek();
  auto outcome = RunSqliteLadder(db, path, ThreadDbLadder(), &dek);
  if (!outcome || *outcome == SqliteLadderOutcome::Newer) {
    sqlite3_close(db);
    return Error((outcome ? std::string("Incompatible thread.db: it is from a newer version of the app")
                          : outcome.error().message) +
                 " (thread " + thread_id + ")");
  }
  if (*outcome == SqliteLadderOutcome::Migrated) {
    log().info << "thread.db of " << thread_id << " migrated to schema " << kSqliteThreadUserVersion;
  }
  if (*outcome != SqliteLadderOutcome::BelowFloor) {
    return db;
  }
  // Older than the floor: that chat's messages are reset; its place in the catalog stays.
  sqlite3_close(db);
  log().error << "thread.db of " << thread_id << " is from a version too old to upgrade (below schema "
              << kSqliteThreadFloorVersion << "): its messages were reset";
  std::error_code ec;
  for (const char* suffix : {"", "-wal", "-shm", "-journal"}) {
    std::filesystem::remove(path + suffix, ec);
  }
  NoteChatStoreReset(data_dir_, "thread.db " + thread_id);
  return OpenThreadDbFile(thread_id); // a new, empty file: created at the current schema
}

void SqliteThreadDb::TouchThreadLru(const std::string& thread_id) const {
  thread_lru_.remove(thread_id);
  thread_lru_.push_front(thread_id);
}

void SqliteThreadDb::EvictThreadDbsIfNeeded() const {
  while (thread_dbs_.size() > kMaxOpenThreadDbs && !thread_lru_.empty()) {
    const std::string evict_id = thread_lru_.back();
    thread_lru_.pop_back();
    auto it = thread_dbs_.find(evict_id);
    if (it != thread_dbs_.end()) {
      if (it->second.db) {
        sqlite3_close(it->second.db);
      }
      thread_dbs_.erase(it);
    }
  }
}
Roe<void> SqliteThreadDb::RepairOrphanThreadDirs() const {
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(SqliteThreadsRoot(data_dir_), ec)) {
    if (!entry.is_directory()) {
      continue;
    }
    const std::string thread_id = entry.path().filename().string();
    if (thread_id == "blobs") {
      continue;
    }
    const std::filesystem::path db_path = entry.path() / "thread.db";
    if (!std::filesystem::exists(db_path)) {
      continue;
    }
    if (auto removed = IsThreadRemovedUnlocked(thread_id); !removed || *removed) {
      continue; // a removed chat's folder that stayed: tried again after the open, never a chat again
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(profile_db_, "SELECT 1 FROM threads WHERE id = ? LIMIT 1;", -1, &stmt, nullptr) !=
        SQLITE_OK) {
      continue;
    }
    sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
    const bool exists = sqlite3_step(stmt) == SQLITE_ROW;
    sqlite3_finalize(stmt);
    if (exists) {
      continue;
    }
    const int64_t now = util::NowUnixMs();
    if (sqlite3_prepare_v2(profile_db_,
                           "INSERT INTO threads (id, kind, channel, title, participant_contact_ids, preview_enc, "
                           "updated_at, unread_count) VALUES (?, 'ai', '', ?, '[]', NULL, ?, 0);",
                           -1, &stmt, nullptr) != SQLITE_OK) {
      continue;
    }
    sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, thread_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, now);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
  }
  return {};
}

Roe<bool> SqliteThreadDb::HasThreadRowUnlocked(const std::string& thread_id) const {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(profile_db_, "SELECT 1 FROM threads WHERE id = ? LIMIT 1;", -1, &stmt, nullptr) != SQLITE_OK) {
    return Error("Failed to read the chat catalog");
  }
  sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
  const int step = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (step != SQLITE_ROW && step != SQLITE_DONE) {
    return Error("Failed to read the chat catalog");
  }
  return step == SQLITE_ROW;
}

Roe<bool> SqliteThreadDb::IsThreadRemovedUnlocked(const std::string& thread_id) const {
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(profile_db_, "SELECT 1 FROM removed_threads WHERE id = ? LIMIT 1;", -1, &stmt, nullptr) !=
      SQLITE_OK) {
    return Error("Failed to read the removed chats");
  }
  sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
  const int step = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (step != SQLITE_ROW && step != SQLITE_DONE) {
    return Error("Failed to read the removed chats");
  }
  return step == SQLITE_ROW;
}

Roe<void> SqliteThreadDb::DeleteThreadRowUnlocked(const std::string& thread_id) const {
  if (auto begun = SqliteThreadExecSql(profile_db_, "BEGIN IMMEDIATE;"); !begun) {
    return begun;
  }
  const auto step = [&](const char* sql, const bool with_time) {
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(profile_db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
      return false;
    }
    sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
    if (with_time) {
      sqlite3_bind_int64(stmt, 2, util::NowUnixMs());
    }
    const bool done = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return done;
  };
  if (!step("INSERT INTO removed_threads (id, removed_at) VALUES (?, ?) "
            "ON CONFLICT(id) DO UPDATE SET removed_at = excluded.removed_at;",
            true) ||
      !step("DELETE FROM threads WHERE id = ?;", false)) {
    (void)SqliteThreadExecSql(profile_db_, "ROLLBACK;");
    return Error("Failed to remove chat " + thread_id + " from the catalog");
  }
  return SqliteThreadExecSql(profile_db_, "COMMIT;");
}

void SqliteThreadDb::ForgetRemovedThreadIfGone(const std::string& thread_id) const {
  std::error_code ec;
  const bool there = std::filesystem::exists(PathFromUtf8(SqliteThreadDir(data_dir_, thread_id)), ec);
  if (there || ec) {
    return; // still there (or not known): kept out, and tried again at the next start
  }
  std::lock_guard lock(profile_mutex_);
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(profile_db_, "DELETE FROM removed_threads WHERE id = ?;", -1, &stmt, nullptr) == SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
    (void)sqlite3_step(stmt);
  }
  sqlite3_finalize(stmt);
}

std::vector<std::string> SqliteThreadDb::RemovedThreadIds() const {
  std::vector<std::string> ids;
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(profile_db_, "SELECT id FROM removed_threads;", -1, &stmt, nullptr) == SQLITE_OK) {
    while (sqlite3_step(stmt) == SQLITE_ROW) {
      if (const unsigned char* text = sqlite3_column_text(stmt, 0)) {
        ids.emplace_back(reinterpret_cast<const char*>(text));
      }
    }
  }
  sqlite3_finalize(stmt);
  return ids;
}

Roe<std::vector<PeerSessionRecord>> SqliteThreadDb::RemoveOldCatalogBeforeOpen(const std::string& path) const {
  // A reset that left files: this catalog (or what is left of it) is the old one. Only the public sessions a reset keeps
  // are read from it (as a profile.db below its floor: whatever its schema, still sealed); nothing else of it is read.
  std::vector<PeerSessionRecord> kept;
  std::error_code there_ec;
  if (std::filesystem::exists(PathFromUtf8(path), there_ec)) {
    sqlite3* old_db = nullptr;
    if (sqlite3_open_v2(path.c_str(), &old_db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK) {
      sqlite3_busy_timeout(old_db, 5000);
      if (auto read = ReadSessionsKeptBelowFloor(old_db); read) {
        kept = std::move(*read);
      } else {
        log().warning << "chat store reset: public sessions not kept: " << read.error().message;
      }
    } else {
      log().warning << "chat store reset: public sessions not kept: the old catalog could not be read";
    }
    sqlite3_close(old_db);
  }
  // Plain removals, no waits: the init lock is held; a file that stays keeps the store shut, and a reset or the next
  // start tries again (and reads the sessions again).
  for (const char* suffix : {"", "-wal", "-shm", "-journal"}) {
    const std::filesystem::path file = PathFromUtf8(path + suffix);
    std::error_code ec;
    std::filesystem::remove(file, ec);
    if (std::filesystem::exists(file, ec) || ec) {
      return RecordOpenFailure(ChatStoreProblem::NotUpgraded,
                               "The chat reset did not finish: a file of the old catalog could not be removed");
    }
  }
  return kept;
}

Roe<void> SqliteThreadDb::ListLeftFoldersAsRemoved() const {
  // Before anything is made in the new store: every folder here is the old store's.
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(PathFromUtf8(SqliteThreadsRoot(data_dir_)), ec)) {
    std::error_code type_ec;
    if (!entry.is_directory(type_ec) || entry.is_symlink(type_ec)) {
      continue;
    }
    const std::string thread_id = entry.path().filename().string();
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(profile_db_, "INSERT OR IGNORE INTO removed_threads (id, removed_at) VALUES (?, ?);", -1,
                           &stmt, nullptr) != SQLITE_OK) {
      return Error("Failed to list the chats a reset left");
    }
    sqlite3_bind_text(stmt, 1, thread_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, util::NowUnixMs());
    const bool done = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    if (!done) {
      return Error("Failed to list the chats a reset left");
    }
  }
  if (ec) {
    return RecordOpenFailure(ChatStoreProblem::NotUpgraded,
                             "The chat reset did not finish: its folder could not be read");
  }
  return {};
}

Roe<void> SqliteThreadDb::TakeResetMark() const {
  const std::filesystem::path mark = PathFromUtf8(SqliteChatStoreResetMark(data_dir_));
  std::error_code ec;
  std::filesystem::remove(mark, ec);
  if (std::filesystem::exists(mark, ec)) {
    // Shut rather than open: the next start takes this catalog for the old one (its kept sessions read from it again).
    return RecordOpenFailure(ChatStoreProblem::NotUpgraded,
                             "The chat reset did not finish: its mark could not be removed");
  }
  return {};
}

void SqliteThreadDb::Flush() const {
  std::lock_guard profile_lock(profile_mutex_);
  if (profile_db_) {
    (void)SqliteThreadExecSql(profile_db_, "PRAGMA wal_checkpoint(PASSIVE);");
  }
  std::lock_guard thread_lock(thread_cache_mutex_);
  for (auto& [thread_id, handle] : thread_dbs_) {
    (void)thread_id;
    if (handle.db) {
      (void)SqliteThreadExecSql(handle.db, "PRAGMA wal_checkpoint(PASSIVE);");
    }
  }
}
void SqliteThreadDb::CloseThreadDb(const std::string& thread_id) const {
  std::lock_guard lock(thread_cache_mutex_);
  auto it = thread_dbs_.find(thread_id);
  if (it != thread_dbs_.end()) {
    if (it->second.db) {
      sqlite3_close(it->second.db);
    }
    thread_dbs_.erase(it);
  }
  thread_lru_.remove(thread_id);
}

} // namespace pp::dude::storage
