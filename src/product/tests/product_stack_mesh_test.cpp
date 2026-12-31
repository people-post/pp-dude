#include "product/ProductStack.h"
#include "core/net/AccountKeyResolver.h"
#include "core/crypto/RelayId.h"
#include "core/people/tests/TestAccount.h"

#include "common/Diag.h"
#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "core/base/testing/TeardownLikeTheApp.h"
#include "product/ProductOwners.h"
#include "product/SessionParticipant.h"
#include "core/runtime/AppLifecycle.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/directory/DirectoryWords.h"
#include "platform/PlatformOpenFile.h"
#include "storage/ProfileAccountFiles.h"
#include "delivery/RelayClients.h"
#include "messaging/AttachmentPlatform.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

/** The participants' points, in the order they ran. Locked: the bring-up's points run on a worker. */
struct PointLog {
  std::vector<std::string> Take() {
    std::lock_guard lock(mu);
    return std::exchange(points, {});
  }
  std::mutex mu;
  std::vector<std::string> points;
};

/**
 * A participant registered after calls and broadcast: logs the session's mesh points it is run at, tagged with its
 * name. Network reports (the real OS monitor's too, on its thread) are kept apart.
 */
class MeshRecorder : public SessionParticipant {
public:
  MeshRecorder(std::string name, PointLog& log) : name_(std::move(name)), log_(log) {}

  void OnMeshMediaDetach() override { Note("detach"); }
  void OnMeshServicesStarted() override { Note("services"); }
  void OnMeshMediaRebound() override { Note("rebound"); }
  void OnMeshStopping(const std::function<void()>&) override { Note("mesh_stopping"); }
  void OnMeshStopped() override { Note("mesh_stopped"); }
  void OnShutdownRequested() override { Note("abort"); }
  void OnLocalNetworkChanged(const NetworkChange&, const mesh::LocalNetworkChange* local) override {
    std::lock_guard lock(mu_);
    network_.push_back(local ? (local->attachment_changed ? "moved" : "same") : "baseline");
  }
  bool WantsEphemeralListen() const override { return wants_listen.load(); }

  std::vector<std::string> TakeNetwork() {
    std::lock_guard lock(mu_);
    return std::exchange(network_, {});
  }

  std::atomic<bool> wants_listen{false};

private:
  void Note(const std::string& point) {
    std::lock_guard lock(log_.mu);
    log_.points.push_back(name_ + ":" + point);
  }

  std::string name_;
  PointLog& log_;
  std::mutex mu_;
  std::vector<std::string> network_;
};

/**
 * The points between which the calls' binding to the mesh is open (CallsParticipant: made at messaging built, closed at
 * messaging dropped), beside the mesh's own; and any network report outside them, which that binding would not be told.
 */
class MessagingLifeRecorder : public SessionParticipant {
public:
  explicit MessagingLifeRecorder(PointLog& log) : log_(log) {}

  void OnMessagingBuilt() override {
    built_ = true;
    Note("built");
  }
  void OnMessagingDropped() override {
    built_ = false;
    Note("dropped");
  }
  void OnMeshServicesStarted() override { Note("services"); }
  void OnMeshStopped() override { Note("mesh_stopped"); }
  void OnLocalNetworkChanged(const NetworkChange&, const mesh::LocalNetworkChange*) override {
    if (!built_) {
      Note("network_outside"); // the OS monitor's thread
    }
  }

private:
  void Note(const std::string& point) {
    std::lock_guard lock(log_.mu);
    log_.points.push_back(point);
  }

  PointLog& log_;
  std::atomic<bool> built_{false};
};

/** Diag lines (the mesh's io lane writes them). It stays on the process-wide channel after the test: it only keeps. */
struct DiagLines : logging::Handler {
  void emit(logging::Level, const std::string&, const std::string& message) override {
    std::lock_guard lock(mu);
    lines.push_back(message);
  }
  bool Has(const std::string& text) {
    std::lock_guard lock(mu);
    return std::any_of(lines.begin(), lines.end(),
                       [&](const std::string& line) { return line.find(text) != std::string::npos; });
  }
  std::mutex mu;
  std::vector<std::string> lines;
};

