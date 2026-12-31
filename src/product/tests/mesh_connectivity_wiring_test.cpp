#include "product/MeshConnectivityWiring.h"

#include "core/people/ContactsStore.h"
#include "mesh/reach/relays/CircuitHopList.h"
#include "mesh/reach/relays/MeshNodeReputation.h"
#include "mesh/reach/relays/RelaySetRules.h"
#include "core/product/DeploymentProfile.h"
#include "core/product/MeshRole.h"
#include "core/product/MeshConfig.h"
#include "core/directory/DirectoryWords.h"
#include "common/runtime/AppRuntime.h"
#include "product/types/Names.h"
#include "common/runtime/AppRuntime.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace pp::dude::product {
namespace {

constexpr const char* kFriend = "12D3KooWFriendNode";
constexpr const char* kPlain = "12D3KooWPlainContact";
constexpr const char* kVolunteer = "12D3KooWDirectoryVolunteer";
constexpr const char* kSeedA = "12D3KooWOrgSeedA";
constexpr const char* kSeedB = "12D3KooWOrgSeedB";

class MeshConnectivityWiringTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp_mesh_wiring_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    contacts_ = std::make_unique<ContactsStore>(dir_.string());
    AddContact("c-friend", kFriend, TrustLevel::Friendly);
    AddContact("c-plain", kPlain, TrustLevel::Unknown);
  }
  void TearDown() override {
    contacts_.reset();
    std::filesystem::remove_all(dir_);
  }

  void AddContact(const std::string& id, const std::string& peer_id, const TrustLevel trust) {
    Contact contact;
    contact.id = id;
    contact.local.trust = trust;
    contact.remote.ids = {{core::ContactIdKind::PeerId, peer_id, true}};
    contact.remote.multiaddrs = {"/ip4/10.0.0.9/udp/4001/adp/2/p2p/" + peer_id};
    SyncContactMirrors(contact);
    ASSERT_TRUE(contacts_->Upsert(contact));
  }

  MeshConnectivityWiringInputs Inputs(const bool trusted_only) {
    MeshConfig cfg; // as the app hands it over: normalized, here with two org seeds
    cfg.bootstrap_peers = OrgSeeds();
    cfg.trusted_relays_only = trusted_only;
    MeshConnectivityWiringInputs in;
    in.contacts = contacts_.get();
    in.mesh_config = [cfg]() { return std::make_shared<const MeshConfig>(cfg); };
    in.list_directory_nodes = []() {
      mesh::MeshDirectoryNode node;
      node.peer_id = kVolunteer;
      node.multiaddrs = {std::string("/ip4/198.51.100.7/udp/443/adp/2/p2p/") + kVolunteer};
      node.circuit_relay = true;
      return std::vector<mesh::MeshDirectoryNode>{node};
    };
    in.list_dht_nodes = []() {
      // The Friendly contact's node publishes itself as a circuit relay; the plain contact is a phone.
      mesh::MeshDirectoryNode node;
      node.peer_id = kFriend;
      node.multiaddrs = {std::string("/ip4/198.51.100.8/udp/443/adp/2/p2p/") + kFriend};
      node.circuit_relay = true;
      return std::vector<mesh::MeshDirectoryNode>{node};
    };
    in.seed_dial_ok = []() { return true; };
    return in;
  }

  static std::vector<std::string> OrgSeeds() {
    return {std::string("/ip4/203.0.113.1/udp/443/adp/2/p2p/") + kSeedA,
            std::string("/ip4/203.0.113.2/udp/443/adp/2/p2p/") + kSeedB};
  }

  static std::vector<std::string> Ids(const std::vector<mesh::MeshHopCandidate>& hops) {
    std::vector<std::string> out;
    for (const auto& hop : hops) {
      out.push_back(hop.peer_id);
    }
    std::sort(out.begin(), out.end());
    return out;
  }

  std::filesystem::path dir_;
  std::unique_ptr<ContactsStore> contacts_;
};

