#pragma once

#include "core/crypto/RelayId.h"
#include "delivery/hub/NodeRelayAccess.h"
#include "live/hub/LiveMeshNetwork.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace pp::dude::product {

/** A node this person owns or is registered at, as the app's records say, and until when it counts. */
struct OwnNodeRecord {
  pp::live::LiveOwnNode node;
  /** Registered at it until then (Unix ms); none: no end (owned, or a registration that states none). */
  std::optional<int64_t> until_ms;
  /** Handed to calls as one of the person's nodes; false: vouched for alone (its owner is Blocked). */
  bool for_calls = true;
};

/** The relays an account's kept card lists as its own (`owned_relays`); none: no card kept for it. */
using OwnedRelaysOf = std::function<std::optional<std::vector<pp::core::RelayId>>(const std::string& account_id)>;
/** The account is a Blocked contact's. */
using BlockedAccount = std::function<bool(const std::string& account_id)>;

/**
 * The nodes this person owns or is registered at, from the app's own records of its node relays (pp-cpp-realtime V071
 * § 1): `statuses` (the node relays' list) and `card_entries` (their addresses, by relay id; the card's `amp_relays`).
 * Owned: its certificate names this account; registered at: a registration that is in force. An address that names
 * another PeerId is dropped. A registered one's owner account is given only when proved from both sides: its
 * certificate names the owner (checked when the node was added) and the owner's kept card lists the relay
 * (`owned_relays_of`). A registered one whose certificate names a Blocked contact's account as its owner
 * (`blocked`) is not handed to calls; it is still this device's own word while the registration stands. Owned ones
 * first.
 */
std::vector<OwnNodeRecord> OwnNodeRecordsFrom(const std::vector<pp::delivery::NodeRelayStatus>& statuses,
                                              const std::vector<pp::core::AmpRelay>& card_entries,
                                              const OwnedRelaysOf& owned_relays_of, const BlockedAccount& blocked = {});

/** The records' nodes handed to calls at `now_ms`: a registration that has ended is out. */
std::vector<pp::live::LiveOwnNode> OwnNodesAt(const std::vector<OwnNodeRecord>& records, int64_t now_ms);
/** The PeerIds of every record that counts at `now_ms`, handed to calls or not. */
std::unordered_set<std::string> VouchedNodesAt(const std::vector<OwnNodeRecord>& records, int64_t now_ms);

/**
 * The session's copy of OwnNodeRecordsFrom, read from memory on any thread (calls ask it several times in one pick and
 * may not wait): set again on the session's thread when the records change.
 */
class OwnNodes {
public:
  void Set(std::vector<OwnNodeRecord> records);
  void Clear() { Set({}); }
  /** OwnNodesAt now. */
  std::vector<pp::live::LiveOwnNode> List() const;
  /** VouchedNodesAt now. */
  std::unordered_set<std::string> Vouched() const;

private:
  std::shared_ptr<const std::vector<OwnNodeRecord>> Records() const;

  mutable std::mutex mutex_; // held only to copy the pointer
  std::shared_ptr<const std::vector<OwnNodeRecord>> records_ = std::make_shared<const std::vector<OwnNodeRecord>>();
};

} // namespace pp::dude::product
