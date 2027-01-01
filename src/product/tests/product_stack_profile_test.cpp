#include "product/ProductStack.h"

#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "core/base/testing/TeardownLikeTheApp.h"
#include "product/ProductOwners.h"
#include "delivery/hub/OwnerKey.h"
#include "product/SessionParticipant.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "live/hub/LiveMeshNetwork.h"
#include "platform/PlatformOpenFile.h"
#include "messaging/AttachmentPlatform.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

/** A participant registered after calls and broadcast: logs the points the session runs it at, tagged with its name. */
class RecordingParticipant : public SessionParticipant {
public:
  RecordingParticipant(std::string name, std::vector<std::string>& log) : name_(std::move(name)), log_(log) {}

  Roe<void> OnStoresOpened(ProfileData& profile) override {
    Note("stores");
    profile_seen = &profile;
    if (refuse) {
      return Error("refused");
    }
    return {};
  }
  std::vector<IDekConsumer*> DekConsumers() override {
    Note("dek");
    return {};
  }
  void OnMessagingBuilt() override { Note("built"); }
  void OnPolicyPrefs(const HubPolicyPrefs&) override { Note("prefs"); }
  void OnTeardownStarting() override { Note("teardown"); }
  void OnMessagingDropped() override { Note("dropped"); }
  void OnShutdown() override { Note("shutdown"); }
  void OnMeshMediaDetach() override { Note("detach"); }
  void OnMeshServicesStarted() override { Note("services"); }
  void OnMeshMediaRebound() override { Note("rebound"); }
  void OnMeshStopping(const std::function<void()>&) override { Note("mesh_stopping"); }
  void OnMeshStopped() override { Note("mesh_stopped"); }
  void OnObservedAddressChanged() override { Note("observed"); }
  void OnGroupRosterChanged(const GroupRosterChange&) override { Note("roster"); }
  void OnLocalNetworkChanged(const NetworkChange&, const mesh::LocalNetworkChange* local) override {
    Note(local ? "network" : "baseline");
  }
  void OnShutdownRequested() override { Note("abort"); }
  bool WantsEphemeralListen() const override { return false; }

  bool refuse = false;
  ProfileData* profile_seen = nullptr;

private:
  void Note(const std::string& point) { log_.push_back(name_ + ":" + point); }

  std::string name_;
  std::vector<std::string>& log_;
};

bool HasFamily(SystemControlRegistry& registry, const std::string& name) {
  for (const SystemControlFamily& family : *registry.Snapshot()) {
    if (family.name == name) {
      return true;
    }
  }
  return false;
}

// The profile session (capability-repos CR029 move 2a): ProductStack opens the profile's stores before the hub
// initializes on them and closes them after the hub's Shutdown; a reset closes and opens again on the same stack.
class ProductStackProfileTest : public ::testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize(ProductRuntimeConfig());
    dir_ = std::filesystem::temp_directory_path() / ("pp_browser_product_stack_" + util::GenerateUuid());
    stack_ = std::make_unique<ProductStack>(ProductStack::LanDiscoveryStart::Closed);
  }
  void TearDown() override {
    test::FreeLikeTheApp(stack_);
    // What the stack set for the whole process (the attachment cache's OS hooks, the open-file sound hooks).
    SetAttachmentPlatform({});
    SetPlatformOpenFileSoundHooks({}, {});
    AppRuntime::Shutdown();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  Roe<void> Open(const std::filesystem::path& dir) { return stack_->OpenProfile(HubSettings{}, dir.string()); }

  std::filesystem::path dir_;
  // What the stack's participants and messaging borrow outlives it (it is freed in TearDown, before these go).
  std::vector<std::string> log_;
  RecordingParticipant first_{"a", log_};
  RecordingParticipant second_{"b", log_};
  ProfileSecretsEngine secrets_;
  std::unique_ptr<ProductStack> stack_;
};

