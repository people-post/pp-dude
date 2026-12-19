#include "present/NodeUsers.h"

#include "core/people/types/DirectoryJson.h"

#include <chrono>
#include <utility>

namespace pp::dude::present {

bool CardListsANode(const AccountCard& card) {
  const auto* entry = card.ext.Find(kCardAmpRelaysEntry);
  return entry != nullptr && !entry->value.empty() && entry->value.front() >= 1;
}

std::string DirectChatAccount(const Thread& thread) {
  if (thread.kind != ThreadKind::Direct ||
      thread.peer_identity_kind != ContactIdKindToString(mesh::ContactIdKind::Account)) {
    return {};
  }
  return thread.peer_identity_value;
}

NodeUsers::NodeUsers(KeptFn kept, std::function<int64_t()> now_ms)
    : kept_(std::move(kept)), now_ms_(std::move(now_ms)) {
  if (!now_ms_) {
    now_ms_ = []() {
      return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
          .count();
    };
  }
}

bool NodeUsers::UsesNode(const std::string& account_id) {
  if (account_id.empty() || !kept_) {
    return false;
  }
  const int64_t now = now_ms_();
  {
    std::lock_guard lock(mu_);
    if (const auto it = remembered_.find(account_id); it != remembered_.end() && now - it->second.at_ms < kRememberMs) {
      return it->second.uses_node;
    }
  }
  const std::optional<PeerCardRecord> kept = kept_(account_id); // a store read: outside the lock
  const bool uses_node = kept && kept->newest_card && CardListsANode(*kept->newest_card);
  std::lock_guard lock(mu_);
  remembered_[account_id] = Remembered{.uses_node = uses_node, .at_ms = now};
  return uses_node;
}

} // namespace pp::dude::present