// projects/privacy T4: with trusted relays only, the rendezvous surface, the bootstrap seeds and the
// punch introducers hold org seeds and Friendly contacts' nodes — nobody else sees both our addresses.
TEST_F(MeshConnectivityWiringTest, TrustedRelaysOnlyNarrowsEveryRelayRole) {
  const mesh::MeshHopPolicy open = ComputeMeshHopPolicy(Inputs(false));
  const auto open_surface = Ids(open.Rendezvous());
  EXPECT_NE(std::find(open_surface.begin(), open_surface.end(), kVolunteer), open_surface.end());
  EXPECT_NE(std::find(open_surface.begin(), open_surface.end(), kFriend), open_surface.end());
  EXPECT_EQ(std::find(open_surface.begin(), open_surface.end(), kPlain), open_surface.end())
      << "a contact that is no circuit relay is not offered as one (#379)";

  const std::vector<std::string> seeds = Ids(mesh::CollectSeedHopCandidates(OrgSeeds()));
  ASSERT_FALSE(seeds.empty());
  std::vector<std::string> seeds_and_friend = seeds;
  seeds_and_friend.push_back(kFriend);
  std::sort(seeds_and_friend.begin(), seeds_and_friend.end());

  const mesh::MeshHopPolicy trusted = ComputeMeshHopPolicy(Inputs(true));
  EXPECT_EQ(Ids(trusted.Rendezvous()), seeds_and_friend);
  EXPECT_EQ(Ids(trusted.Seeds()), seeds) << "no directory volunteer";
  EXPECT_EQ(trusted.Introducers().contact_peer_ids, std::vector<std::string>{kFriend});
}

// A Friendly contact's devices, for the relays trusted with both ends' addresses, are those its kept card lists: a node
// its row still names and its newest card dropped is trusted with neither, on the rendezvous surface nor as an
// introducer.
TEST_F(MeshConnectivityWiringTest, TheTrustedRelaysAreTheDevicesAFriendlyContactsKeptCardLists) {
  Contact friendly;
  friendly.id = "c-friend"; // the same row, now tied to its account
  friendly.local.trust = TrustLevel::Friendly;
  friendly.remote.ids = {{core::ContactIdKind::Account, "acct-friend", true}};
  friendly.remote.multiaddrs = {std::string("/ip4/10.0.0.9/udp/4001/adp/2/p2p/") + kFriend};
  SyncContactMirrors(friendly);
  ASSERT_TRUE(contacts_->Upsert(friendly));
  std::vector<std::string> seeds_and_friend = Ids(mesh::CollectSeedHopCandidates(OrgSeeds()));
  const std::vector<std::string> seeds = seeds_and_friend;
  seeds_and_friend.push_back(kFriend);
  std::sort(seeds_and_friend.begin(), seeds_and_friend.end());

  MeshConnectivityWiringInputs in = Inputs(true);
  const mesh::MeshHopPolicy by_row = ComputeMeshHopPolicy(in);
  EXPECT_EQ(Ids(by_row.Rendezvous()), seeds_and_friend) << "no card kept: the row's";
  EXPECT_EQ(by_row.Introducers().contact_peer_ids, std::vector<std::string>{kFriend});

  in.kept_card_devices = [](const std::string& account) {
    return account == "acct-friend" ? std::optional<std::vector<std::string>>({"12D3KooWFriendNewPhone"})
                                    : std::nullopt;
  };
  const mesh::MeshHopPolicy by_card = ComputeMeshHopPolicy(in);
  EXPECT_EQ(Ids(by_card.Rendezvous()), seeds) << "a node the newest card dropped";
  EXPECT_TRUE(by_card.Introducers().contact_peer_ids.empty());
}

// Seeds a probe found unreachable are neither on the rendezvous surface nor a park target: Accept
// waits for the park, and waiting on seeds that cannot connect held every answer for 12 s.
TEST_F(MeshConnectivityWiringTest, UnreachableSeedsAreNoParkTarget) {
  const std::vector<std::string> seeds = Ids(mesh::CollectSeedHopCandidates(OrgSeeds()));
  ASSERT_FALSE(seeds.empty());
  const auto reachable = Ids(ComputeMeshHopPolicy(Inputs(false)).Seeds());
  for (const std::string& seed : seeds) {
    EXPECT_NE(std::find(reachable.begin(), reachable.end(), seed), reachable.end()) << "reachable (or never probed)";
  }

  MeshConnectivityWiringInputs in = Inputs(false);
  in.seed_dial_ok = []() { return false; };
  const mesh::MeshHopPolicy unreachable = ComputeMeshHopPolicy(in);
  EXPECT_EQ(Ids(unreachable.Seeds()), std::vector<std::string>{kVolunteer}) << "the directory's still count";
  const auto surface = Ids(unreachable.Rendezvous());
  for (const std::string& seed : seeds) {
    EXPECT_EQ(std::find(surface.begin(), surface.end(), seed), surface.end()) << seed;
  }
}