// 2a-3: the session runs the lifecycle. Messaging reports its points to the session (its one listener); the session
// runs its participants at each, in registration order (calls, broadcast, then these two), in reverse on the way down.
TEST_F(ProductStackProfileTest, TheSessionRunsItsParticipantsInOrderUpAndInReverseDown) {
  std::filesystem::create_directories(dir_);
  ASSERT_TRUE(secrets_.Initialize(dir_.string()));
  stack_->BindSecrets(secrets_); // the DEK consumers are registered at the hub's point (none without secrets)
  stack_->AddParticipant(first_);
  stack_->AddParticipant(second_);
  ASSERT_TRUE(Open(dir_));
  EXPECT_EQ(log_, (std::vector<std::string>{"a:stores", "b:stores", "a:dek", "b:dek", "a:built", "b:built", "a:prefs",
                                            "b:prefs"}));
  EXPECT_EQ(first_.profile_seen, stack_->Profile()) << "the session hands its own profile";
  EXPECT_TRUE(HasFamily(stack_->Runtimes().system_controls, "call")) << "calls ran before them, as registered";

  log_.clear();
  stack_->Hub().Apply(HubPolicyPrefs{});
  EXPECT_EQ(log_, (std::vector<std::string>{"a:prefs", "b:prefs"}));

  log_.clear();
  stack_->CloseProfile();
  // The hub's Shutdown, its points as they always were (no mesh ran: its stop points still come), each in reverse.
  EXPECT_EQ(log_, (std::vector<std::string>{"b:teardown", "a:teardown", "b:dek", "a:dek", "b:mesh_stopping",
                                            "a:mesh_stopping", "b:mesh_stopped", "a:mesh_stopped", "b:dropped",
                                            "a:dropped", "b:shutdown", "a:shutdown"}));
  secrets_.Shutdown();
}

TEST_F(ProductStackProfileTest, AParticipantRegisteredLaterRunsFromTheNextPointOn) {
  stack_->AddParticipant(first_);
  ASSERT_TRUE(Open(dir_));
  log_.clear();
  stack_->AddParticipant(second_); // after the profile opened: last up, first down
  NetworkChange baseline;
  baseline.current.online = true;
  stack_->Hub().OnLocalNetworkChanged(baseline); // any thread: the OS monitor's
  stack_->Hub().Apply(HubPolicyPrefs{});
  EXPECT_EQ(log_, (std::vector<std::string>{"a:baseline", "b:baseline", "a:prefs", "b:prefs"}));
  EXPECT_EQ(second_.profile_seen, nullptr) << "it never saw the stores open";

  log_.clear();
  stack_->CloseProfile();
  EXPECT_EQ(log_.front(), "b:teardown");
  EXPECT_EQ(log_.back(), "a:shutdown");
}

TEST_F(ProductStackProfileTest, AParticipantThatRefusesFailsTheOpeningAndTheNextOpeningRunsItAgain) {
  stack_->AddParticipant(first_);
  stack_->AddParticipant(second_);
  first_.refuse = true;
  auto opened = Open(dir_);
  ASSERT_FALSE(opened);
  EXPECT_EQ(opened.error().message, "refused");
  EXPECT_EQ(log_, (std::vector<std::string>{"a:stores"})) << "the first refusal stops the opening";
  EXPECT_FALSE(stack_->Hub().IsInitialized());
  EXPECT_NE(stack_->Profile(), nullptr) << "the profile stays open, as the hub kept it";

  log_.clear();
  first_.refuse = false;
  ASSERT_TRUE(Open(dir_));
  EXPECT_EQ(log_.front(), "a:stores");
  EXPECT_EQ(first_.profile_seen, stack_->Profile());
  stack_->CloseProfile();
}

// The app's quit and reset go through the session (THREADING.md § Shutdown order, § Teardown quiesce).
TEST_F(ProductStackProfileTest, AQuitAsksTheSessionToStopAndItsParticipantsUnblockInReverse) {
  stack_->AddParticipant(first_);
  stack_->AddParticipant(second_);
  ASSERT_TRUE(Open(dir_));
  log_.clear();
  stack_->RequestShutdown();
  EXPECT_EQ(log_, (std::vector<std::string>{"b:abort", "a:abort"}));
  auto refused = stack_->Hub().EnsureMessagingReady();
  ASSERT_FALSE(refused);
  EXPECT_EQ(refused.error().message, "shutdown in progress") << "messaging finishes no bring-up now";

  // The quiesce drained (2 s at quit): the session closes the profile.
  ASSERT_TRUE(AppRuntime::QuiesceForTeardown(std::chrono::seconds(2)));
  log_.clear();
  stack_->CloseProfile();
  EXPECT_EQ(log_.front(), "b:teardown");
  EXPECT_EQ(log_.back(), "a:shutdown");
  EXPECT_EQ(stack_->Profile(), nullptr);
  AppRuntime::ReopenAfterTeardown();
}

