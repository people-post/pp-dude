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
  const auto policy =
      AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {Carol()}, {}, CardListing({kPhone, kLaptop}));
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
  const auto ids = AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {peer_only}, {}, CardListing({kPhone}));
  EXPECT_TRUE(ids.contacts.contains("12D3KooWPeerOnly"));
  EXPECT_TRUE(ids.contacts.contains("12D3KooWPeerOnlyOther"));
  EXPECT_FALSE(ids.contacts.contains(kPhone)) << "another account's card";
}

// A Blocked contact's block names its ids and the devices proven its account's: a device its card or row only names
// is neither blocked nor a contact's. Our own devices are as trusted as a Friendly contact.
TEST(AddressDisclosurePolicyTest, ABlockedAccountsProvenDevicesAreBlockedAndOnlyThose) {
  const auto policy =
      AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {Carol(TrustLevel::Blocked)}, {"12D3KooWOwnOther"},
                                 CardListing({kPhone, kLaptop}), {}, CardListing({kPhone}));
  EXPECT_TRUE(policy.blocked.contains(kPhone)) << "proven its account's";
  EXPECT_TRUE(policy.blocked.contains(kAccount));
  for (const char* named : {kLaptop, kOldTablet}) {
    EXPECT_FALSE(policy.blocked.contains(named)) << named << ": only named";
  }
  for (const char* device : {kPhone, kLaptop, kOldTablet, kAccount}) {
    EXPECT_FALSE(policy.contacts.contains(device)) << device;
  }
  EXPECT_TRUE(policy.contacts.contains("12D3KooWOwnOther"));
  EXPECT_TRUE(policy.friendly.contains("12D3KooWOwnOther"));
}

// A Blocked row tied to no account blocks the PeerId it is: that is what the person blocked. A PeerId its endpoints
// name is a statement, and blocks nothing.
TEST(AddressDisclosurePolicyTest, ABlockedRowWithNoAccountBlocksThePeerIdItIs) {
  Contact stranger;
  stranger.id = "c-stranger";
  stranger.local.trust = TrustLevel::Blocked;
  stranger.remote.ids = {{ContactIdKind::PeerId, "12D3KooWStranger", true}};
  stranger.remote.endpoints = {{.peer_id = "12D3KooWNamedByIt"}};
  pp::core::SyncContactMirrors(stranger);
  const auto policy = AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {stranger});
  EXPECT_TRUE(policy.blocked.contains("12D3KooWStranger"));
  EXPECT_FALSE(policy.blocked.contains("12D3KooWNamedByIt"));

  // A row that gains an account is judged as an account's: its devices by proof.
  Contact with_account = stranger;
  with_account.remote.ids.front().primary = false;
  with_account.remote.ids.insert(with_account.remote.ids.begin(), {ContactIdKind::Account, kAccount, true});
  pp::core::SyncContactMirrors(with_account);
  EXPECT_FALSE(AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {with_account}, {}, {}, {}, {})
                   .blocked.contains("12D3KooWStranger"))
      << "not proven its account's";
  EXPECT_TRUE(AddressDisclosurePolicyFor(mesh::DirectAudience::Contacts, {with_account}, {}, {}, {},
                                         CardListing({"12D3KooWStranger"}))
                  .blocked.contains("12D3KooWStranger"))
      << "proven";
}

// A device proven a Blocked account's is never blocked when this device's own word or another contact vouches for it:
// our own device, an unblocked contact's (by its kept card, else its row) or a configured seed.
TEST(AddressDisclosurePolicyTest, ABlockedAccountsProofNeverOverridesOurWordOrAnotherContacts) {
  const std::string own = "12D3KooWOwnOther";
  const std::string bobs = "12D3KooWBobPhone";
  const std::string seed = "12D3KooWSeed";
  const std::string bobs_dropped = "12D3KooWBobOldPhone"; // on Bob's row, not on his newest card
  Contact bob;
  bob.id = "c-bob";
  bob.remote.ids = {{ContactIdKind::Account, "acct-bob", true}};
  bob.remote.endpoints = {{.peer_id = bobs}, {.peer_id = bobs_dropped}};
  pp::core::SyncContactMirrors(bob);
  const KeptCardDevices cards = [bobs](const std::string& account) -> std::optional<std::vector<std::string>> {
    return account == "acct-bob" ? std::optional<std::vector<std::string>>({bobs}) : std::nullopt;
  };
  const KeptCardDevices proven = CardListing({kPhone, own, bobs, seed, bobs_dropped});
  for (const mesh::DirectAudience audience : {mesh::DirectAudience::Contacts, mesh::DirectAudience::Everyone}) {
    const auto policy =
        AddressDisclosurePolicyFor(audience, {Carol(TrustLevel::Blocked), bob}, {own}, cards, {seed}, proven);
    for (const std::string& vouched : {own, bobs}) {
      EXPECT_FALSE(policy.IsBlocked(vouched)) << vouched;
      EXPECT_TRUE(policy.AllowsDirect(vouched)) << vouched;
    }
    EXPECT_FALSE(policy.IsBlocked(seed));
    EXPECT_EQ(policy.AllowsDirect(seed), audience == mesh::DirectAudience::Everyone);
    EXPECT_TRUE(policy.IsBlocked(kPhone)) << "proven, and vouched for by no one";
    EXPECT_TRUE(policy.IsBlocked(bobs_dropped)) << "Bob's newest card no longer names it";
    EXPECT_TRUE(policy.IsBlocked(kAccount));
  }
}