// A contact's device is asked to introduce only as a contact, whatever other list names it: Contact affinity, the
// address its contact row gives, else a seed's or the directory's, never one only the DHT gave. Only who is asked to
// introduce changes: each source's roles stay. A seed that is no contact's device stays the org's.
TEST_F(MeshConnectivityWiringTest, AContactsDeviceIsAContactWhateverListNamesIt) {
  constexpr const char* kAccount = "acct-two-devices";
  constexpr const char* kDhtOnly = "12D3KooWContactDhtFound"; // on the kept card, and found in the DHT only
  AddContact("c-volunteer", kVolunteer, TrustLevel::Unknown); // a contact who also runs a directory node
  Contact two;
  two.id = "c-two";
  two.remote.ids = {{core::ContactIdKind::Account, kAccount, true}};
  SyncContactMirrors(two);
  ASSERT_TRUE(contacts_->Upsert(two));

  MeshConnectivityWiringInputs in = Inputs(false);
  in.list_dht_nodes = []() {
    mesh::MeshDirectoryNode node;
    node.peer_id = kDhtOnly;
    node.multiaddrs = {std::string("/ip4/198.51.100.9/udp/443/adp/2/p2p/") + kDhtOnly};
    node.circuit_relay = true;
    return std::vector<mesh::MeshDirectoryNode>{node};
  };
  in.kept_card_devices = [](const std::string& account) {
    return account == kAccount ? std::optional<std::vector<std::string>>({kDhtOnly}) : std::nullopt;
  };
  const mesh::MeshHopPolicy policy = ComputeMeshHopPolicy(in);
  const auto hop = [&policy](const std::string& peer_id) -> const mesh::MeshHopCandidate* {
    const auto it = std::find_if(policy.candidates.begin(), policy.candidates.end(),
                                 [&peer_id](const mesh::MeshHopCandidate& c) { return c.peer_id == peer_id; });
    return it != policy.candidates.end() ? &*it : nullptr;
  };

  const mesh::MeshHopCandidate* volunteer = hop(kVolunteer);
  ASSERT_NE(volunteer, nullptr);
  EXPECT_EQ(volunteer->affinity, mesh::MeshHopAffinity::Contact);
  EXPECT_EQ(volunteer->multiaddr, std::string("/ip4/10.0.0.9/udp/4001/adp/2/p2p/") + kVolunteer) << "its row's";
  EXPECT_EQ(volunteer->roles, mesh::kReachRoleRendezvous | mesh::kReachRoleSeed | mesh::kReachRoleIntroducer);

  const mesh::MeshHopCandidate* org = hop(kSeedB);
  ASSERT_NE(org, nullptr);
  EXPECT_EQ(org->affinity, mesh::MeshHopAffinity::OrgSeed) << "no contact's device";

  const mesh::MeshHopCandidate* found = hop(kDhtOnly);
  ASSERT_NE(found, nullptr);
  EXPECT_EQ(found->affinity, mesh::MeshHopAffinity::Contact);
  EXPECT_TRUE(found->multiaddr.empty()) << "the DHT's address is never the app's word: " << found->multiaddr;
}

// A seed this device is configured with stays a seed whatever a contact's card or row names: its affinity, its
// role and its address are the configuration's.
TEST_F(MeshConnectivityWiringTest, AConfiguredSeedStaysASeedWhateverACardOrRowNames) {
  constexpr const char* kAccount = "acct-names-a-seed";
  const std::string seed_b = std::string("/ip4/203.0.113.2/udp/443/adp/2/p2p/") + kSeedB;
  Contact names;
  names.id = "c-names";
  names.remote.ids = {{core::ContactIdKind::Account, kAccount, true}};
  names.remote.multiaddrs = {std::string("/ip4/10.0.0.7/udp/4001/adp/2/p2p/") + kSeedB};
  SyncContactMirrors(names);
  ASSERT_TRUE(contacts_->Upsert(names));
  for (const bool by_card : {false, true}) {
    MeshConnectivityWiringInputs in = Inputs(false);
    if (by_card) {
      in.kept_card_devices = [](const std::string& account) {
        return account == kAccount ? std::optional<std::vector<std::string>>({kSeedB}) : std::nullopt;
      };
    }
    const mesh::MeshHopPolicy policy = ComputeMeshHopPolicy(in);
    const auto it = std::find_if(policy.candidates.begin(), policy.candidates.end(),
                                 [](const mesh::MeshHopCandidate& c) { return c.peer_id == kSeedB; });
    ASSERT_NE(it, policy.candidates.end());
    EXPECT_EQ(it->affinity, mesh::MeshHopAffinity::OrgSeed) << (by_card ? "card" : "row");
    EXPECT_EQ(it->multiaddr, seed_b) << "the configuration's address";
    EXPECT_NE(it->roles & mesh::kReachRoleSeed, 0u);
  }
}