TEST_F(ProductStackProfileTest, AQuitWhoseQuiesceTimedOutFlushesThroughTheSessionAndFreesNothing) {
  stack_->AddParticipant(first_);
  ASSERT_TRUE(Open(dir_));
  ProfileData* profile = stack_->Profile();
  stack_->RequestShutdown();
  log_.clear();
  stack_->FlushForExit(); // the app then leaks the whole stack
  EXPECT_TRUE(log_.empty()) << "no participant is torn down";
  EXPECT_TRUE(stack_->Hub().IsInitialized());
  EXPECT_EQ(stack_->Profile(), profile);
  EXPECT_EQ(&stack_->Hub().Store(), profile->threads.get());
  stack_->CloseProfile(); // the test's own cleanup (the app would leak it)
}

TEST_F(ProductStackProfileTest, AQuitBeforeTheAppInitializedUnblocksTheParticipantsThroughTheSession) {
  stack_->AddParticipant(first_);
  stack_->AddParticipant(second_);
  stack_->RequestShutdown();
  stack_->AbortParticipantsForShutdown();
  EXPECT_EQ(log_, (std::vector<std::string>{"b:abort", "a:abort", "b:abort", "a:abort"}));
}

TEST_F(ProductStackProfileTest, AResetStopsClosesAndOpensTheSameSessionAndItsParticipantsOnTheNewProfile) {
  stack_->AddParticipant(first_);
  ASSERT_TRUE(Open(dir_));
  stack_->RequestShutdown();
  ASSERT_TRUE(AppRuntime::QuiesceForTeardown(std::chrono::seconds(10)));
  stack_->CloseProfile(); // before the files are wiped
  AppRuntime::ReopenAfterTeardown();
  std::error_code ec;
  std::filesystem::remove_all(dir_, ec);
  const std::filesystem::path new_dir = dir_.string() + "-new";
  log_.clear();
  ASSERT_TRUE(Open(new_dir));
  EXPECT_EQ(log_.front(), "a:stores");
  ASSERT_NE(stack_->Profile(), nullptr);
  EXPECT_EQ(first_.profile_seen, stack_->Profile());
  EXPECT_EQ(stack_->Profile()->data_dir, new_dir.string());
  auto ensured = stack_->Hub().EnsureMessagingReady();
  ASSERT_FALSE(ensured); // no vault in this test
  EXPECT_NE(ensured.error().message, "shutdown in progress") << "the new profile's messaging may come up";
  stack_->CloseProfile();
  std::filesystem::remove_all(new_dir, ec);
}

TEST_F(ProductStackProfileTest, AResetWhoseQuiesceTimedOutCancelsThroughTheSessionAndFreesNothing) {
  stack_->AddParticipant(first_);
  ASSERT_TRUE(Open(dir_));
  ProfileData* profile = stack_->Profile();
  stack_->RequestShutdown();
  log_.clear();
  stack_->CancelShutdownRequest(); // "try again": the same objects, all still open
  EXPECT_TRUE(log_.empty());
  EXPECT_TRUE(stack_->Hub().IsInitialized());
  EXPECT_EQ(stack_->Profile(), profile);
  auto ensured = stack_->Hub().EnsureMessagingReady();
  ASSERT_FALSE(ensured);
  EXPECT_NE(ensured.error().message, "shutdown in progress");
  stack_->CloseProfile();
}

// The session binds the profile's secrets engine (the app's) for every profile it opens; messaging registers with it.
TEST_F(ProductStackProfileTest, TheSessionBindsTheProfilesSecretsForItsMessaging) {
  EXPECT_EQ(stack_->Hub().Secrets(), nullptr);
  stack_->BindSecrets(secrets_);
  EXPECT_EQ(stack_->Hub().Secrets(), &secrets_);
}

TEST_F(ProductStackProfileTest, TheSessionOpensTheProfileAndTheHubBorrowsIt) {
  EXPECT_EQ(stack_->Profile(), nullptr);
  ASSERT_TRUE(Open(dir_));
  ProfileData* profile = stack_->Profile();
  ASSERT_NE(profile, nullptr);
  ConversationsHub& hub = stack_->Hub();
  EXPECT_TRUE(hub.IsInitialized());
  EXPECT_EQ(&hub.Store(), profile->threads.get());
  EXPECT_EQ(&hub.Contacts(), profile->contacts.get());
  EXPECT_EQ(&hub.Identity(), profile->identity.get());
  EXPECT_EQ(hub.GroupRosterOrNull(), profile->rosters.get());
  EXPECT_EQ(hub.Content(), profile->content);
  EXPECT_EQ(hub.ProfileId(), dir_.filename().string());

  // Open again while the hub is up: nothing changes.
  ASSERT_TRUE(Open(dir_));
  EXPECT_EQ(stack_->Profile(), profile);
}

