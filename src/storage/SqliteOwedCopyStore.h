#pragma once

#include "conversation/types/IOwedCopyStore.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
#include "storage/types/Names.h"

struct sqlite3;

namespace pp::dude::storage {

/**
 * IOwedCopyStore on profile.db (`owed_copies`): which of our messages a recipient's device did not get while the message
 * went out, until it goes to that device or can go no more. Ids and times only, no text: plaintext, like the rosters. A
 * chat reset removes profile.db, and these rows with it.
 */
class SqliteOwedCopyStore : public IOwedCopyStore {
public:
  explicit SqliteOwedCopyStore(std::string profile_db_path);

  Roe<void> Put(const OwedCopy& copy) const override;
  Roe<std::vector<OwedCopy>> ListFor(const std::string& account_id) const override;
  Roe<std::vector<std::string>> ListAccounts() const override;
  Roe<void> Forget(const OwedCopy& copy) const override;
  Roe<void> ForgetBefore(int64_t before_ms) const override;

private:
  Roe<sqlite3*> OpenDb() const;

  std::string profile_db_path_;
  mutable std::mutex mutex_;
  /** The file's opening whose table OpenDb made (chat_store_gate::OpenGeneration); none yet at first. */
  mutable std::atomic<uint64_t> schema_generation_{UINT64_MAX};
};

} // namespace pp::dude::storage