/** A relay that only counts the polls it gets. */
class PollCountingRelay final : public IRelayClient {
public:
  Roe<void> Send(const RelayEnvelope&) override { return {}; }
  Roe<RelayPollResult> PollInbox(const std::string&, const std::string&) override {
    polls_.fetch_add(1);
    return RelayPollResult{};
  }
  Roe<RelayDeleteResult> AckInbox(const std::string&, const std::string&) override { return RelayDeleteResult{}; }
  Roe<RelayDeleteResult> ClearInbox(const std::string&, const std::string&) override { return RelayDeleteResult{}; }
  Roe<ChatHistoryResponse> FetchChatHistory(const ChatHistoryRequest&) override { return Error("unused"); }
  int Polls() const { return polls_.load(); }

private:
  std::atomic<int> polls_{0};
};

Contact ContactWithDevice(const std::string& peer_id) {
  Contact contact;
  contact.local.display_name = "a contact";
  contact.remote.ids = {{core::ContactIdKind::PeerId, peer_id, true}};
  SyncContactMirrors(contact);
  return contact;
}

// The session's mesh part (capability-repos CR018, CR029 move 2a step 2a-4): the session brings the mesh up and down
// at the points messaging reports, and decides on it with the data it holds.
class ProductStackMeshTest : public ::testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize(ProductRuntimeConfig());
    dir_ = std::filesystem::temp_directory_path() / ("pp_browser_product_stack_mesh_" + util::GenerateUuid());
    std::filesystem::create_directories(dir_);
    stack_ = std::make_unique<ProductStack>(ProductStack::LanDiscoveryStart::Closed);
    stack_->Mesh().SetLanDiscoveryAllowed(false); // no multicast in a test: the LAN's start is held
  }
  void TearDown() override {
    // Stop producers, then quiesce before the destructor closes the profile and frees messaging.
    stack_->RequestShutdown();
    test::FreeLikeTheApp(stack_);
    SetAttachmentPlatform({});
    SetPlatformOpenFileSoundHooks({}, {});
    if (secrets_.IsInitialized()) {
      secrets_.Shutdown();
    }
    AppRuntime::Shutdown();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  /**
   * A desktop client on an ephemeral UDP port whose only seed is a dead loopback port: the whole sequence runs and
   * nothing leaves the machine (an empty seed list would take the org's defaults).
   */
  static HubSettings Settings() {
    HubSettings settings;
    settings.mesh.mesh_enabled = true;
    settings.mesh.amp_udp_port = 0;
    settings.mesh.bootstrap_peers = {"/ip4/127.0.0.1/udp/9/adp/2/p2p/12D3KooWNoSeedHere"};
    settings.mesh.node_enabled = false;
    settings.mesh.direct_connections = mesh::DirectAudience::Contacts;
    return settings;
  }

  /** The profile opened and its vault unlocked (a new vault: its key goes to the profile's stores). */
  void OpenUnlocked(const HubSettings& settings = Settings()) {
    if (!secrets_.IsInitialized()) {
      ASSERT_TRUE(secrets_.Initialize(dir_.string()));
      stack_->BindSecrets(secrets_);
    }
    ASSERT_TRUE(stack_->OpenProfile(settings, dir_.string()));
    if (!secrets_.IsUnlocked()) {
      ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
    }
  }

  /** Runs the workers and the UI until `done`, within the budget. */
  static bool RunUntil(const std::function<bool()>& done,
                       const std::chrono::milliseconds budget = std::chrono::milliseconds(10000)) {
    const auto deadline = std::chrono::steady_clock::now() + budget;
    while (true) {
      AppRuntime::DrainWorkersThenUI();
      AppRuntime::RunUITasks();
      if (done()) {
        return true;
      }
      if (std::chrono::steady_clock::now() >= deadline) {
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }

  bool Allows(const std::string& peer_key) { return stack_->Mesh().AddressDisclosure().AllowsDirect(peer_key); }

  std::filesystem::path dir_;
  // What the stack's participants and messaging borrow outlives it (it is freed in TearDown, before these go).
  PointLog log_;
  MeshRecorder first_{"a", log_};
  MeshRecorder second_{"b", log_};
  PointLog life_log_;
  MessagingLifeRecorder life_{life_log_};
  ProfileSecretsEngine secrets_;
  std::unique_ptr<ProductStack> stack_;
};

// Who may learn our address is the session's to decide (the profile's contacts, the role); the mesh publishes it.
TEST_F(ProductStackMeshTest, WhoMayLearnOurAddressFollowsTheContactsAndTheRole) {
  OpenUnlocked();
  EXPECT_FALSE(Allows("QmFriend")) << "no contact yet";
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(ContactWithDevice("QmFriend")));
  ASSERT_TRUE(RunUntil([&] { return Allows("QmFriend"); })) << "a contact added is published again (posted to UI)";
  EXPECT_FALSE(Allows("QmStranger"));

  ConversationsHub::NetworkConfig node;
  node.mesh = Settings().mesh;
  node.node_enabled = true;
  node.direct_connections = mesh::DirectAudience::Contacts;
  stack_->Hub().Apply(node);
  EXPECT_TRUE(Allows("QmStranger")) << "a Node is reachable by role: everyone (P004)";
  EXPECT_TRUE(stack_->Mesh().MeshConfigSnapshot()->node_enabled) << "the slice is published again";

  node.node_enabled = false;
  node.direct_connections = mesh::DirectAudience::Nobody;
  stack_->Hub().Apply(node);
  EXPECT_FALSE(Allows("QmFriend")) << "the setting narrowed it";
}

// A contact's kept account card is its device list for who may learn our address and whom the relays serve as a
// contact: kept, its devices are in; a newer card that drops one takes that one out and leaves the others. A stranger's
// card publishes nothing.
TEST_F(ProductStackMeshTest, AContactsKeptCardDecidesItsDevicesAndAStrangersCardChangesNothing) {
  OpenUnlocked();
  const core::test::TestAccount carol = core::test::TestAccount::Make();
  const core::test::TestDevice laptop = core::test::TestDevice::Make();
  Contact row;
  row.local.display_name = "carol";
  row.remote.ids = {{core::ContactIdKind::Account, carol.account_id, true}};
  SyncContactMirrors(row);
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(row));
  ASSERT_TRUE(RunUntil([&] { return Allows(carol.account_id); }));
  EXPECT_FALSE(Allows(carol.device.peer_id)) << "no card kept, and the row lists no device";

  AccountKeyResolver& keys = *stack_->Runtimes().account_keys;
  const auto card = [&carol](std::vector<core::AccountCardDevice> devices, const int64_t issued_at) {
    core::AccountCard unsigned_card{
        .keys = carol.Card(), .nickname = "carol", .devices = std::move(devices), .issued_at = issued_at};
    return core::SignAccountCard(unsigned_card, [&carol](const ByteVector& bytes) { return carol.Sign(bytes); })
        .value();
  };
  ASSERT_TRUE(keys.AddAccountCard(card({carol.device.Entry(), laptop.Entry()}, 2), util::NowUnixMs(), "envelope"));
  ASSERT_TRUE(RunUntil([&] { return Allows(carol.device.peer_id) && Allows(laptop.peer_id); }))
      << "the kept card's devices";
  EXPECT_EQ(stack_->Mesh().AdmittedContacts(), (std::unordered_set<std::string>{carol.device.peer_id, laptop.peer_id}));

  ASSERT_TRUE(keys.AddAccountCard(card({carol.device.Entry()}, 3), util::NowUnixMs(), "envelope"));
  ASSERT_TRUE(RunUntil([&] { return !Allows(laptop.peer_id); })) << "a device the newest card dropped";
  EXPECT_TRUE(Allows(carol.device.peer_id)) << "its other device still may";
  EXPECT_EQ(stack_->Mesh().AdmittedContacts(), (std::unordered_set<std::string>{carol.device.peer_id}));

  ASSERT_TRUE(AppRuntime::DrainWorkersThenUI());
  AppRuntime::RunUITasks();
  const uint64_t before = stack_->Mesh().AddressDisclosurePublishes();
  const core::test::TestAccount stranger = core::test::TestAccount::Make();
  ASSERT_TRUE(keys.AddAccountCard(stranger.DeviceCard(2), util::NowUnixMs(), "envelope"));
  ASSERT_TRUE(AppRuntime::DrainWorkersThenUI());
  AppRuntime::RunUITasks();
  EXPECT_EQ(stack_->Mesh().AddressDisclosurePublishes(), before) << "a stranger's card publishes nothing";
  EXPECT_FALSE(Allows(stranger.device.peer_id));
}

