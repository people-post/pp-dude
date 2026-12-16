#pragma once

#include <functional>
#include <string>
#include <vector>

#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Which node relay carried a message, as its time line says it (own-node-screens on3): ours ("Via your node"),
 * another account's ("Via Ann's node"), or one no longer in our list ("Via a node"). None: no node relay carried it
 * (an https relay, sent directly, a local row).
 */
struct ViaNode {
  enum class Kind { None, Ours, Others, Unknown };
  Kind kind = Kind::None;
  /** Others: the Account ID its certificate names as owner. */
  std::string owner;

  bool operator==(const ViaNode&) const = default;
};

/** A node relay of our list, as the sign needs it (the hub's NodeRelays(), NodeRelayStatus). */
struct ListedNodeRelay {
  /** NodeRelayKey: what ThreadMessage::relays names it by. */
  std::string key;
  /** Its certificate names this account as owner. */
  bool ours = false;
  /** Else the Account ID its certificate names as owner. */
  std::string owner;
};

/** Some key in `relays` (ThreadMessage::relays) is a node relay's (NodeRelayKey): ViaNodeOf has something to say. */
bool CarriedByNodeRelay(const std::vector<std::string>& relays);

/**
 * `relays` (ThreadMessage::relays) against our node relays (`nodes`): the node relay keys
 * among them, ours first, then another account's, then one that is not listed any more.
 */
ViaNode ViaNodeOf(const std::vector<std::string>& relays, const std::vector<ListedNodeRelay>& nodes);

/** The words for `via` ("" for None); `name_of` names an owner by Account ID (their public name). */
std::string ViaNodeText(const ViaNode& via, const std::function<std::string(const std::string& account_id)>& name_of);

} // namespace pp::dude::present
