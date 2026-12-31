#include "product/OwnNodes.h"

#include "core/base/Iso8601.h"

#include <gtest/gtest.h>

#include <optional>
#include <unordered_set>
#include <string>
#include <vector>

namespace pp::dude::product {
namespace {

using pp::core::AmpRelay;
using pp::core::RelayId;
using pp::core::RelayRegistrationRecord;
using pp::delivery::NodeRelayStatus;

constexpr int64_t kNow = 1'800'000'000'000;

RelayId Relay(const uint8_t fill) {
  const std::vector<uint8_t> raw(pp::core::kRelayIdBytes, fill);
  return RelayId::FromRaw(raw).value();
}

std::string Addr(const std::string& host, const std::string& peer_id) {
  return "/ip4/" + host + "/udp/4001/adp/2/p2p/" + peer_id;
}

NodeRelayStatus Node(const uint8_t relay, const std::string& peer_id, const bool ours, const std::string& owner,
                     const RelayRegistrationRecord::State state, const std::string& expires_at = {}) {
  NodeRelayStatus status;
  status.key = "node:" + peer_id;
  status.relay_id = Relay(relay);
  status.peer_id = peer_id;
  status.ours = ours;
  status.owner = owner;
  status.registration.state = state;
  status.registration.expires_at = expires_at;
  return status;
}

std::vector<std::string> PeerIds(const std::vector<pp::live::LiveOwnNode>& nodes) {
  std::vector<std::string> out;
  for (const auto& node : nodes) {
    out.push_back(node.peer_id);
  }
  return out;
}

// The nodes this person owns are theirs whatever their registration there says; a friend's node counts while a
// registration there is in force, and goes at the first read after it ended. Owned ones come first.
TEST(OwnNodesTest, OwnedNodesAndNodesWithARegistrationInForceAreTheList) {
  const std::string later = pp::core::FormatIso8601UnixMs(kNow + 60'000);
  const std::string past = pp::core::FormatIso8601UnixMs(kNow - 60'000);
  const std::vector<NodeRelayStatus> statuses = {
      Node(1, "12D3KooWFriendNode", false, "account:friend", RelayRegistrationRecord::State::Registered, later),
      Node(2, "12D3KooWOwnNode", true, "account:me", RelayRegistrationRecord::State::Unknown),
      Node(3, "12D3KooWEnded", false, "account:friend", RelayRegistrationRecord::State::Registered, past),
      Node(4, "12D3KooWFailed", false, "account:friend", RelayRegistrationRecord::State::Failed),
      Node(5, "12D3KooWExpired", false, "account:friend", RelayRegistrationRecord::State::Expired, later),
      Node(6, "12D3KooWNoEnd", false, "account:friend", RelayRegistrationRecord::State::Registered),
      Node(7, "12D3KooWUnreadableEnd", false, "account:friend", RelayRegistrationRecord::State::Registered, "soon"),
      Node(8, "", true, "account:me", RelayRegistrationRecord::State::Registered),
  };
  const auto records = OwnNodeRecordsFrom(statuses, {}, {});
  EXPECT_EQ(PeerIds(OwnNodesAt(records, kNow)),
            (std::vector<std::string>{"12D3KooWOwnNode", "12D3KooWFriendNode", "12D3KooWNoEnd"}));
  EXPECT_EQ(PeerIds(OwnNodesAt(records, kNow + 120'000)),
            (std::vector<std::string>{"12D3KooWOwnNode", "12D3KooWNoEnd"}))
      << "a registration that ended since is out at the next read";
  const auto at_now = OwnNodesAt(records, kNow);
  EXPECT_TRUE(at_now[0].owned);
  EXPECT_FALSE(at_now[1].owned);
}

// A node's addresses are those the records hold for its relay, best first; one that names another PeerId is dropped.
TEST(OwnNodesTest, ANodesAddressesAreItsRecordsThatNameIt) {
  const std::vector<AmpRelay> entries = {
      {.relay_id = Relay(2),
       .hints = {Addr("203.0.113.5", "12D3KooWOwnNode"), Addr("192.168.1.20", "12D3KooWOwnNode"),
                 Addr("198.51.100.9", "12D3KooWSomeoneElse"), "/ip4/198.51.100.10/udp/4001/adp/2"}},
      {.relay_id = Relay(9), .hints = {Addr("198.51.100.11", "12D3KooWOwnNode")}},
  };
  const auto nodes = OwnNodesAt(
      OwnNodeRecordsFrom({Node(2, "12D3KooWOwnNode", true, "account:me", RelayRegistrationRecord::State::Unknown)},
                         entries, {}),
      kNow);
  ASSERT_EQ(nodes.size(), 1u);
  EXPECT_EQ(nodes[0].multiaddrs, (std::vector<std::string>{Addr("203.0.113.5", "12D3KooWOwnNode"),
                                                           Addr("192.168.1.20", "12D3KooWOwnNode")}));
}

// A friend's node names its owner only when that is proved from both sides: the certificate's owner (the record's)
// and the owner's kept card listing the relay.
TEST(OwnNodesTest, AFriendsNodeNamesItsOwnerOnlyWhenTheOwnersCardListsIt) {
  const std::vector<NodeRelayStatus> statuses = {
      Node(1, "12D3KooWListed", false, "account:friend", RelayRegistrationRecord::State::Registered),
      Node(2, "12D3KooWNotListed", false, "account:friend", RelayRegistrationRecord::State::Registered),
      Node(3, "12D3KooWNoCard", false, "account:other", RelayRegistrationRecord::State::Registered),
  };
  const OwnedRelaysOf cards = [](const std::string& account) -> std::optional<std::vector<RelayId>> {
    if (account == "account:friend") {
      return std::vector<RelayId>{Relay(1)};
    }
    return std::nullopt;
  };
  const auto nodes = OwnNodesAt(OwnNodeRecordsFrom(statuses, {}, cards), kNow);
  ASSERT_EQ(nodes.size(), 3u);
  EXPECT_EQ(nodes[0].owner_account, "account:friend");
  EXPECT_TRUE(nodes[1].owner_account.empty()) << "its owner's card does not list it";
  EXPECT_TRUE(nodes[2].owner_account.empty()) << "no card kept for its owner";
  EXPECT_TRUE(OwnNodesAt(OwnNodeRecordsFrom(statuses, {}, {}), kNow)[0].owner_account.empty()) << "no cards read";
}

// A node whose certificate names a Blocked person as its owner is not handed to calls; a registration there still
// stands, so it stays vouched for. A node this person owns is theirs whoever the record names.
TEST(OwnNodesTest, ANodeABlockedPersonOwnsIsNotForCalls) {
  const std::vector<NodeRelayStatus> statuses = {
      Node(1, "12D3KooWBlockedOwners", false, "account:blocked", RelayRegistrationRecord::State::Registered),
      Node(2, "12D3KooWFriends", false, "account:friend", RelayRegistrationRecord::State::Registered),
      Node(3, "12D3KooWOwnNode", true, "account:blocked", RelayRegistrationRecord::State::Unknown),
  };
  const BlockedAccount blocked = [](const std::string& account) { return account == "account:blocked"; };
  OwnNodes nodes;
  nodes.Set(OwnNodeRecordsFrom(statuses, {}, {}, blocked));
  EXPECT_EQ(PeerIds(nodes.List()), (std::vector<std::string>{"12D3KooWOwnNode", "12D3KooWFriends"}));
  EXPECT_EQ(nodes.Vouched(),
            (std::unordered_set<std::string>{"12D3KooWBlockedOwners", "12D3KooWFriends", "12D3KooWOwnNode"}));
}

// The session's copy answers from memory on any thread, as set last.
TEST(OwnNodesTest, TheSessionsCopyIsTheLastSet) {
  OwnNodes nodes;
  EXPECT_TRUE(nodes.List().empty());
  nodes.Set(OwnNodeRecordsFrom(
      {Node(2, "12D3KooWOwnNode", true, "account:me", RelayRegistrationRecord::State::Unknown)}, {}, {}));
  EXPECT_EQ(nodes.Vouched(), (std::unordered_set<std::string>{"12D3KooWOwnNode"}));
  nodes.Clear();
  EXPECT_TRUE(nodes.Vouched().empty());
}

} // namespace
} // namespace pp::dude::product