// The session's own configuration is its word: a seed it is configured with is never blocked by a Blocked contact's
// naming; what only that contact names is.
TEST_F(ProductStackMeshTest, AConfiguredSeedIsNeverBlockedByAContactsNaming) {
  OpenUnlocked();
  Contact blocked = ContactWithDevice("QmBlockedPhone");
  blocked.local.trust = core::TrustLevel::Blocked;
  blocked.remote.endpoints.push_back({.peer_id = "12D3KooWNoSeedHere"});
  SyncContactMirrors(blocked);
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(blocked));
  const mesh::AddressDisclosureGate& gate = stack_->Mesh().AddressDisclosure();
  ASSERT_TRUE(RunUntil([&] { return gate.IsBlocked("QmBlockedPhone"); }));
  EXPECT_FALSE(gate.IsBlocked("12D3KooWNoSeedHere")) << "Settings()'s configured seed";
}

// A node whose certificate names this account, kept before the person was asked whether it is theirs, is not in
// calls' list and is no word of this device's. Once they say so (ConfirmOwner, heard as the app hears the node list
// change), it is theirs, and this device's own word: a Blocked contact's row that names it never blocks it.
TEST_F(ProductStackMeshTest, ANodeThePersonOwnsIsTheirsOnceTheySaySoAndThenNeverBlocked) {
  OpenUnlocked();
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  auto identity = stack_->Profile()->identity->Get();
  ASSERT_TRUE(identity);
  const std::string account = identity->account_id;
  ASSERT_FALSE(account.empty());
  stack_->RequestShutdown();
  ASSERT_TRUE(AppRuntime::QuiesceForTeardown(std::chrono::seconds(10)));
  stack_->CloseProfile();
  AppRuntime::ReopenAfterTeardown();
  secrets_.Lock();

  // The node relays' file as comms writes it (our_node_relays.json): one node whose certificate names this account,
  // without the person's word.
  const std::string node = "12D3KooWOwnHomeNode";
  const std::string relay_id = core::RelayId::FromRaw(std::vector<uint8_t>(core::kRelayIdBytes, 7))->ToString();
  std::ofstream(dir_ / "our_node_relays.json")
      << R"({"schema_version":1,"relays":[{"relay_id":")" << relay_id << R"(","peer_id":")" << node
      << R"(","addrs":["/ip4/127.0.0.1/udp/9/adp/2/p2p/)" << node << R"("],"owner":")" << account
      << R"(","certificate_b64":"","registration":{}}]})";

  ASSERT_TRUE(stack_->OpenProfile(Settings(), dir_.string())); // as the app: opened, then unlocked
  stack_->ApplyAccountNetworkGates(false); // no mesh and no relay polls: nothing here reaches the node
  ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
  // A Blocked row tied to no account blocks the PeerId it is; this one is the node's. The row waited on goes in last.
  Contact node_row = ContactWithDevice(node);
  node_row.id = "c-the-node"; // its own row: rows are kept by id
  node_row.local.trust = core::TrustLevel::Blocked;
  SyncContactMirrors(node_row);
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(node_row));
  Contact blocked = ContactWithDevice("QmBlockedPhone");
  blocked.local.trust = core::TrustLevel::Blocked;
  SyncContactMirrors(blocked);
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(blocked));
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  const mesh::AddressDisclosureGate& gate = stack_->Mesh().AddressDisclosure();
  ASSERT_TRUE(RunUntil([&] { return gate.IsBlocked("QmBlockedPhone"); }));
  EXPECT_TRUE(stack_->MeshPart().PersonNodes().List().empty()) << "not theirs before they say so";
  EXPECT_TRUE(gate.IsBlocked(node)) << "no word of this device's yet: the Blocked row that is its PeerId holds";

  // The app's watch on the node list (Application: WatchRelayChanges "own_nodes").
  delivery::RelayAccess& relays = stack_->Runtimes().relays;
  relays.SetOnOurRelaysChanged([this]() { stack_->MeshPart().OnOurRelaysChanged(); });
  ASSERT_TRUE(relays.NodeRelays().ConfirmOwner(*core::RelayId::Parse(relay_id)));
  ASSERT_TRUE(RunUntil([&] { return stack_->MeshPart().PersonNodes().List().size() == 1u; }))
      << "the yes is heard as a change of the node list";
  ASSERT_TRUE(RunUntil([&] { return !gate.IsBlocked(node); }));

  const std::vector<pp::live::LiveOwnNode> nodes = stack_->MeshPart().PersonNodes().List();
  ASSERT_EQ(nodes.size(), 1u);
  EXPECT_EQ(nodes[0].peer_id, node);
  EXPECT_TRUE(nodes[0].owned) << "its certificate names this account";
  EXPECT_EQ(nodes[0].multiaddrs, std::vector<std::string>{"/ip4/127.0.0.1/udp/9/adp/2/p2p/" + node});
  EXPECT_FALSE(gate.IsBlocked(node)) << "this device's own word";
}

