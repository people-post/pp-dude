#include "product/ProductMesh.h"

#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "core/crypto/CryptoConstants.h"
#include "core/people/IAccountCardKeeper.h"
#include "core/people/OwnCards.h"
#include "product/ProductOwners.h"
#include "mesh/host/AmpLinkConfig.h"
#include "mesh/l4/circuit/serve/CircuitRelayServer.h"
#include "mesh/l4/media_relay/serve/MediaRelayServer.h"
#include "mesh/reach/relays/CircuitHopList.h"
#include "mesh/reach/relays/LastGoodRelayStore.h"
#include "mesh/types/RelayScope.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

ByteVector TestDek() {
  ByteVector dek(kDataEncryptionKeySize);
  for (size_t i = 0; i < dek.size(); ++i) {
    dek[i] = static_cast<uint8_t>(0x5a + i);
  }
  return dek;
}

// The app's mesh is built for the profile's role (capability-repos P1, messaging -> node): a client
// serves nothing inbound; a node serves what its capabilities say, and follows them when they change.
class ProductMeshTest : public ::testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize(ProductRuntimeConfig());
    dir_ = std::filesystem::temp_directory_path() / ("pp_browser_product_mesh_" + util::GenerateUuid());
    identity_ = std::make_unique<IdentityStore>(dir_.string(), "test");
    ASSERT_TRUE(identity_->SetDek(TestDek()));
    ASSERT_TRUE(identity_->LoadOrCreate());
  }
  void TearDown() override {
    mesh_.Stop();
    mesh_.Release();
    identity_.reset();
    AppRuntime::Shutdown();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  /**
   * Starts the mesh on an ephemeral UDP port with no seeds: `node` with a circuit relay, no media relay; `limits`, the
   * config's mesh.limits.
   */
  mesh::MeshHost* Start(bool node, bool mobile = false, mesh::MeshLimits limits = {}) {
    ProductMesh::StartRequest request;
    request.mobile = mobile;
    request.mesh.limits = limits;
    request.mesh.mesh_enabled = true;
    request.mesh.amp_udp_port = 0;
    request.mesh.node_enabled = node;
    request.mesh.capabilities.circuit_relay = true;
    request.mesh.capabilities.media_relay = false;
    request.identity = identity_.get();
    auto started = mesh_.Start(std::move(request));
    EXPECT_TRUE(started) << (started ? "" : started.error().message);
    return started ? *started : nullptr;
  }

  std::filesystem::path dir_;
  std::unique_ptr<IdentityStore> identity_;
  ProductMesh mesh_;
};

TEST_F(ProductMeshTest, AClientServesNothingInbound) {
  mesh::MeshHost* mesh = Start(false);
  ASSERT_NE(mesh, nullptr);
  ASSERT_TRUE(mesh->IsRunning());
  EXPECT_FALSE(mesh->Serving().circuit_relay);
  MeshConfig config;
  config.node_enabled = false;
  config.capabilities.circuit_relay = true;
  mesh_.ApplyServing(config);
  EXPECT_FALSE(mesh->Serving().circuit_relay) << "a client serves nothing, whatever its capabilities say";
  EXPECT_FALSE(mesh->Serving().media_relay);
}

TEST_F(ProductMeshTest, ANodeServesWhatItsCapabilitiesSay) {
  mesh::MeshHost* mesh = Start(true);
  ASSERT_NE(mesh, nullptr);
  EXPECT_TRUE(mesh->Serving().circuit_relay) << "a node with a circuit relay hosts it";
  MeshConfig config;
  config.node_enabled = true;
  config.capabilities.circuit_relay = true;
  mesh_.ApplyServing(config);
  EXPECT_TRUE(mesh->Serving().circuit_relay);

  config.capabilities.circuit_relay = false;
  mesh_.ApplyServing(config);
  EXPECT_FALSE(mesh->Serving().circuit_relay) << "the capability turned off: no new circuits";
}

