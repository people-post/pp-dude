#pragma once

#include "core/crypto/CryptoTypes.h"
#include "delivery/types/IPeerSessionStore.h"

#include "common/Error.h"
#include "storage/SqliteChatStoreGate.h"
#include "common/Module.h"

#include <functional>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "storage/types/Names.h"

struct sqlite3;

namespace pp::dude::storage {

/**
 * Profile + per-thread SQLite connections, DEK, and LRU cache for SqliteThreadStore (D044).
 * Lock order when both DBs are touched: profile_mutex() first, then thread cache (inside OpenThreadDb).
 *
 * A chat's folder and thread.db are made only for a chat the catalog lists (or for the row its creator writes next): a
 * removed chat stays gone, and a folder of one is never taken back in as a chat while `removed_threads` names it.
 */
class SqliteThreadDb : public Module {
public:
  explicit SqliteThreadDb(std::string data_dir);
  ~SqliteThreadDb() override;

  Roe<void> SetDek(ByteVector dek);
  void ClearDek();
  Roe<void> RequireDek() const;
  /** Copy under dek_mutex — for TranscriptCipher calls. */
  ByteVector CopyDek() const;

  const std::string& data_dir() const { return data_dir_; }
  const std::string& profile_id() const { return profile_id_; }
  std::string ProfileDbPath() const;

  /**
   * Open profile.db (its ladder run with the data key) if not yet: refused before SetDek (the chat store opens only
   * after unlock, D105), and after a failed open (newer, or not upgraded) until the store is reset.
   */
  Roe<void> EnsureInitialized() const;
  /** A listed chat's thread.db; refused for a chat the catalog does not list (nothing is made for it). */
  Roe<sqlite3*> OpenThreadDb(const std::string& thread_id) const;
  /**
   * OpenThreadDb for a reader, or for a writer that only changes rows a chat already has: nullptr when the catalog
   * does not list the chat (nothing is made for it; to the caller it is a chat with nothing in it).
   */
  Roe<sqlite3*> OpenThreadDbIfListed(const std::string& thread_id) const;
  /**
   * The chat's creator, holding profile_mutex(), before it writes the chat's catalog row: the folder and thread.db are
   * made without the catalog's word. Refused for a removed chat whose folder is still there (IsThreadRemovedUnlocked).
   */
  Roe<sqlite3*> OpenThreadDbForNewRow(const std::string& thread_id) const;
  void CloseThreadDb(const std::string& thread_id) const;
  /** Hold profile_mutex(). Whether `removed_threads` names the chat (its folder is not yet seen gone). */
  Roe<bool> IsThreadRemovedUnlocked(const std::string& thread_id) const;
  /**
   * Hold profile_mutex(). In one transaction: the chat goes into `removed_threads` and its catalog row goes. The folder
   * is removed by the caller after the lock is let go; ForgetRemovedThreadIfGone then clears the entry.
   */
  Roe<void> DeleteThreadRowUnlocked(const std::string& thread_id) const;
  /** Takes profile_mutex(). Drops the chat from `removed_threads` once its folder is seen gone; else it stays. */
  void ForgetRemovedThreadIfGone(const std::string& thread_id) const;
  void Flush() const;

  /**
   * D044 — acquire before touching profile.db (and before OpenThreadDb when both). Recursive: OpenThreadDb takes it to
   * ask the catalog, under callers that hold it and callers that do not.
   */
  std::recursive_mutex& profile_mutex() const { return profile_mutex_; }
  /**
   * Open profile.db if needed. Safe without profile_mutex when only the initiator races
   * (EnsureInitialized); callers that mutate catalog/outbox must hold profile_mutex().
   */
  Roe<void> EnsureProfileOpen() const;
  /** Valid after EnsureProfileOpen / EnsureInitialized; hold profile_mutex when mutating. */
  sqlite3* profile_db() const { return profile_db_; }

private:
  struct ThreadDbHandle {
    sqlite3* db = nullptr;
  };

  Roe<void> OpenProfileDb() const;
  /** Keeps the chat store shut after a failed open (until it is reset): logged, the gate told, every call refused. */
  Error RecordOpenFailure(ChatStoreProblem problem, std::string message) const;
  /**
   * Opens profile.db (a reset mark left: the reset finishes first). `carried`: public sessions a reset kept, written
   * before anything after them can fail, so a start that redoes the reset reads them from this file.
   */
  Roe<void> OpenProfileDbUnguarded(std::vector<PeerSessionRecord> carried = {}) const;
  Roe<void> ResetBelowFloor() const;
  Roe<void> EnsureThreadDirectory(const std::string& thread_id) const;
  /** A chat's thread.db, opened and brought through its ladder (a file below the floor is reset first). */
  Roe<sqlite3*> OpenThreadDbFile(const std::string& thread_id) const;
  /** The cached handle, or the folder and thread.db made and opened; no catalog check (callers do it). */
  Roe<sqlite3*> OpenThreadDbMaking(const std::string& thread_id) const;
  Roe<bool> HasThreadRowUnlocked(const std::string& thread_id) const;
  Roe<void> RepairOrphanThreadDirs() const;
  /**
   * A reset that left files: the public sessions a reset keeps are read from the old catalog (whatever its schema, as
   * below the floor; none when it cannot be read), then its files go before anything is opened; refused while one
   * stays. The sessions read are what the new catalog takes.
   */
  Roe<std::vector<PeerSessionRecord>> RemoveOldCatalogBeforeOpen(const std::string& path) const;
  /** A reset that left files: every folder under `threads/` is listed in the new catalog's `removed_threads`. */
  Roe<void> ListLeftFoldersAsRemoved() const;
  /** The reset is finished: its mark goes, last. Refused (the store shut) while the mark stays. */
  Roe<void> TakeResetMark() const;
  std::vector<std::string> RemovedThreadIds() const;
  void TouchThreadLru(const std::string& thread_id) const;
  void EvictThreadDbsIfNeeded() const;

  std::string data_dir_;
  std::string profile_id_;
  ByteVector dek_;
  mutable std::mutex dek_mutex_;
  mutable std::recursive_mutex profile_mutex_;
  mutable sqlite3* profile_db_ = nullptr;
  mutable std::mutex thread_cache_mutex_;
  mutable std::unordered_map<std::string, ThreadDbHandle> thread_dbs_;
  mutable std::list<std::string> thread_lru_;
  mutable bool initialized_ = false;
  mutable std::mutex init_mutex_;
  mutable std::optional<Error> open_failure_;
};

} // namespace pp::dude::storage