// A node we are registered at stays one of this person's nodes when they block its owner: a block is about the person
// as a contact, the registration is a service the owner gives. A Blocked row that is its PeerId does not block it.
TEST_F(ProductStackMeshTest, ANodeABlockedPersonOwnsStaysOneOfThePersonsNodes) {
  const std::string node = "12D3KooWTheirNode";
  const std::string owner = "account:theNodesOwner";
  const std::string relay_id = core::RelayId::FromRaw(std::vector<uint8_t>(core::kRelayIdBytes, 8))->ToString();
  std::ofstream(dir_ / "our_node_relays.json")
      << R"({"schema_version":1,"relays":[{"relay_id":")" << relay_id << R"(","peer_id":")" << node
      << R"(","addrs":[],"owner":")" << owner << R"(","certificate_b64":"","registration":{"state":"registered"}}]})";
  ASSERT_TRUE(secrets_.Initialize(dir_.string()));
  stack_->BindSecrets(secrets_);
  ASSERT_TRUE(stack_->OpenProfile(Settings(), dir_.string()));
  stack_->ApplyAccountNetworkGates(false); // no mesh and no relay polls: nothing here reaches the node
  ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
  // A Blocked row tied to no account blocks the PeerId it is; this one is the node's. The row waited on goes in last.
  Contact node_row = ContactWithDevice(node);
  node_row.id = "c-the-node"; // its own row: rows are kept by id
  node_row.local.trust = core::TrustLevel::Blocked;
  SyncContactMirrors(node_row);
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(node_row));
  Contact them = ContactWithDevice("QmTheirPhone");
  them.remote.ids.push_back({core::ContactIdKind::Account, owner, true});
  them.local.trust = core::TrustLevel::Blocked;
  SyncContactMirrors(them);
  ASSERT_TRUE(stack_->Profile()->contacts->Upsert(them));
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  const mesh::AddressDisclosureGate& gate = stack_->Mesh().AddressDisclosure();
  ASSERT_TRUE(RunUntil([&] { return gate.IsBlocked(owner); }));

  const std::vector<pp::live::LiveOwnNode> nodes = stack_->MeshPart().PersonNodes().List();
  ASSERT_EQ(nodes.size(), 1u);
  EXPECT_EQ(nodes[0].peer_id, node);
  EXPECT_FALSE(nodes[0].owned);
  EXPECT_FALSE(gate.IsBlocked(node)) << "this device's own word";
}

