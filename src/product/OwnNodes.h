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
};

/**
 * The account `owner` owns the relay `relay_id` as both sides say: its kept card lists the relay (`owned_relays`) and
 * the certificate kept with the relay names it, unexpired (NodeRelayAccess::OwnedBothWays). False: no card kept.
 */
using OwnedBothWaysOf = std::function<bool(const pp::core::RelayId& relay_id, const std::string& owner)>;

/**
 * The nodes this person owns or is registered at, from the app's own records of its node relays (pp-cpp-realtime V071
 * § 1): `statuses` (the node relays' list) and `card_entries` (their addresses, by relay id; the card's `amp_relays`).
 * Owned: its certificate names this account and the person said it is theirs (`owner_confirmed`); one of ours they
 * have not answered for counts in neither way, not as a node registered at either. Registered at: a friend's node
 * with a registration that is in force. An address that names another PeerId is dropped. A registered one's owner
 * account is given only when proved from both sides (`owned_both_ways`), whoever that owner is to this person: a block
 * is about contacts, a registration is a service the node's owner gives. Owned ones first.
 */
std::vector<OwnNodeRecord> OwnNodeRecordsFrom(const std::vector<pp::delivery::NodeRelayStatus>& statuses,
                                              const std::vector<pp::core::AmpRelay>& card_entries,
                                              const OwnedBothWaysOf& owned_both_ways);

/** The records' nodes at `now_ms`, for calls: a registration that has ended is out. */
std::vector<pp::live::LiveOwnNode> OwnNodesAt(const std::vector<OwnNodeRecord>& records, int64_t now_ms);
/** Their PeerIds: this device's own word for who may learn its address. */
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