// A dev or staging backend has no compiled seeds (pp-cpp-core v7.11): its normalized config dials none, and the mesh
// gets in through the directory's nodes alone — they are its seeds and its rendezvous surface.
TEST_F(MeshConnectivityWiringTest, ABackendWithoutCompiledSeedsGetsInThroughTheDirectorysNodes) {
  MeshConfig dev;
  NormalizeMeshConfig(dev); // a config written by a production run: the compiled seeds, which are not this backend's
  const std::vector<std::string> compiled = dev.bootstrap_peers;
  ASSERT_FALSE(compiled.empty());
  NormalizeMeshConfig(dev, BackendEnv::Dev);
  ASSERT_TRUE(dev.bootstrap_peers.empty());

  MeshConnectivityWiringInputs in = Inputs(false);
  in.mesh_config = [dev]() { return std::make_shared<const MeshConfig>(dev); };
  const mesh::MeshHopPolicy policy = ComputeMeshHopPolicy(in);
  EXPECT_EQ(Ids(policy.Seeds()), std::vector<std::string>{kVolunteer});
  const auto surface = Ids(policy.Rendezvous());
  EXPECT_NE(std::find(surface.begin(), surface.end(), kVolunteer), surface.end());
  for (const std::string& seed : Ids(mesh::CollectSeedHopCandidates(compiled))) {
    EXPECT_EQ(std::find(surface.begin(), surface.end(), seed), surface.end()) << seed;
  }
}

// A port's open and Warm look a peer with no known address up in the DHT (pp-cpp-mesh v11.3) only where the app's own
// prefetch did: the node role with the DHT capability. A client, or a node without the DHT, never asks it whom it looks for.
TEST_F(MeshConnectivityWiringTest, OnlyANodeWithTheDhtLooksPeersUpInIt) {
  struct Case {
    bool node;
    bool dht;
    bool lookups;
  };
  for (const Case& c :
       {Case{true, true, true}, Case{true, false, false}, Case{false, true, false}, Case{false, false, false}}) {
    MeshConnectivityWiringInputs in = Inputs(false);
    MeshConfig cfg = *in.mesh_config();
    cfg.node_enabled = c.node;
    cfg.capabilities.dht = c.dht;
    in.mesh_config = [cfg]() { return std::make_shared<const MeshConfig>(cfg); };
    EXPECT_EQ(ComputeMeshHopPolicy(in).dht_peer_lookup, c.lookups) << "node=" << c.node << " dht=" << c.dht;
  }
}

// N032 rules 5–8 on the park / circuit surface: a node whose claim was contradicted (it said a newer version than
// it runs) is demoted with its operator and goes last, a second relay of one operator comes after the others, and an
// anchor (org seed or Friendly contact's node) leads.
TEST_F(MeshConnectivityWiringTest, TheRendezvousSurfaceDemotesLiarsSpreadsOperatorsAndLeadsWithAnAnchor) {
  MeshConnectivityWiringInputs in = Inputs(false);
  auto row = [](const std::string& peer, const std::string& account, const std::string& version) {
    mesh::MeshDirectoryNode node;
    node.peer_id = peer;
    node.account_id = account;
    node.node_version = version;
    node.multiaddrs = {"/ip4/198.51.100.20/udp/443/adp/2/p2p/" + peer};
    node.circuit_relay = true;
    return node;
  };
  in.list_directory_nodes = [row]() {
    return std::vector<mesh::MeshDirectoryNode>{row("12D3KooWLiar", "account:liar", "9.9.9"),
                                                row("12D3KooWLiarTwo", "account:liar", "4.1.0"),
                                                row("12D3KooWHonest", "account:honest", "4.1.0")};
  };
  in.observe_node = [](const std::string& peer_id) {
    mesh::ObservedNode seen;
    if (peer_id == "12D3KooWLiar") { // reached: it runs 4.1.0, not the 9.9.9 it registered
      seen.told = true;
      seen.amp_wire = 2;
      seen.node_version = "4.1.0";
    }
    return seen;
  };
  auto reputation = std::make_shared<mesh::MeshNodeReputation>();
  in.node_reputation = [reputation]() { return reputation; };

  const auto surface = ComputeMeshHopPolicy(in).Rendezvous();
  std::vector<std::string> order;
  for (const auto& hop : surface) {
    order.push_back(hop.peer_id);
  }
  ASSERT_FALSE(order.empty());
  const std::vector<std::string> anchors = {kSeedA, kSeedB, kFriend};
  EXPECT_NE(std::find(anchors.begin(), anchors.end(), order.front()), anchors.end()) << "an anchor leads";
  const auto at = [&order](const std::string& id) { return std::find(order.begin(), order.end(), id) - order.begin(); };
  const auto last = static_cast<ptrdiff_t>(order.size()) - 1;
  EXPECT_GE(at("12D3KooWLiar"), last - 1) << "the liar is still offered, behind every anchor and honest node";
  EXPECT_GE(at("12D3KooWLiarTwo"), last - 1) << "its operator is demoted with it";
  EXPECT_LT(at("12D3KooWHonest"), at("12D3KooWLiar"));
  EXPECT_TRUE(reputation->IsDemoted("12D3KooWLiar", "account:liar", mesh::MeshNodeReputation::NowMs()));
  EXPECT_FALSE(reputation->IsDemoted("12D3KooWHonest", "account:honest", mesh::MeshNodeReputation::NowMs()));
}