TEST_F(ProductStackMeshTest, APhoneIsNeverReachableByRole) {
  stack_->Hub().SetHost({.mobile = true, .desktop = false});
  HubSettings settings = Settings();
  settings.mesh.node_enabled = true; // ignored on a phone (N001)
  OpenUnlocked(settings);
  EXPECT_FALSE(Allows("QmStranger"));
  EXPECT_FALSE(stack_->Mesh().MeshConfigSnapshot()->node_enabled) << "published as it applies on the device";
}

// The phone's link-scope listen (and its media relay for contacts) is a participant's want: a call.
TEST_F(ProductStackMeshTest, TheEphemeralListenIsAPhonesWhileAParticipantWantsIt) {
  stack_->AddParticipant(first_);
  stack_->AddParticipant(second_);
  second_.wants_listen = true;
  EXPECT_FALSE(stack_->MeshPart().WantsEphemeralListen()) << "a desktop listens anyway";
  stack_->Hub().SetHost({.mobile = true, .desktop = false});
  EXPECT_TRUE(stack_->MeshPart().WantsEphemeralListen());
  second_.wants_listen = false;
  EXPECT_FALSE(stack_->MeshPart().WantsEphemeralListen()) << "no participant wants it";
}

// k5: a network change reaches the mesh, then the participants with the mesh's view of it, then messaging.
TEST_F(ProductStackMeshTest, ANetworkChangeReachesTheParticipantsWithTheMeshsView) {
  stack_->AddParticipant(first_);
  ASSERT_TRUE(stack_->OpenProfile(Settings(), dir_.string()));
  NetworkChange baseline;
  baseline.current.online = true;
  stack_->Hub().OnLocalNetworkChanged(baseline);
  NetworkChange moved;
  moved.generation = 1;
  moved.previous.online = true;
  moved.previous.fingerprint = "wifi";
  moved.current.online = true;
  moved.current.fingerprint = "cellular";
  stack_->Hub().OnLocalNetworkChanged(moved);
  NetworkChange same = moved;
  same.generation = 2;
  same.previous.fingerprint = "cellular";
  stack_->Hub().OnLocalNetworkChanged(same);
  EXPECT_EQ(first_.TakeNetwork(), (std::vector<std::string>{"baseline", "moved", "same"}));
  EXPECT_EQ(stack_->Hub().NetworkOnline(), 1) << "messaging's part (the status line) follows";
}