TEST_F(ProductStackProfileTest, CloseShutsTheHubDownThenClosesTheProfile) {
  ASSERT_TRUE(Open(dir_));
  stack_->CloseProfile();
  EXPECT_FALSE(stack_->Hub().IsInitialized());
  EXPECT_EQ(stack_->Profile(), nullptr);
  EXPECT_EQ(stack_->Hub().GroupRosterOrNull(), nullptr);
  EXPECT_EQ(stack_->Hub().PeerSessions(), nullptr);
  EXPECT_EQ(stack_->Hub().InitiationBilling(), nullptr);
  stack_->CloseProfile(); // no hub up: nothing to close
  EXPECT_EQ(stack_->Profile(), nullptr);
}

TEST_F(ProductStackProfileTest, AResetClosesTheProfileAndOpensANewOneOnTheSameStack) {
  ASSERT_TRUE(Open(dir_));
  stack_->CloseProfile();
  // The reset wipes the closed profile's folder (its stores are closed) and opens the new profile.
  std::error_code ec;
  std::filesystem::remove_all(dir_, ec);
  EXPECT_FALSE(ec) << ec.message();
  const std::filesystem::path new_dir = dir_.string() + "-new";
  ASSERT_TRUE(Open(new_dir));
  ASSERT_NE(stack_->Profile(), nullptr);
  EXPECT_EQ(stack_->Profile()->data_dir, new_dir.string());
  EXPECT_EQ(&stack_->Hub().Store(), stack_->Profile()->threads.get());
  EXPECT_EQ(stack_->Hub().ProfileId(), new_dir.filename().string());
  stack_->CloseProfile();
  std::filesystem::remove_all(new_dir, ec);
}

// After an in-app reset the AI home must still reach the agent: the hub drops its agent ports at every Shutdown, and the
// stack binds the app's again at each OpenProfile (the phone showed "Something went wrong" until a relaunch).
// Disabled 2026-12-10: one segfault in ~2,000 rounds, seen only while a full ctest ran alongside (no trace, not
// reproduced in 1,500 further rounds, also under lldb). Until the cause is known it must not be able to turn other
// PRs red. The behaviour it covers was checked on a phone (a send after an in-app reset reaches the agent).
TEST_F(ProductStackProfileTest, DISABLED_AResetKeepsTheAgentPortsSoASendIntoTheAiThreadStillReachesTheAgent) {
  int submitted = 0;
  AgentInboundPorts ports;
  ports.submit_scoped_assist = [](const std::string&, const std::string&, std::optional<std::string>, AtAiMode) {};
  ports.submit_to_thread = [&submitted](const std::string&, const std::string&, std::optional<std::string>) {
    ++submitted;
  };
  stack_->BindAgentInbound(ports);
  std::filesystem::create_directories(dir_);
  ASSERT_TRUE(secrets_.Initialize(dir_.string()));
  stack_->BindSecrets(secrets_);
  ASSERT_TRUE(Open(dir_));
  ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
  stack_->CloseProfile(); // the reset, as the app does it: close, wipe, a new profile on the same stack
  secrets_.Shutdown();
  std::error_code ec;
  std::filesystem::remove_all(dir_, ec);
  const std::filesystem::path new_dir = dir_.string() + "-new";
  std::filesystem::create_directories(new_dir);
  ASSERT_TRUE(secrets_.Initialize(new_dir.string()));
  ASSERT_TRUE(Open(new_dir));
  ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
  stack_->MeshPart().SetMeshAllowed(false); // a new profile is unregistered: no mesh (the app's reset says so too)
  ASSERT_TRUE(stack_->Hub().EnsureMessagingReady()); // the unlock's bring-up: the router is built here
  auto thread = stack_->Hub().Inbox().CreateAiThread();
  ASSERT_TRUE(thread) << thread.error().message;
  ASSERT_TRUE(stack_->Hub().HasRouter());
  auto routed = stack_->Hub().Router().Route(thread->id, "hello");
  EXPECT_TRUE(routed) << (routed ? "" : routed.error().message);
  EXPECT_EQ(submitted, 1);
  stack_->CloseProfile();
  std::filesystem::remove_all(new_dir, ec);
}

// LAN (mDNS) discovery raises the OS local-network prompt on its first multicast use: it never starts on its own. The
// gate is open only for a registered account whose user turned "connect directly on the same Wi-Fi" on.
TEST_F(ProductStackProfileTest, LanDiscoveryIsClosedByDefaultAfterRegistration) {
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed()) << "closed from the start";
  stack_->ApplyAccountNetworkGates(/*registered=*/true);
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed()) << "registering does not start it";
}

