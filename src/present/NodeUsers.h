#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include "conversation/types/ThreadRecordTypes.h"
#include "core/people/PeerCards.h"
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The account card's `amp_relays` entry (pp-specs contracts/relay/CARD_ENTRIES.md, type 0x0001; ids are frozen): the
 * nodes the account receives on, its own or a friend's, beside or in place of the service's relays.
 */
inline constexpr uint16_t kCardAmpRelaysEntry = 0x0001;

/**
 * The person receives on a node, whoever runs it: their card lists one (`amp_relays`, `u8 n` first, n ≥ 1). Only what
 * the card says; nothing about whether the node answers.
 */
bool CardListsANode(const AccountCard& card);

/** The Account ID a direct chat is with; empty for a group, the AI, or a chat known by PeerId only. */
std::string DirectChatAccount(const Thread& thread);

/**
 * Which people receive on a node, by Account ID, from the cards this device keeps (the small mark on their avatar).
 * Nothing is fetched. Each answer is remembered for kRememberMs, since the lists redraw often and a card changes
 * rarely. Thread-safe.
 */
class NodeUsers {
public:
  using KeptFn = std::function<std::optional<PeerCardRecord>(const std::string& account_id)>;
  static constexpr int64_t kRememberMs = 60 * 1000;

  /** `kept`: the account's card as kept (none: not known). `now_ms`: tests' clock (default: the steady clock). */
  explicit NodeUsers(KeptFn kept, std::function<int64_t()> now_ms = {});

  bool UsesNode(const std::string& account_id);

private:
  struct Remembered {
    bool uses_node = false;
    int64_t at_ms = 0;
  };
  KeptFn kept_;
  std::function<int64_t()> now_ms_;
  std::mutex mu_;
  std::map<std::string, Remembered> remembered_;
};

} // namespace pp::dude::present