// The session brings the mesh up once messaging is ready and stops it where messaging goes, in the order the hub ran
// it; across the app's reset (stop asked, quiesce, close, reopen) the same session does it again on the new profile.
// #416: the app's return to the foreground checks the mesh's UDP socket (iOS may leave it dead across a suspend). The
// session's mesh part does it, where messaging hears the foreground (CR018: the mesh's glue is the mesh owner's).
TEST_F(ProductStackMeshTest, TheReturnToTheForegroundChecksTheMeshsUdpSocket) {
  auto diag = std::make_shared<DiagLines>();
  logging::DiagLog().addHandler(diag);
  OpenUnlocked();
  auto ready = stack_->Hub().EnsureMessagingReady();
  ASSERT_TRUE(ready) << ready.error().message;
  ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); }));
  EXPECT_FALSE(diag->Has("event=mesh.udp_socket reason=foreground"));

  AppLifecycle::OnWillEnterBackground();
  AppLifecycle::OnDidEnterForeground(); // the listeners run on the next UI turn
  EXPECT_TRUE(RunUntil([&] { return diag->Has("event=mesh.udp_socket reason=foreground"); }))
      << "the check is reported from the mesh's io lane";
  EXPECT_TRUE(AppLifecycle::IsForeground());
}

TEST_F(ProductStackMeshTest, TheSessionBringsTheMeshUpAndStopsItInOrderAcrossAReset) {
  stack_->AddParticipant(first_);
  stack_->AddParticipant(second_);
  for (int run = 0; run < 2; ++run) {
    SCOPED_TRACE("run " + std::to_string(run));
    OpenUnlocked();
    EXPECT_EQ(stack_->Mesh().Host(), nullptr) << "no mesh before messaging is ready";
    auto ready = stack_->Hub().EnsureMessagingReady();
    ASSERT_TRUE(ready) << ready.error().message;
    ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); })) << "the bring-up worker, then the attach on UI";
    ASSERT_NE(stack_->Mesh().Host(), nullptr);
    EXPECT_TRUE(stack_->Mesh().Running()) << "messaging attached to the session's mesh owner (IsMeshReady above)";
    // Up: a start first stops what ran (a restart; none here, its points still come), then the media objects' detach
    // in reverse and the services in registration order.
    EXPECT_EQ(log_.Take(),
              (std::vector<std::string>{"b:mesh_stopping", "a:mesh_stopping", "b:mesh_stopped", "a:mesh_stopped",
                                        "b:detach", "a:detach", "a:services", "b:services"}));
    ASSERT_TRUE(stack_->Hub().EnsureMessagingReady()) << "again: nothing more is brought up";
    ASSERT_TRUE(RunUntil([] { return true; }));
    EXPECT_TRUE(log_.Take().empty());

    // The app's reset (THREADING.md § Teardown quiesce): stop asked, the quiesce, then the profile closes.
    stack_->RequestShutdown();
    EXPECT_EQ(log_.Take(), (std::vector<std::string>{"b:abort", "a:abort"}));
    ASSERT_TRUE(AppRuntime::QuiesceForTeardown(std::chrono::seconds(10)));
    stack_->CloseProfile();
    // Down, in reverse at each point: they let go, the host stops, they free what used it.
    EXPECT_EQ(log_.Take(),
              (std::vector<std::string>{"b:mesh_stopping", "a:mesh_stopping", "b:mesh_stopped", "a:mesh_stopped"}));
    EXPECT_EQ(stack_->Mesh().Host(), nullptr) << "the host is freed with the profile's close";
    EXPECT_FALSE(stack_->Hub().IsMeshReady());
    AppRuntime::ReopenAfterTeardown();
  }
}