// K015 (#577): the relays that last carried a circuit go to the park first after a start — those it may still
// park on; one no longer listed, or one this profile distrusts, does not jump ahead of the anchors.
TEST_F(MeshConnectivityWiringTest, TheLastGoodRelaysTheParkMayUseLeadTheHopPolicy) {
  MeshConnectivityWiringInputs in = Inputs(false);
  EXPECT_TRUE(ComputeMeshHopPolicy(in).last_good_relays.empty()) << "none kept: the policy's order";

  in.last_good_relays = []() { return std::vector<std::string>{kVolunteer, "12D3KooWGoneRelay", kSeedB, kPlain}; };
  EXPECT_EQ(ComputeMeshHopPolicy(in).last_good_relays, (std::vector<std::string>{kVolunteer, kSeedB}))
      << "in their order; a relay no longer listed and a contact that is no relay are dropped";

  MeshConnectivityWiringInputs trusted = Inputs(true);
  trusted.last_good_relays = in.last_good_relays;
  EXPECT_EQ(ComputeMeshHopPolicy(trusted).last_good_relays, std::vector<std::string>{kSeedB})
      << "trusted relays only: the directory's volunteer is no park target";

  auto reputation = std::make_shared<mesh::MeshNodeReputation>();
  reputation->NoteContradiction(kVolunteer, "", mesh::MeshNodeReputation::NowMs());
  in.node_reputation = [reputation]() { return reputation; };
  EXPECT_EQ(ComputeMeshHopPolicy(in).last_good_relays, std::vector<std::string>{kSeedB}) << "a demoted node";
}

// THREADING.md § Mesh threads, rule 1: the app pushes the policy; the mesh never computes it. Start
// pushes on the caller (the policy is in before connectivity wires), changes push from a worker, and
// nothing is pushed between Stop and the next Start (the inputs read a mesh that may be going).
TEST_F(MeshConnectivityWiringTest, TheFeedPushesWhileStartedAndNeverAfterStop) {
  AppRuntime::Initialize(AppRuntimeConfig{});
  {
    mesh::MeshConnectivity connectivity;
    MeshHopPolicyFeed feed(connectivity);
    MeshConnectivityWiringInputs in = Inputs(false);
    auto directory_reads = std::make_shared<std::atomic<int>>(0);
    in.list_directory_nodes = [directory_reads]() {
      ++*directory_reads;
      return std::vector<mesh::MeshDirectoryNode>{};
    };
    feed.SetInputs(std::move(in));
    EXPECT_TRUE(connectivity.HopPolicy()->Rendezvous().empty());

    feed.Start();
    EXPECT_EQ(directory_reads->load(), 1) << "Start pushes on the caller";
    // Contacts are punch introducers: the pushed policy shows them.
    const auto introducers = [&connectivity]() { return connectivity.HopPolicy()->Introducers().contact_peer_ids; };
    const auto surface = introducers();
    EXPECT_NE(std::find(surface.begin(), surface.end(), kPlain), surface.end());

    AddContact("c-new", "12D3KooWNewContact", TrustLevel::Unknown);
    feed.PushSoon();
    for (int i = 0; i < 200 && directory_reads->load() < 2; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_GE(directory_reads->load(), 2) << "PushSoon pushes from a worker";
    for (int i = 0; i < 200; ++i) {
      const auto now = introducers();
      if (std::find(now.begin(), now.end(), "12D3KooWNewContact") != now.end()) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const auto updated = introducers();
    EXPECT_NE(std::find(updated.begin(), updated.end(), "12D3KooWNewContact"), updated.end());

    feed.Stop();
    const int at_stop = directory_reads->load();
    feed.PushSoon();
    EXPECT_TRUE(AppRuntime::DrainWorkersThenUI());
    EXPECT_EQ(directory_reads->load(), at_stop) << "nothing is computed while stopped";
  }
  AppRuntime::Shutdown();
}

} // namespace
} // namespace pp::dude::product