// What the unlock paths do (Application::ApplyAccountNetworkGates): the stored switch first, then the account. Any
// startup unlock (--pin, PP_PIN, the UI demo) ends there, so a stored "on" of a registered account opens it.
TEST_F(ProductStackProfileTest, AStoredOnOpensLanDiscoveryOnceTheUnlockAppliesTheGates) {
  stack_->SetLanDiscoveryEnabled(true);
  stack_->ApplyAccountNetworkGates(true);
  EXPECT_TRUE(stack_->Mesh().LanDiscoveryAllowed());
  stack_->SetLanDiscoveryEnabled(true); // applied again by the next refresh: idempotent
  stack_->ApplyAccountNetworkGates(true);
  EXPECT_TRUE(stack_->Mesh().LanDiscoveryAllowed());
}

// The app's stack starts closed; a tool that does not run the app's account flow (the transport lab's probe) keeps
// the gate open, as discovery behaved before the gate existed.
TEST_F(ProductStackProfileTest, TheStartStateOfTheLanGateIsTheCallersChoice) {
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed()) << "the app's start";
  auto probe = std::make_unique<ProductStack>(ProductStack::LanDiscoveryStart::Open);
  EXPECT_TRUE(probe->Mesh().LanDiscoveryAllowed()) << "the probe's start";
  test::FreeLikeTheApp(probe);
}

TEST_F(ProductStackProfileTest, TheSwitchOpensAndClosesLanDiscoveryForARegisteredAccount) {
  stack_->ApplyAccountNetworkGates(true);
  stack_->SetLanDiscoveryEnabled(true);
  EXPECT_TRUE(stack_->Mesh().LanDiscoveryAllowed());
  stack_->SetLanDiscoveryEnabled(false);
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed());
}

TEST_F(ProductStackProfileTest, AnUnregisteredAccountNeverStartsLanDiscoveryWhateverTheSwitchSays) {
  stack_->SetLanDiscoveryEnabled(true);
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed());
  stack_->ApplyAccountNetworkGates(false);
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed());
  stack_->ApplyAccountNetworkGates(true); // registering with the switch already on (a stored "on") opens it
  EXPECT_TRUE(stack_->Mesh().LanDiscoveryAllowed());
  stack_->ApplyAccountNetworkGates(false); // and a reset to an unregistered identity closes it again
  EXPECT_FALSE(stack_->Mesh().LanDiscoveryAllowed());
}

// 2a-2: the runtimes that run on each profile are the session's; the hub and calls borrow them.
TEST_F(ProductStackProfileTest, TheSessionOwnsTheRuntimesTheHubAndTheCallsBorrowThem) {
  SessionRuntimes& runtimes = stack_->Runtimes();
  ConversationsHub& hub = stack_->Hub();
  EXPECT_EQ(&hub.SystemControls(), &runtimes.system_controls);
  EXPECT_EQ(&stack_->SystemControls(), &runtimes.system_controls);
  EXPECT_EQ(&hub.SigningKeys(), &runtimes.signing_keys);
  EXPECT_EQ(runtimes.account_keys, nullptr);

  ASSERT_TRUE(Open(dir_));
  ASSERT_NE(runtimes.account_keys, nullptr);
  ASSERT_NE(runtimes.directory_shadows, nullptr);
  EXPECT_EQ(&hub.DirectoryShadows(), runtimes.directory_shadows.get());
  // The call stack, built with the messaging objects, binds its family in the session's registry.
  EXPECT_TRUE(HasFamily(runtimes.system_controls, "call"));
  EXPECT_NE(runtimes.own_account.Locker(pp::delivery::kOwner), nullptr);

  stack_->CloseProfile();
  // Closed in order: the hub (its families, the calls' too, unbound), then the runtimes' profile part, then the
  // profile; the runtimes themselves stay for the next profile.
  EXPECT_TRUE(runtimes.system_controls.Snapshot()->empty());
  EXPECT_EQ(runtimes.account_keys, nullptr);
  EXPECT_EQ(runtimes.directory_shadows, nullptr);
  EXPECT_EQ(stack_->Profile(), nullptr);
  EXPECT_EQ(runtimes.own_account.Locker(pp::delivery::kOwner), nullptr);
}

