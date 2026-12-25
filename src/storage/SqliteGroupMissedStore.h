#pragma once

#include "conversation/types/IGroupMissedStore.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
#include "storage/types/Names.h"

struct sqlite3;

namespace pp::dude::storage {

/**
 * IGroupMissedStore on profile.db (`group_missed`): which of our group messages a member did not get for want of their
 * card, until they have gone to them. Ids and times only, no text: plaintext, like the rosters.
 */
class SqliteGroupMissedStore : public IGroupMissedStore {
public:
  explicit SqliteGroupMissedStore(std::string profile_db_path);

  Roe<void> Put(const GroupMissedCopy& copy) const override;
  Roe<std::vector<GroupMissedCopy>> ListFor(const std::string& member_identity) const override;
  Roe<std::vector<std::string>> ListMembers() const override;
  Roe<void> Forget(const GroupMissedCopy& copy) const override;
  Roe<void> ForgetMember(const std::string& group_id, const std::string& member_identity) const override;
  Roe<void> ForgetGroup(const std::string& group_id) const override;
  Roe<void> ForgetBefore(int64_t before_ms) const override;

private:
  Roe<sqlite3*> OpenDb() const;
  /** Runs `sql` with the text `args` bound in order (?1, ?2, …): a write that returns no rows. */
  Roe<void> Write(const char* sql, const std::vector<std::string>& args) const;

  std::string profile_db_path_;
  mutable std::mutex mutex_;
  /** The file's opening whose table OpenDb made (chat_store_gate::OpenGeneration); none yet at first. */
  mutable std::atomic<uint64_t> schema_generation_{UINT64_MAX};
};

} // namespace pp::dude::storage
