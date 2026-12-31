#include "product/AddressDisclosurePolicy.h"

#include "core/people/ContactIdentity.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

namespace pp::dude::product {
namespace {

using pp::core::Contact;
using pp::core::ContactIdKind;
using pp::core::TrustLevel;

constexpr const char* kAccount = "acct-carol";
constexpr const char* kPhone = "12D3KooWCarolPhone";
constexpr const char* kLaptop = "12D3KooWCarolLaptop";
constexpr const char* kOldTablet = "12D3KooWCarolOldTablet";

/** Carol's row: her account, and the devices it lists (a directory answer's, a card's merged in). */
Contact Carol(const TrustLevel trust = TrustLevel::Unknown) {
  Contact carol;
  carol.id = "c-carol";
  carol.local.trust = trust;
  carol.remote.ids = {{ContactIdKind::Account, kAccount, true}};
  carol.remote.endpoints = {{.peer_id = kPhone}, {.peer_id = kOldTablet}};
  pp::core::SyncContactMirrors(carol);
  return carol;
}

KeptCardDevices CardListing(std::vector<std::string> devices) {
  return [devices = std::move(devices)](const std::string& account) {
    return account == kAccount ? std::optional<std::vector<std::string>>(devices) : std::nullopt;
  };
}

// The kept account card is the account's word on its devices: a device its newest card dropped is not told our
// address, though the row still lists it; its other devices still are, and the account id too.
TEST(AddressDisclosurePolicyTest, AKeptCardsDevicesAreTheContactsDevices) {
  const auto policy = AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {Carol()}, {},
                                                 CardListing({kPhone, kLaptop}));
  EXPECT_TRUE(policy.contacts.contains(kPhone));
  EXPECT_TRUE(policy.contacts.contains(kLaptop)) << "a device the card lists and the row does not yet";
  EXPECT_FALSE(policy.contacts.contains(kOldTablet)) << "a device the newest card dropped";
  EXPECT_TRUE(policy.contacts.contains(kAccount));
  EXPECT_TRUE(policy.friendly.empty()) << "the tier is the row's";
}

// No account card kept (none, or only a key card): the row's devices stand; a row tied to no account: its own ids.
TEST(AddressDisclosurePolicyTest, WithNoAccountCardTheRowsDevicesStand) {
  const KeptCardDevices key_card_only = [](const std::string&) -> std::optional<std::vector<std::string>> {
    return std::nullopt;
  };
  const auto none =
      AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {Carol(TrustLevel::Friendly)}, {}, key_card_only);
  EXPECT_TRUE(none.contacts.contains(kPhone));
  EXPECT_TRUE(none.contacts.contains(kOldTablet));
  EXPECT_TRUE(none.friendly.contains(kOldTablet)) << "a Friendly row's devices are Friendly";

  Contact peer_only;
  peer_only.id = "c-peer";
  peer_only.remote.ids = {{ContactIdKind::PeerId, "12D3KooWPeerOnly", true}};
  peer_only.remote.multiaddrs = {"/ip4/10.0.0.5/udp/4001/adp/2/p2p/12D3KooWPeerOnlyOther"};
  pp::core::SyncContactMirrors(peer_only);
  const auto ids = AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {peer_only}, {},
                                              CardListing({kPhone}));
  EXPECT_TRUE(ids.contacts.contains("12D3KooWPeerOnly"));
  EXPECT_TRUE(ids.contacts.contains("12D3KooWPeerOnlyOther"));
  EXPECT_FALSE(ids.contacts.contains(kPhone)) << "another account's card";
}

// A Blocked contact is never told: every device known for it, the row's and its card's alike; our own devices are as
// trusted as a Friendly contact.
TEST(AddressDisclosurePolicyTest, ABlockedContactsEveryKnownDeviceIsBlocked) {
  const auto policy = AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {Carol(TrustLevel::Blocked)},
                                                 {"12D3KooWOwnOther"}, CardListing({kPhone, kLaptop}));
  for (const char* device : {kPhone, kLaptop, kOldTablet, kAccount}) {
    EXPECT_TRUE(policy.blocked.contains(device)) << device;
    EXPECT_FALSE(policy.contacts.contains(device)) << device;
  }
  EXPECT_TRUE(policy.contacts.contains("12D3KooWOwnOther"));
  EXPECT_TRUE(policy.friendly.contains("12D3KooWOwnOther"));
}

// Who is a contact's device for the hop policy: every row's (Blocked too) and its kept card's — wider than the audience.
TEST(AddressDisclosurePolicyTest, KnownContactDevicesHoldEveryRowsAndEveryKeptCards) {
  const auto known = KnownContactDevices({Carol(TrustLevel::Blocked)}, CardListing({kPhone, kLaptop}));
  EXPECT_EQ(known, (std::unordered_set<std::string>{kPhone, kLaptop, kOldTablet}));
}

} // namespace
} // namespace pp::dude::product