// The readable files of the last session go when a profile opens, the pictures sent to the AI assistant's thumbnails
// with them (their pseudo chat "ai-images", the app's kAiImageViewThread): the app does not remove them again.
TEST_F(ProductStackProfileTest, OpeningAProfileRemovesTheLastSessionsReadableViews) {
  const std::filesystem::path ai_view = dir_ / "threads" / "ai-images" / "blobs_view" / "thumb.jpg";
  const std::filesystem::path chat_view = dir_ / "threads" / "some-chat" / "blobs_view" / "picture.jpg";
  for (const std::filesystem::path& file : {ai_view, chat_view}) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << "x";
  }
  ASSERT_TRUE(Open(dir_));
  EXPECT_FALSE(std::filesystem::exists(ai_view));
  EXPECT_FALSE(std::filesystem::exists(chat_view));
}

TEST_F(ProductStackProfileTest, AResetOpensTheSameRuntimesOnTheNewProfile) {
  SessionRuntimes& runtimes = stack_->Runtimes();
  ASSERT_TRUE(Open(dir_));
  runtimes.signing_keys.PutUncheckedForTest("account", "account:peer",
                                            {.signing_public_key_b64 = "key", .source = "test"});
  stack_->CloseProfile();
  EXPECT_FALSE(runtimes.signing_keys.Get("account", "account:peer")) << "the closed profile's keys are forgotten";
  std::error_code ec;
  std::filesystem::remove_all(dir_, ec);
  const std::filesystem::path new_dir = dir_.string() + "-new";
  ASSERT_TRUE(Open(new_dir));
  ASSERT_NE(runtimes.directory_shadows, nullptr);
  EXPECT_EQ(&stack_->Hub().DirectoryShadows(), runtimes.directory_shadows.get());
  EXPECT_TRUE(HasFamily(runtimes.system_controls, "call"));
  stack_->CloseProfile();
  std::filesystem::remove_all(new_dir, ec);
}

// calls-through-live C4: each profile lends the calls one binding of live to the app's mesh, made when the calls are
// built and closed when the profile closes. The connectivity takes one binding at a time, so another is refused while
// a profile is open, and the next profile makes its own.
TEST_F(ProductStackProfileTest, EachProfileBindsTheCallsToTheMeshAndClosesTheBindingWithIt) {
  const auto another = [this]() {
    LiveMeshNetwork::Deps deps;
    deps.connectivity = &stack_->Mesh().Connectivity();
    deps.set_on_relay_chosen = [](LiveMeshNetwork::RelayChosenFn) {}; // the app's mesh keeps its slot
    return LiveMeshNetwork::Make(std::move(deps));
  };
  ASSERT_TRUE(Open(dir_));
  EXPECT_FALSE(another()) << "the calls hold the connectivity while the profile is open";
  stack_->CloseProfile();
  {
    auto free = another();
    ASSERT_TRUE(free) << "closing the profile closed the calls' binding";
    (*free)->Close();
  }
  std::error_code ec;
  std::filesystem::remove_all(dir_, ec);
  const std::filesystem::path new_dir = dir_.string() + "-new";
  ASSERT_TRUE(Open(new_dir));
  EXPECT_FALSE(another()) << "the next profile's calls made their own";
  stack_->CloseProfile();
  std::filesystem::remove_all(new_dir, ec);
}

// MC002 3: a group's roster change (written on any thread, maybe under the roster lock) reaches the call screen's hook
// on UI, once per group however many rows a catch-up wrote.
TEST_F(ProductStackProfileTest, ARosterChangeReachesTheCallScreenOnUiOncePerGroup) {
  AppRuntime::InitializeUI();
  std::vector<std::string> told;
  stack_->Calls().SetOnGroupRosterChanged([&told](const std::string& group_id) { told.push_back(group_id); });
  SessionParticipant& calls = stack_->Calls();
  calls.OnGroupRosterChanged({.group_id = "group:a"});
  calls.OnGroupRosterChanged({.group_id = "group:b"});
  calls.OnGroupRosterChanged({.group_id = "group:a"});
  EXPECT_TRUE(told.empty()) << "only on UI";
  AppRuntime::RunUITasks();
  EXPECT_EQ(told, (std::vector<std::string>{"group:a", "group:b"}));

  calls.OnGroupRosterChanged({.group_id = "group:a"});
  AppRuntime::RunUITasks();
  EXPECT_EQ(told, (std::vector<std::string>{"group:a", "group:b", "group:a"})) << "a later change is told again";
  AppRuntime::ShutdownUI();
}

} // namespace
} // namespace pp::dude::product