// A desktop in the node role carries group calls from its start: the media relay its capabilities name is served
// (pp-specs DG015 7: until the node runs beside the app, the node role is what carries its owner's group call).
TEST_F(ProductMeshTest, ADesktopInTheNodeRoleServesTheMediaRelayFromItsStart) {
  const auto start = [this](const bool node) {
    ProductMesh::StartRequest request;
    request.mesh.mesh_enabled = true;
    request.mesh.amp_udp_port = 0;
    request.mesh.node_enabled = node;
    request.mesh.capabilities.media_relay = true;
    request.identity = identity_.get();
    auto started = mesh_.Start(std::move(request));
    EXPECT_TRUE(started) << (started ? "" : started.error().message);
    return started ? *started : nullptr;
  };
  mesh::MeshHost* node = start(true);
  ASSERT_NE(node, nullptr);
  EXPECT_TRUE(node->Serving().media_relay) << "the node role serves the media relay it names";
  mesh_.Stop();
  mesh_.Release();

  mesh::MeshHost* desktop = start(false);
  ASSERT_NE(desktop, nullptr);
  EXPECT_FALSE(desktop->Serving().media_relay) << "a client serves none, whatever its capabilities say";
}

// A client's DHT and directory are the mesh's client setup: it asks, and serves neither. A node's stay pp-node's
// hosting, and serve what its capabilities say (pp-specs DG015 7, step 2).
TEST_F(ProductMeshTest, AClientsQueriesServeNoDhtNorDirectoryAndANodesServeThem) {
  const auto configure = [this](const bool node) {
    ProductMesh::QueryInputs inputs;
    inputs.mesh.node_enabled = node;
    inputs.mesh.capabilities.dht = true;
    inputs.identity = identity_.get();
    mesh_.ConfigureQueries(inputs);
  };
  // The hosting changes on the mesh's lane: wait up to 2 s for what a node serves, give a client 0.5 s.
  const auto serving_within = [](mesh::MeshHost* mesh, const auto& served, const int tries) {
    for (int i = 0; i < tries; ++i) {
      if (served(mesh->Serving())) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
  };
  const auto dht_and_directory = [](const mesh::MeshServing& s) { return s.dht && s.directory; };
  const auto dht_or_directory = [](const mesh::MeshServing& s) { return s.dht || s.directory; };

  mesh::MeshHost* desktop = Start(false);
  ASSERT_NE(desktop, nullptr);
  configure(false);
  EXPECT_FALSE(serving_within(desktop, dht_or_directory, 25))
      << "a client takes no part in the DHT, serves no directory";
  mesh_.Stop();
  mesh_.Release();

  ProductMesh::StartRequest request;
  request.mesh.mesh_enabled = true;
  request.mesh.amp_udp_port = 0;
  request.mesh.node_enabled = true;
  request.mesh.capabilities.dht = true;
  request.identity = identity_.get();
  auto started = mesh_.Start(std::move(request));
  ASSERT_TRUE(started) << started.error().message;
  configure(true);
  EXPECT_TRUE(serving_within(*started, dht_and_directory, 100)) << "a node with the DHT serves it and the directory";
}

// The mesh's role (CR031 step 8) sets its link table and Amp's budgets: a phone's on a phone, a desktop's otherwise;
// a node serves others, and says so (mesh v12's Start refuses a Phone or Desktop that serves).
TEST_F(ProductMeshTest, TheMeshRunsAsThePhoneOrTheDesktopItIsOn) {
  mesh::MeshHost* desktop = Start(false);
  ASSERT_NE(desktop, nullptr);
  EXPECT_EQ(desktop->OperatorSnapshot().role, mesh::MeshRole::Desktop);
  mesh_.Stop();
  mesh_.Release();

  mesh::MeshHost* phone = Start(false, /*mobile=*/true);
  ASSERT_NE(phone, nullptr);
  EXPECT_EQ(phone->OperatorSnapshot().role, mesh::MeshRole::Phone);
}

TEST_F(ProductMeshTest, ANodeRunsAsAServingNode) {
  mesh::MeshHost* node = Start(true);
  ASSERT_NE(node, nullptr);
  EXPECT_EQ(node->OperatorSnapshot().role, mesh::MeshRole::ServingNode);
}

// The config's mesh.limits override the role's preset on every role's path: a device's as a node's (CR031 step 9).
TEST_F(ProductMeshTest, TheConfigsLimitsOverrideTheRolesPreset) {
  mesh::MeshLimits limits;
  limits.max_links = 40;
  limits.opens = 0; // a budget off
  mesh::MeshHost* desktop = Start(false, false, limits);
  ASSERT_NE(desktop, nullptr);
  EXPECT_EQ(desktop->Limits().max_links, std::optional<size_t>(40));
  EXPECT_EQ(desktop->Limits().opens, std::optional<uint32_t>(0));
  EXPECT_EQ(desktop->Limits().per_source, mesh::PresetFor(mesh::MeshRole::Desktop).per_source) << "the rest: preset";
  mesh_.Stop();
  mesh_.Release();

  mesh::MeshHost* node = Start(true, false, limits);
  ASSERT_NE(node, nullptr);
  EXPECT_EQ(node->Limits().max_links, std::optional<size_t>(40));
  EXPECT_EQ(node->Limits().per_source, mesh::PresetFor(mesh::MeshRole::ServingNode).per_source);
}

// K015 (#577): the relays the last run's circuits used are read at the mesh's start, from the profile, and the hop
// policy hands them to the park from its first push — those it may still park on.
TEST_F(ProductMeshTest, TheLastRunsGoodRelaysReachTheParkFromTheStart) {
  constexpr const char* kSeed = "12D3KooWLastGoodSeed";
  {
    mesh::LastGoodRelayStore last_run(MeshLastGoodRelaysPath(dir_.string()));
    last_run.Note("12D3KooWNoLongerListed");
    last_run.Note(kSeed);
    last_run.Save();
  }
  ProductMesh::StartRequest request;
  request.mesh.mesh_enabled = true;
  request.mesh.amp_udp_port = 0;
  request.identity = identity_.get();
  request.profile_data_dir = dir_.string();
  auto started = mesh_.Start(std::move(request));
  ASSERT_TRUE(started) << started.error().message;
  EXPECT_EQ(mesh_.LastGoodRelays(), (std::vector<std::string>{kSeed, "12D3KooWNoLongerListed"}));

  MeshConfig cfg;
  cfg.bootstrap_peers = {std::string("/ip4/203.0.113.1/udp/443/adp/2/p2p/") + kSeed};
  MeshConnectivityWiringInputs inputs;
  inputs.mesh = [mesh = *started]() { return mesh; };
  inputs.mesh_config = [cfg]() { return std::make_shared<const MeshConfig>(cfg); };
  mesh_.SetMeshInputs(inputs);
  mesh_.WireMeshObjects(); // pushes the policy on this thread, before connectivity wires
  EXPECT_EQ(mesh_.Connectivity().HopPolicy()->last_good_relays, std::vector<std::string>{kSeed});
  mesh_.BeginMeshStop();
  mesh_.ClearMeshObjects();
}

TEST_F(ProductMeshTest, AFailedStartIsKeptAsTheLastErrorAndTheNextStartClearsIt) {
  ProductMesh::StartRequest none; // no identity
  EXPECT_FALSE(mesh_.Start(std::move(none)));
  EXPECT_EQ(mesh_.LastError(), "no identity for the mesh") << "for Network settings (the hub forwards it)";
  ASSERT_NE(Start(false), nullptr);
  EXPECT_EQ(mesh_.LastError(), "");
}

// nf / N014, MB005: what the relays admit, from the role and our contacts; the mesh applies the strangers rule against
// its own reachability.
TEST(ProductMeshAdmissionTest, AClientServesItsScopeOnlyAndAPhoneInACallRelaysForItsContactsOnTheLink) {
  const std::unordered_set<std::string> contacts{"QmFriend"};
  const MeshAdmission client = ComputeMeshAdmission(false, true, false, contacts);
  EXPECT_EQ(client.circuit.serve_scope_mask,
            mesh::ProviderServeScopeMask(mesh::MeshReachabilityClass::Reachable, false));
  EXPECT_EQ(client.circuit.strangers, mesh::RelayStrangers::Never) << "a client's relays do not run";
  EXPECT_EQ(client.media_relay.contact_peer_ids, contacts);

  const MeshAdmission phone = ComputeMeshAdmission(false, true, true, contacts);
  EXPECT_EQ(phone.media_relay.strangers, mesh::RelayStrangers::Never) << "a call on a phone: its contacts only";
  EXPECT_EQ(phone.media_relay.serve_scope_mask, mesh::kRelayScopeLinkSiteSocial);
  EXPECT_EQ(phone.circuit.contact_peer_ids, contacts);

  const MeshAdmission lonely_phone = ComputeMeshAdmission(false, true, true, {});
  EXPECT_EQ(lonely_phone.media_relay.strangers, mesh::RelayStrangers::Never)
      << "no contacts is no longer everyone: only the call's joiners (the mesh admits them)";
}

TEST(ProductMeshAdmissionTest, ANodeServesStrangersUnlessUnreachableAndNeverWhenItPrefersItsContacts) {
  const MeshAdmission open = ComputeMeshAdmission(true, true, false, {});
  EXPECT_EQ(open.circuit.strangers, mesh::RelayStrangers::UnlessUnreachable) << "no contacts to prefer";
  EXPECT_EQ(open.media_relay.strangers, mesh::RelayStrangers::UnlessUnreachable);
  EXPECT_EQ(open.circuit.serve_scope_mask, mesh::ProviderServeScopeMask(mesh::MeshReachabilityClass::Reachable, true));

  const MeshAdmission prefers = ComputeMeshAdmission(true, true, false, {"QmFriend"});
  EXPECT_EQ(prefers.circuit.strangers, mesh::RelayStrangers::Never);
  EXPECT_EQ(prefers.media_relay.strangers, mesh::RelayStrangers::Never);

  const MeshAdmission shares = ComputeMeshAdmission(true, false, false, {"QmFriend"});
  EXPECT_EQ(shares.circuit.strangers, mesh::RelayStrangers::UnlessUnreachable) << "contacts, not preferred";

  const auto public_bit = static_cast<mesh::RelayScopeMask>(mesh::RelayScope::Public);
  EXPECT_EQ(open.circuit.serve_scope_mask & public_bit, 0u) << "the rule replaces the Public bit";
}

TEST(ProductMeshAdmissionTest, ANodeIsReachableByEveryoneAndAPhoneNeverIsANode) {
  MeshConfig mesh;
  mesh.node_enabled = true;
  mesh.direct_connections = mesh::DirectAudience::Friendly;
  EXPECT_EQ(EffectiveDirectAudience(mesh, false), mesh::DirectAudience::Everyone) << "P004";
  EXPECT_EQ(EffectiveDirectAudience(mesh, true), mesh::DirectAudience::Friendly) << "N001: a phone is a client";
  mesh.node_enabled = false;
  EXPECT_EQ(EffectiveDirectAudience(mesh, false), mesh::DirectAudience::Friendly);
}

// The relay memory lives in the profile, like the directory nodes: one backend's relays never lead another's park.
TEST(ProductMeshPathTest, LastGoodRelaysFileIsPerProfile) {
  const std::filesystem::path a = MeshLastGoodRelaysPath("data/profiles/prod");
  EXPECT_EQ(a.filename(), "mesh_last_good_relays.json");
  EXPECT_EQ(a.parent_path(), std::filesystem::path("data/profiles/prod"));
}

// The app's reachability callback is set and cleared on UI (the hub's Shutdown clears it) while the coordinator's tick
// may run it (a Node's banner, TickReachabilityUx): a callback cleared never runs after the clear returns.
TEST_F(ProductMeshTest, AReachabilityCallbackClearedNeverRunsAfterTheClearReturns) {
  std::mutex mu;
  std::condition_variable cv;
  bool entered = false;
  bool release = false;
  std::vector<std::string> order; // mu
  std::atomic<int> calls{0};
  mesh_.SetOnReachabilityUpdated([&] {
    ++calls;
    std::unique_lock lock(mu);
    entered = true;
    cv.notify_all();
    cv.wait(lock, [&] { return release; });
    order.push_back("call_ended");
  });
  std::thread tick([&] { mesh_.ReachabilityUpdated(); }); // the coordinator's tick
  {
    std::unique_lock lock(mu);
    cv.wait(lock, [&] { return entered; });
  }
  std::thread ui([&] {
    mesh_.SetOnReachabilityUpdated(nullptr); // the hub's Shutdown
    std::lock_guard lock(mu);
    order.push_back("cleared");
  });
  {
    std::lock_guard lock(mu);
    release = true;
  }
  cv.notify_all();
  tick.join();
  ui.join();
  EXPECT_EQ(order, (std::vector<std::string>{"call_ended", "cleared"})) << "the clear waits for the call it races";
  mesh_.ReachabilityUpdated();
  EXPECT_EQ(calls.load(), 1);
}

// The same from two threads many times over: no torn callback (a data race on it before; a sanitizer build says so).
TEST_F(ProductMeshTest, AReachabilityCallbackSetAndClearedWhileTheTickRunsItIsSafe) {
  std::atomic<int> calls{0};
  std::atomic<bool> done{false};
  std::thread tick([&] {
    while (!done.load()) {
      mesh_.ReachabilityUpdated();
    }
  });
  for (int i = 0; i < 20000; ++i) {
    mesh_.SetOnReachabilityUpdated([&calls, payload = std::make_shared<std::string>(64, 'x')] {
      calls.fetch_add(static_cast<int>(payload->size() / 64));
    });
    mesh_.SetOnReachabilityUpdated(nullptr);
  }
  done = true;
  tick.join();
  const int seen = calls.load();
  mesh_.ReachabilityUpdated();
  EXPECT_EQ(calls.load(), seen) << "cleared: no call after";
}

/** Keeps no card: a device's PeerId comes from the identity alone. */
class NoKeptCards : public core::IAccountCardKeeper {
public:
  Roe<std::optional<core::PeerCardRecord>> Kept(const std::string& /*account_id*/) override {
    return std::optional<core::PeerCardRecord>{};
  }
  int64_t CardFloor(const std::string& /*account_id*/) override { return 0; }
  Roe<core::PeerCardRecord> AddAccountCard(const core::AccountCard& /*card*/, int64_t /*now_ms*/,
                                           const std::string& /*source*/) override {
    return Error("keeps none");
  }
};

// A device has one key: the PeerId its messages name as the sending device (core's OwnCards, from the profile's
// identity) is the one the app's mesh runs under, and stays so when the profile is opened again.
TEST_F(ProductMeshTest, TheDeviceItsMessagesNameIsTheOneItsMeshRunsUnder) {
  for (int open = 0; open < 2; ++open) {
    SCOPED_TRACE("open " + std::to_string(open));
    if (open > 0) { // the profile opened again: its stored identity, not a new one
      identity_ = std::make_unique<IdentityStore>(dir_.string(), "test");
      ASSERT_TRUE(identity_->SetDek(TestDek()));
      ASSERT_TRUE(identity_->LoadOrCreate());
    }
    NoKeptCards cards;
    auto device = core::OwnCards(*identity_, cards).DevicePeerId();
    ASSERT_TRUE(device) << device.error().message;
    ASSERT_FALSE(device->empty());
    mesh::MeshHost* host = Start(false);
    ASSERT_NE(host, nullptr);
    EXPECT_EQ(host->LocalPeerId(), *device);
    mesh_.Stop();
    mesh_.Release();
  }
}

TEST_F(ProductMeshTest, OneMeshAtATimeAndAStopFreesItForTheNext) {
  ASSERT_NE(Start(false), nullptr);
  ProductMesh::StartRequest again;
  again.identity = identity_.get();
  EXPECT_FALSE(mesh_.Start(std::move(again))) << "the running mesh is the hub's until it gives it back";

  mesh_.Stop();
  mesh_.Release();
  EXPECT_NE(Start(false), nullptr);
}

} // namespace
} // namespace pp::dude::product

namespace pp::dude::product {

// The last-good directory nodes of one backend must never seed another's: the file lives in the profile.
TEST(ProductMeshPathTest, DirectoryNodesFileIsPerProfile) {
  const std::filesystem::path a = MeshDirectoryNodesPath("data/profiles/prod");
  const std::filesystem::path b = MeshDirectoryNodesPath("data/profiles/qa");
  EXPECT_EQ(a.filename(), "mesh_directory_nodes.json");
  EXPECT_EQ(a.parent_path(), std::filesystem::path("data/profiles/prod"));
  EXPECT_NE(a, b);
}

} // namespace pp::dude::product
