#pragma once

#include <mutex>
#include <string>
#include <unordered_set>
#include <utility>

namespace pp::dude::product {

/**
 * Accounts told from any thread, taken together by one turn of the owner's: the first note since the last take asks
 * for the turn, later ones ride it.
 */
class AccountsChangedTurn {
public:
  /** Notes `account_id` (any thread); true when the caller is to post the turn (none is posted yet). */
  bool Note(const std::string& account_id) {
    std::lock_guard lock(mutex_);
    accounts_.insert(account_id);
    return !std::exchange(posted_, true);
  }
  /** The turn (owner's thread): the accounts noted since the last take; a later note asks for a new turn. */
  std::unordered_set<std::string> Take() {
    std::lock_guard lock(mutex_);
    posted_ = false;
    return std::exchange(accounts_, {});
  }

private:
  std::mutex mutex_;
  std::unordered_set<std::string> accounts_;
  bool posted_ = false;
};

} // namespace pp::dude::product