// calls-through-live C4: the calls' binding to the mesh is open from messaging built to messaging dropped, and a new
// one knows no network state. The session's order tells each binding the network: the watch starts with the mesh
// services, after messaging is built (its first report is the state now), and stops with the mesh, before messaging is
// dropped. The real OS monitor runs here; where it has none, no report comes.
TEST_F(ProductStackMeshTest, TheNetworkWatchRunsOnlyWhileMessagingIsBuilt) {
  stack_->AddParticipant(life_);
  for (int run = 0; run < 2; ++run) {
    SCOPED_TRACE("run " + std::to_string(run));
    OpenUnlocked();
    auto ready = stack_->Hub().EnsureMessagingReady();
    ASSERT_TRUE(ready) << ready.error().message;
    ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); }));
    stack_->RequestShutdown();
    ASSERT_TRUE(AppRuntime::QuiesceForTeardown(std::chrono::seconds(10)));
    stack_->CloseProfile();
    // A start first stops what ran (none here, its point still comes); no network report outside built … dropped.
    EXPECT_EQ(life_log_.Take(),
              (std::vector<std::string>{"built", "mesh_stopped", "services", "mesh_stopped", "dropped"}));
    AppRuntime::ReopenAfterTeardown();
  }
}

// DEV/DESIGN-register-later.md: an identity that is not registered does not join the mesh (no host, no attach) while
// messaging is ready; registering opens the gate and the held bring-up runs once, in the same process.
TEST_F(ProductStackMeshTest, AnUnregisteredIdentityJoinsNoMeshUntilTheGateOpens) {
  stack_->AddParticipant(first_);
  stack_->MeshPart().SetMeshAllowed(false); // as the app sets it before the profile opens
  OpenUnlocked();
  auto ready = stack_->Hub().EnsureMessagingReady();
  ASSERT_TRUE(ready) << ready.error().message;
  // Give a bring-up every chance to run (workers and UI drained for a while): none comes.
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
  ASSERT_TRUE(RunUntil([&] { return std::chrono::steady_clock::now() >= until; }));
  EXPECT_EQ(stack_->Mesh().Host(), nullptr) << "no mesh host while held";
  EXPECT_FALSE(stack_->Hub().IsMeshReady());
  EXPECT_TRUE(log_.Take().empty()) << "no mesh point ran";
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady()) << "asked again: still held";
  ASSERT_TRUE(RunUntil([] { return true; }));
  EXPECT_EQ(stack_->Mesh().Host(), nullptr);

  stack_->MeshPart().SetMeshAllowed(true); // the account registered
  ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); })) << "the held bring-up runs";
  EXPECT_NE(stack_->Mesh().Host(), nullptr);
  const std::vector<std::string> points = log_.Take();
  EXPECT_EQ(std::count(points.begin(), points.end(), "a:services"), 1) << "brought up once";
  stack_->MeshPart().SetMeshAllowed(true); // again: nothing more
  ASSERT_TRUE(RunUntil([] { return true; }));
  EXPECT_TRUE(log_.Take().empty());
}

// Open by default: an account that has one keeps today's bring-up at messaging-ready, gate or no gate.
TEST_F(ProductStackMeshTest, AnOpenGateBringsTheMeshUpAtMessagingReadyAsBefore) {
  stack_->MeshPart().SetMeshAllowed(true);
  OpenUnlocked();
  auto ready = stack_->Hub().EnsureMessagingReady();
  ASSERT_TRUE(ready) << ready.error().message;
  ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); }));
  EXPECT_NE(stack_->Mesh().Host(), nullptr);
}

