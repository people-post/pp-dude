#include "product/OwnNodes.h"

#include "common/Utilities.h"
#include "core/base/Iso8601.h"
#include "core/types/MultiaddrPeerId.h"

#include <algorithm>
#include <utility>

namespace pp::dude::product {

namespace {

using pp::core::RelayRegistrationRecord;

/** The addresses the records hold for `relay_id`, best first, those that name `peer_id` only. */
std::vector<std::string> AddressesOf(const pp::core::RelayId& relay_id, const std::string& peer_id,
                                     const std::vector<pp::core::AmpRelay>& card_entries) {
  std::vector<std::string> out;
  for (const pp::core::AmpRelay& entry : card_entries) {
    if (!(entry.relay_id == relay_id)) {
      continue;
    }
    for (const std::string& hint : entry.hints) {
      if (pp::core::PeerIdFromMultiaddr(hint) == peer_id && std::find(out.begin(), out.end(), hint) == out.end()) {
        out.push_back(hint);
      }
    }
  }
  return out;
}

/** The owner's kept card lists `relay_id` among its own. */
bool CardListsRelay(const std::string& owner, const pp::core::RelayId& relay_id, const OwnedRelaysOf& owned_relays_of) {
  if (owner.empty() || !owned_relays_of) {
    return false;
  }
  const std::optional<std::vector<pp::core::RelayId>> owned = owned_relays_of(owner);
  return owned && std::find(owned->begin(), owned->end(), relay_id) != owned->end();
}

} // namespace

std::vector<OwnNodeRecord> OwnNodeRecordsFrom(const std::vector<pp::delivery::NodeRelayStatus>& statuses,
                                              const std::vector<pp::core::AmpRelay>& card_entries,
                                              const OwnedRelaysOf& owned_relays_of, const BlockedAccount& blocked) {
  std::vector<OwnNodeRecord> owned;
  std::vector<OwnNodeRecord> registered;
  for (const pp::delivery::NodeRelayStatus& status : statuses) {
    if (status.peer_id.empty()) {
      continue;
    }
    OwnNodeRecord record;
    record.node.peer_id = status.peer_id;
    record.node.multiaddrs = AddressesOf(status.relay_id, status.peer_id, card_entries);
    if (status.ours) {
      record.node.owned = true;
      owned.push_back(std::move(record));
      continue;
    }
    if (status.registration.state != RelayRegistrationRecord::State::Registered) {
      continue; // a friend's node counts while we are registered there
    }
    if (!status.registration.expires_at.empty()) {
      const std::optional<int64_t> until = pp::core::ParseIso8601UnixMs(status.registration.expires_at);
      if (!until) {
        continue; // an end it cannot read: not in force for this device
      }
      record.until_ms = *until;
    }
    if (CardListsRelay(status.owner, status.relay_id, owned_relays_of)) {
      record.node.owner_account = status.owner;
    }
    record.for_calls = status.owner.empty() || !blocked || !blocked(status.owner);
    registered.push_back(std::move(record));
  }
  for (OwnNodeRecord& record : registered) {
    owned.push_back(std::move(record));
  }
  return owned;
}

namespace {

bool InForce(const OwnNodeRecord& record, const int64_t now_ms) {
  return !record.until_ms || *record.until_ms > now_ms;
}

} // namespace

std::vector<pp::live::LiveOwnNode> OwnNodesAt(const std::vector<OwnNodeRecord>& records, const int64_t now_ms) {
  std::vector<pp::live::LiveOwnNode> out;
  for (const OwnNodeRecord& record : records) {
    if (record.for_calls && InForce(record, now_ms)) {
      out.push_back(record.node);
    }
  }
  return out;
}

std::unordered_set<std::string> VouchedNodesAt(const std::vector<OwnNodeRecord>& records, const int64_t now_ms) {
  std::unordered_set<std::string> out;
  for (const OwnNodeRecord& record : records) {
    if (InForce(record, now_ms)) {
      out.insert(record.node.peer_id);
    }
  }
  return out;
}

void OwnNodes::Set(std::vector<OwnNodeRecord> records) {
  auto next = std::make_shared<const std::vector<OwnNodeRecord>>(std::move(records));
  std::lock_guard lock(mutex_);
  records_ = std::move(next);
}

std::shared_ptr<const std::vector<OwnNodeRecord>> OwnNodes::Records() const {
  std::lock_guard lock(mutex_);
  return records_;
}

std::vector<pp::live::LiveOwnNode> OwnNodes::List() const {
  return OwnNodesAt(*Records(), util::NowUnixMs());
}

std::unordered_set<std::string> OwnNodes::Vouched() const {
  return VouchedNodesAt(*Records(), util::NowUnixMs());
}

} // namespace pp::dude::product