// Who is a contact's device for the hop policy: every row's (Blocked too) and its kept card's — wider than the audience.
TEST(AddressDisclosurePolicyTest, KnownContactDevicesHoldEveryRowsAndEveryKeptCards) {
  const auto known = KnownContactDevices({Carol(TrustLevel::Blocked)}, CardListing({kPhone, kLaptop}));
  EXPECT_EQ(known, (std::unordered_set<std::string>{kPhone, kLaptop, kOldTablet}));
}

// The session's other lists read a contact's devices as the audience does: the relays serve and the Friendly set trusts
// the devices its kept card lists (a device the newest card dropped is in neither); a LAN announcement is taken from
// any device known for it. A Blocked contact adds nothing to any list, but a device another contact names stays, by
// that contact.
TEST(AddressDisclosurePolicyTest, TheSessionsListsReadAContactsDevicesAsItsKeptCardListsThem) {
  const auto sets = ContactDeviceSetsFor({Carol(TrustLevel::Friendly)}, CardListing({kPhone, kLaptop}));
  EXPECT_EQ(sets.admitted, (std::unordered_set<std::string>{kPhone, kLaptop}));
  EXPECT_EQ(sets.friendly, (std::unordered_set<std::string>{kPhone, kLaptop})) << "a device the newest card dropped";
  EXPECT_EQ(sets.lan, (std::unordered_set<std::string>{kPhone, kLaptop, kOldTablet}));

  const auto plain = ContactDeviceSetsFor({Carol()}, CardListing({kPhone}));
  EXPECT_EQ(plain.admitted, (std::unordered_set<std::string>{kPhone}));
  EXPECT_TRUE(plain.friendly.empty()) << "the tier is the row's";

  const std::string shared = "12D3KooWShared";
  Contact blocked = Carol(TrustLevel::Blocked);
  blocked.remote.endpoints.push_back({.peer_id = shared});
  pp::core::SyncContactMirrors(blocked);
  Contact dave;
  dave.id = "c-dave";
  dave.local.trust = TrustLevel::Friendly;
  dave.remote.ids = {{ContactIdKind::PeerId, shared, true}};
  pp::core::SyncContactMirrors(dave);
  const auto both = ContactDeviceSetsFor({blocked, dave}, CardListing({kPhone, kLaptop}));
  for (const auto* set : {&both.admitted, &both.friendly, &both.lan}) {
    EXPECT_EQ(*set, (std::unordered_set<std::string>{shared})) << "only the device the unblocked contact names";
  }
}

// A call's warm-up goes by the contact's account (the transport adds its kept card's devices); the DHT may be asked for
// each device its kept card lists, else its row's; a Blocked contact's devices are asked for by none.
TEST(AddressDisclosurePolicyTest, ACallWarmsAContactByItsAccountAndLooksUpItsCardsDevices) {
  const auto by_account = PeerWarmTargetsFor(kAccount, Carol(), CardListing({kPhone, kLaptop}));
  EXPECT_EQ(by_account.key, kAccount);
  EXPECT_EQ(by_account.devices, (std::vector<std::string>{kPhone, kLaptop}));

  const auto by_device = PeerWarmTargetsFor(kOldTablet, Carol(), CardListing({kPhone}));
  EXPECT_EQ(by_device.key, kAccount) << "a device's identity warms its contact's account";
  EXPECT_EQ(by_device.devices, (std::vector<std::string>{kPhone})) << "a device the newest card dropped";

  const auto no_card = PeerWarmTargetsFor(kAccount, Carol(), {});
  EXPECT_EQ(no_card.devices, (std::vector<std::string>{kPhone, kOldTablet})) << "the row's";

  const auto blocked = PeerWarmTargetsFor(kAccount, Carol(TrustLevel::Blocked), CardListing({kPhone}));
  EXPECT_EQ(blocked.key, kAccount);
  EXPECT_TRUE(blocked.devices.empty());

  Contact peer_only;
  peer_only.id = "c-peer";
  peer_only.remote.ids = {{ContactIdKind::PeerId, "12D3KooWPeerOnly", true}};
  pp::core::SyncContactMirrors(peer_only);
  EXPECT_EQ(PeerWarmTargetsFor("12D3KooWPeerOnly", peer_only, {}).key, "12D3KooWPeerOnly") << "no account: its device";

  const std::string erin = "account:erin";
  const KeptCardDevices erins = [&erin](const std::string& account) {
    return account == erin ? std::optional<std::vector<std::string>>({kLaptop}) : std::nullopt;
  };
  const auto stranger_account = PeerWarmTargetsFor(erin, std::nullopt, erins);
  EXPECT_EQ(stranger_account.key, erin);
  EXPECT_EQ(stranger_account.devices, (std::vector<std::string>{kLaptop})) << "no contact: the kept card's";
  EXPECT_TRUE(PeerWarmTargetsFor("account:nobody", std::nullopt, erins).devices.empty()) << "no card kept for it";
  const auto stranger_device = PeerWarmTargetsFor("12D3KooWStranger", std::nullopt, {});
  EXPECT_EQ(stranger_device.key, "12D3KooWStranger");
  EXPECT_EQ(stranger_device.devices, (std::vector<std::string>{"12D3KooWStranger"}));
}

} // namespace
} // namespace pp::dude::product