// A gate closed after messaging went (a reset to a new, unregistered profile) holds the next profile's bring-up; a
// bring-up held for a profile that closed is not run for nothing when the gate opens later.
TEST_F(ProductStackMeshTest, AHeldBringUpIsForgottenWithItsMessaging) {
  stack_->MeshPart().SetMeshAllowed(false);
  OpenUnlocked();
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  ASSERT_TRUE(RunUntil([] { return true; }));
  stack_->RequestShutdown();
  ASSERT_TRUE(AppRuntime::QuiesceForTeardown(std::chrono::seconds(10)));
  stack_->CloseProfile();
  AppRuntime::ReopenAfterTeardown();
  stack_->MeshPart().SetMeshAllowed(true);
  ASSERT_TRUE(RunUntil([] { return true; }));
  EXPECT_EQ(stack_->Mesh().Host(), nullptr) << "no profile open: nothing to bring up";
}

// DEV/DESIGN-register-later.md fact 2, on a real profile: what a fresh profile writes before its vault (the hub and the
// session opened on it, not unlocked) is no account; once a vault is made and messaging ran, it is.
TEST_F(ProductStackMeshTest, AFreshProfileOpenedBeforeItsVaultHoldsNoAccountFiles) {
  stack_->MeshPart().SetMeshAllowed(false);
  ASSERT_TRUE(secrets_.Initialize(dir_.string()));
  stack_->BindSecrets(secrets_);
  ASSERT_TRUE(stack_->OpenProfile(Settings(), dir_.string()));
  ASSERT_TRUE(RunUntil([] { return true; }));
  EXPECT_FALSE(ProfileHasAccountFiles(ListProfileEntries(dir_.string()))) << "a fresh install goes straight in";

  ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  ASSERT_TRUE(RunUntil([] { return true; }));
  EXPECT_TRUE(ProfileHasAccountFiles(ListProfileEntries(dir_.string())));
}

// The app's switch for an account's network (DEV/DESIGN-register-later.md, Kenneth 2026-12-10): an identity that is not
// registered gets no mesh and its inbox polls held; registering (or a restore / link) releases both, the mesh once.
TEST_F(ProductStackMeshTest, TheAccountNetworkGatesHoldTheMeshAndTheInboxUntilRegistered) {
  stack_->AddParticipant(first_);
  // Before the profile opens, as Bootstrap / a reset does: there is no delivery host yet, and none of the later calls
  // says it again — the host built by the open must be put under the hold by the stack itself.
  stack_->ApplyAccountNetworkGates(false);
  OpenUnlocked();
  EXPECT_TRUE(stack_->InboxHeldForAccount());
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
  ASSERT_TRUE(RunUntil([&] { return std::chrono::steady_clock::now() >= until; }));
  EXPECT_EQ(stack_->Mesh().Host(), nullptr);
  EXPECT_FALSE(stack_->Hub().IsMeshReady());

  // The hold is on the delivery host built after the gate was applied: a sync polls no relay.
  MeshDeliveryOrchestrator* messaging = stack_->Hub().MeshMessagingOrNull();
  ASSERT_NE(messaging, nullptr);
  auto relay = std::make_shared<PollCountingRelay>();
  messaging->Delivery().SetRelays(DeliveryHost::Relays{.preferred = relay, .inboxes = {{"test-origin", relay}}});
  messaging->Delivery().SyncInbox(true);
  const auto quiet_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
  ASSERT_TRUE(RunUntil([&] { return std::chrono::steady_clock::now() >= quiet_until; }));
  EXPECT_EQ(relay->Polls(), 0) << "an unregistered identity asks no relay for mail";

  stack_->ApplyAccountNetworkGates(true); // a new account registered
  EXPECT_FALSE(stack_->InboxHeldForAccount());
  messaging->Delivery().SyncInbox(true);
  ASSERT_TRUE(RunUntil([&] { return relay->Polls() >= 1; })) << "the hold is released on the host itself";
  ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); }));
  const std::vector<std::string> points = log_.Take();
  EXPECT_EQ(std::count(points.begin(), points.end(), "a:services"), 1);
}

// A registered account at start-up: the gates open before messaging-ready, the mesh comes up as before.
TEST_F(ProductStackMeshTest, ARegisteredAccountAtStartUpBringsTheMeshUpAsBefore) {
  stack_->ApplyAccountNetworkGates(true);
  OpenUnlocked();
  stack_->ApplyAccountNetworkGates(true);
  EXPECT_FALSE(stack_->InboxHeldForAccount());
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady());
  ASSERT_TRUE(RunUntil([&] { return stack_->Hub().IsMeshReady(); }));
  EXPECT_NE(stack_->Mesh().Host(), nullptr);
}

} // namespace
} // namespace pp::dude::product
