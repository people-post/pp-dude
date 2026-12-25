// live-sessions S5c's screen pin: what the call screen shows of each person (`CallScreen::Member`), on the real call
// stack over fixed rows — a 1:1 call, a group's call, a guest in it, and someone quiet. The rows come in as the wire
// brings them (an invite, then the inviter's `call_roster` with each person's sender state, V060); the quiet list is
// played into the snapshot as the group path would report it (V067). S5c's steps move where the screen reads people
// from (the session's participants, LS007); every expectation here stays as it is.
//
// Media runs with its devices skipped (SetSkipDeviceOpenForTest): no microphone or camera is opened.
#include "present/CallPresenter.h"

#include "calls/testing/call_stack_compose_support.h"
#include "calls/hub/CallUiBackend.h"
#include "calls/CallControlCodec.h"
#include "calls/CallTypes.h"
#include "calls/testing/InMemoryCallStores.h"
#include "conversation/testing/FakeLiveSessionConversation.h"
#include "conversation/testing/InMemoryConversationStore.h"
#include "core/people/ContactsStore.h"
#include "core/people/IdentityStore.h"
#include "core/crypto/CryptoConstants.h"
#include "core/crypto/CryptoUtil.h"
#include "core/product/MeshConfig.h"
#include "live/types/MediaRelayStream.h"
#include "live/types/MediaSessionsOwner.h"
#include "common/runtime/AppRuntime.h"
#include "conversation/types/ThreadRecordTypes.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

ByteVector TestMediaKey() {
  ByteVector key(32);
  for (size_t i = 0; i < key.size(); ++i) {
    key[i] = static_cast<uint8_t>(0x30 + i);
  }
  return key;
}

/** One person as the screen shows them: every field of `CallScreen::Member`, compared whole. */
struct Shown {
  std::string identity;
  bool is_local = false;
  bool audio_muted = false;
  bool video_enabled = false;
  bool on_hold = false;
  bool video_paused = false;
  bool reconnecting = false;
  LiveHearing hearing = LiveHearing::Heard;
  CallMembership membership = CallMembership::Member;
  std::string brought_by;
  bool can_remove = false;
  bool can_add_to_group = false;

  bool operator==(const Shown&) const = default;
};

void PrintTo(const Shown& s, std::ostream* os) {
  *os << "{" << s.identity << (s.is_local ? " local" : "") << (s.audio_muted ? " muted" : "")
      << (s.video_enabled ? " camera" : "") << (s.on_hold ? " hold" : "") << (s.video_paused ? " paused" : "")
      << (s.reconnecting ? " reconnecting" : "")
      << (s.hearing != LiveHearing::Heard ? std::string(" ") + LiveHearingName(s.hearing) : "")
      << (s.membership == CallMembership::Guest ? " guest of " + s.brought_by : "")
      << (s.membership == CallMembership::Unverified ? " unverified" : "") << (s.can_remove ? " can-remove" : "")
      << (s.can_add_to_group ? " can-add" : "") << "}";
}

/** By identity: the screen lists people in the rows' order (by identity), and this device's account is drawn anew. */
std::vector<Shown> ByIdentity(std::vector<Shown> people) {
  std::sort(people.begin(), people.end(), [](const Shown& a, const Shown& b) { return a.identity < b.identity; });
  return people;
}

std::vector<Shown> ShownOf(const CallScreen& screen) {
  std::vector<Shown> out;
  for (const CallScreen::Member& m : screen.members) {
    // The stream each person's tile shows: the one the screen always hashed from the identity (since S5c the call's
    // live session's, never hashed by the screen).
    EXPECT_EQ(m.stream_id, PublisherStreamIdForIdentity(m.identity)) << m.identity;
    out.push_back({m.identity, m.is_local, m.audio_muted, m.video_enabled, m.on_hold, m.video_paused, m.reconnecting,
                   m.hearing, m.membership, m.brought_by, m.can_remove, m.can_add_to_group});
  }
  EXPECT_EQ(out, ByIdentity(out)) << "the rows' order";
  return out;
}

class CallScreenMembersTest : public ::testing::Test {
protected:
  static constexpr char kGroup[] = "group:g";

  void SetUp() override {
    EnsureSodiumInit();
    AppRuntime::Initialize(MediaSessionsManualRuntimeConfig());
    AppRuntime::InitializeUI();

    // One side of calls' compose kit, its media path faked (the peer connected, connecting at once); the group's
    // thread, and its roster as this device holds it (V062: who may bring, remove and add).
    test::StackSideOptions options;
    mesh::AddressDisclosurePolicy everyone;
    everyone.audience = mesh::DirectAudience::Everyone;
    options.disclosure = everyone;
    ASSERT_NO_FATAL_FAILURE(test::BuildStackSide(side_, "call-members-test", 0xd0, options));
    ASSERT_NE(side_.stack->Engine(), nullptr) << "never a real microphone or camera: the kit skips the devices";
    stack_ = side_.stack.get();
    ui_ = side_.ui.get();
    local_identity_ = side_.local_identity;
    side_.conversation->group_thread = [](const std::string& group_id) -> std::optional<std::string> {
      return "thread:" + group_id;
    };
    side_.conversation->standing = [this](const std::string&,
                                          const std::string& account) -> std::optional<SessionGroupStanding> {
      ++standing_reads_;
      auto it = standings_.find(account);
      return it == standings_.end() ? SessionGroupStanding{} : it->second;
    };
    side_.dial->connected["account:peer"] = true;
    side_.dial->endpoints["account:peer"] = "/ip4/127.0.0.1/udp/47100/adp/2/p2p/12D3KooWPeer";

    presenter_ = std::make_unique<CallPresenter>();
    CallFunctionalPorts ports;
    ports.initialized = []() { return true; };
    ports.backend = [this]() { return ui_; };
    ports.local_account_identity = [this]() { return std::optional<std::string>(local_identity_); };
    presenter_->BindPorts(std::move(ports));
  }

  void TearDown() override {
    (void)AppRuntime::DrainWorkersThenUI(std::chrono::milliseconds(2000));
    stack_ = nullptr;
    ui_ = nullptr;
    test::SoftStopStackSide(side_);
    AppRuntime::ShutdownUI();
    AppRuntime::Shutdown();
    presenter_.reset();
    test::DestroyStackSide(side_);
  }

  void DrainUntil(const std::function<bool()>& done, int max_ms = 4000) {
    for (int i = 0; i < std::max(1, max_ms / 10); ++i) {
      AppRuntime::RunUIAndOwnerTasks();
      if (done()) {
        return;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    AppRuntime::RunUIAndOwnerTasks();
  }

  Roe<void> Ingest(const CallControlType type, const std::string& detail, const std::string& sender) {
    auto msg = CallControlCodec::BuildSystemMessage("thread:inbox", type, "call control", detail, sender);
    if (!msg) {
      return msg.error();
    }
    const auto family = side_.controls.Find(*msg);
    if (!family || !family->apply) {
      return Error("inbound not bound");
    }
    auto applied = family->apply(*msg, SystemControlContext{sender, std::nullopt, std::nullopt});
    AppRuntime::RunUIAndOwnerTasks();
    return applied;
  }

  /** account:peer rings this device (from the group `group_id`: a group's call), and the screen answers. */
  void InCall(const std::string& call_id, const std::optional<std::string>& group_id = std::nullopt) {
    CallInviteDetail invite;
    invite.call_id = call_id;
    invite.origin_group_id = group_id;
    invite.inviter_identity = "account:peer";
    invite.invitee_identity = local_identity_;
    invite.media_mode = CallMediaMode::Voice;
    invite.media_epoch = 1;
    invite.media_key_id = "mk:1";
    invite.expires_at = util::NowUnixMs() + kDefaultCallInviteTtlMs;
    auto detail = CallControlCodec::EncodeInvite(invite);
    ASSERT_TRUE(detail);
    ASSERT_TRUE(stack_->MediaKeys()->PutEpochKey(call_id, 1, TestMediaKey()));
    ASSERT_TRUE(Ingest(CallControlType::CallInvite, *detail, "account:peer"));
    presenter_->Refresh();
    DrainUntil([&]() { return presenter_->Screen().kind == CallScreen::Kind::Ringing; });
    ASSERT_EQ(presenter_->Screen().kind, CallScreen::Kind::Ringing);
    ASSERT_EQ(presenter_->Accept(/*voice_only=*/true, call_id), call_id);
    DrainUntil([&]() {
      presenter_->Tick();
      return presenter_->ActiveCallId() == call_id && presenter_->Screen().kind == CallScreen::Kind::InCall;
    });
    ASSERT_EQ(presenter_->Screen().kind, CallScreen::Kind::InCall);
  }

  /** The inviter's roster for `call_id` (V060: each person's sender state rides it). */
  void Roster(const std::string& call_id, std::vector<CallRosterEntry> entries) {
    CallRosterDetail roster;
    roster.call_id = call_id;
    roster.participants = std::move(entries);
    auto detail = CallControlCodec::EncodeRoster(roster);
    ASSERT_TRUE(detail);
    ASSERT_TRUE(Ingest(CallControlType::CallRoster, *detail, "account:peer"));
  }

  /**
   * The snapshot says `quiet` are not heard (V067, MC004 4: `how`, Reconnecting or CantHear), as the group path's liveness
   * step leaves the call's session; this device among them changes nothing (the session never holds it).
   */
  void PlayQuiet(std::vector<std::string> quiet, const LiveHearing how = LiveHearing::Reconnecting) {
    std::optional<bool> set;
    ASSERT_TRUE(AppRuntime::PostTo(kMediaSessionsOwner, [this, &set, quiet = std::move(quiet), how]() {
      stack_->SetUiStateTapForTest([quiet, how](CallUiState& state) {
        for (LiveParticipantView& person : state.session.participants) {
          const bool not_heard = std::find(quiet.begin(), quiet.end(), person.id) != quiet.end();
          person.hearing = not_heard ? how : LiveHearing::Heard;
          person.quiet = not_heard;
        }
      });
      stack_->PublishUiState();
      set = true;
    }));
    DrainUntil([&]() { return set.has_value(); });
    ASSERT_TRUE(set.has_value());
  }

  /** The snapshot's session does not hold `who` (the call's media not told of them yet); then a refresh. */
  void PlayUntold(const std::string& who) {
    std::optional<bool> set;
    ASSERT_TRUE(AppRuntime::PostTo(kMediaSessionsOwner, [this, &set, who]() {
      stack_->SetUiStateTapForTest([who](CallUiState& state) {
        auto& people = state.session.participants;
        people.erase(std::remove_if(people.begin(), people.end(),
                                    [&who](const LiveParticipantView& person) { return person.id == who; }),
                     people.end());
      });
      stack_->PublishUiState();
      set = true;
    }));
    DrainUntil([&]() { return set.has_value(); });
    ASSERT_TRUE(set.has_value());
  }

  /** The screen once the owner's queue is drained. */
  std::vector<Shown> Members() {
    DrainUntil([]() { return false; }, 100);
    presenter_->Refresh();
    AppRuntime::RunUIAndOwnerTasks();
    return ShownOf(presenter_->Screen());
  }

  static CallRosterEntry Entry(const std::string& identity, const std::string& brought_by = {}) {
    CallRosterEntry entry;
    entry.identity = identity;
    entry.brought_by = brought_by;
    return entry;
  }

  Shown Local() const { return {.identity = local_identity_, .is_local = true}; }

  test::StackSide side_;
  std::map<std::string, SessionGroupStanding> standings_;
  /** How many standings the call has read (each is a read of the group's roster store on a device). */
  int standing_reads_ = 0;
  CallStack* stack_ = nullptr;
  CallUiBackend* ui_ = nullptr;
  std::unique_ptr<CallPresenter> presenter_;
  std::string local_identity_;
};

TEST_F(CallScreenMembersTest, OneToOneShowsThePeerAndTheirSenderState) {
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-pair"));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{{.identity = "account:peer"}, Local()}))
      << "as the invite left them";

  CallRosterEntry peer = Entry("account:peer");
  peer.audio_muted = true;
  peer.video_enabled = true;
  ASSERT_NO_FATAL_FAILURE(Roster("call:members-pair", {peer, Entry(local_identity_)}));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{
                           {.identity = "account:peer", .audio_muted = true, .video_enabled = true}, Local()}));

  peer.audio_muted = false;
  peer.on_hold = true;
  peer.video_paused = true;
  ASSERT_NO_FATAL_FAILURE(Roster("call:members-pair", {peer, Entry(local_identity_)}));
  EXPECT_EQ(Members(),
            ByIdentity(std::vector<Shown>{
                {.identity = "account:peer", .video_enabled = true, .on_hold = true, .video_paused = true}, Local()}));
}

TEST_F(CallScreenMembersTest, AGroupsCallShowsEachPersonWithTheirOwnState) {
  standings_["account:peer"] = {.member = true, .may_bring_guest = true, .may_remove_guest = true};
  standings_["account:bob"] = {.member = true};
  standings_["account:carol"] = {.member = true};
  standings_[local_identity_] = {.member = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-group", std::string(kGroup)));

  CallRosterEntry bob = Entry("account:bob");
  bob.video_enabled = true;
  CallRosterEntry carol = Entry("account:carol");
  carol.audio_muted = true;
  carol.on_hold = true;
  ASSERT_NO_FATAL_FAILURE(Roster("call:members-group", {Entry("account:peer"), Entry(local_identity_), bob, carol}));
  EXPECT_EQ(Members(),
            ByIdentity(std::vector<Shown>{{.identity = "account:peer"},
                                          Local(),
                                          {.identity = "account:bob", .video_enabled = true},
                                          {.identity = "account:carol", .audio_muted = true, .on_hold = true}}));
}

TEST_F(CallScreenMembersTest, AGuestReadsAsTheGuestOfWhoBroughtThem) {
  standings_["account:peer"] = {.member = true, .may_bring_guest = true, .may_remove_guest = true};
  standings_["account:bob"] = {.member = true, .may_bring_guest = true};
  standings_[local_identity_] = {.member = true, .may_remove_guest = true, .may_invite_to_group = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-guest", std::string(kGroup)));

  CallRosterEntry erin = Entry("account:erin", "account:bob");
  erin.video_paused = true;
  ASSERT_NO_FATAL_FAILURE(
      Roster("call:members-guest", {Entry("account:peer"), Entry(local_identity_), Entry("account:bob"), erin}));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{{.identity = "account:peer"},
                                                     Local(),
                                                     {.identity = "account:bob"},
                                                     {.identity = "account:erin",
                                                      .video_paused = true,
                                                      .membership = CallMembership::Guest,
                                                      .brought_by = "account:bob",
                                                      .can_remove = true,
                                                      .can_add_to_group = true}}));
}

// MC002 7: one this device's copy of the group's list lacks, and nobody brought, stays in the call and reads
// "Unverified": Remove for whoever may remove one not in the list, never "Add to the group".
TEST_F(CallScreenMembersTest, OneTheListHereLacksReadsUnverifiedWithRemoveOnly) {
  standings_["account:peer"] = {.member = true};
  standings_[local_identity_] = {.member = true, .may_remove_guest = true, .may_invite_to_group = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-unverified", std::string(kGroup)));

  ASSERT_NO_FATAL_FAILURE(
      Roster("call:members-unverified", {Entry("account:peer"), Entry(local_identity_), Entry("account:frank")}));
  EXPECT_EQ(Members(),
            ByIdentity(std::vector<Shown>{
                {.identity = "account:peer"},
                Local(),
                {.identity = "account:frank", .membership = CallMembership::Unverified, .can_remove = true}}));
}

// MC002 3: the copy here catches up (the caller's invite asked for it) and lists them now. The group's roster-changed
// event makes the screen read its people again, unasked: the Unverified one reads as a Member. Another group's change
// leaves the screen as it was.
TEST_F(CallScreenMembersTest, AnUnverifiedOneReadsAsAMemberOnceTheGroupsRosterChanged) {
  standings_["account:peer"] = {.member = true};
  standings_[local_identity_] = {.member = true, .may_remove_guest = true, .may_invite_to_group = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-caught-up", std::string(kGroup)));
  ASSERT_NO_FATAL_FAILURE(
      Roster("call:members-caught-up", {Entry("account:peer"), Entry(local_identity_), Entry("account:frank")}));
  const std::vector<Shown> unverified = ByIdentity(
      std::vector<Shown>{{.identity = "account:peer"},
                         Local(),
                         {.identity = "account:frank", .membership = CallMembership::Unverified, .can_remove = true}});
  ASSERT_EQ(Members(), unverified);

  standings_["account:frank"] = {.member = true}; // the catch-up landed: this device's copy lists them
  presenter_->OnGroupRosterChanged("group:another");
  AppRuntime::RunUIAndOwnerTasks();
  EXPECT_EQ(ShownOf(presenter_->Screen()), unverified) << "another group's change: the screen is not read again";

  presenter_->OnGroupRosterChanged(kGroup);
  AppRuntime::RunUIAndOwnerTasks();
  EXPECT_EQ(ShownOf(presenter_->Screen()),
            ByIdentity(std::vector<Shown>{{.identity = "account:peer"}, Local(), {.identity = "account:frank"}}))
      << "this group's change: they read as a Member, with nothing to remove or add";
}

// The screen is refreshed every frame in a call, and each standing is a read of the group's roster store: they are read
// once a second, not each frame (a phone stopped the app for the CPU a long group call took). A roster change reads
// them again at once (the test above).
TEST_F(CallScreenMembersTest, TheStandingsAreReadOnceASecondNotEachFrame) {
  standings_["account:peer"] = {.member = true};
  standings_[local_identity_] = {.member = true};
  int64_t now_ms = 5'000'000;
  presenter_->SetSteadyClockForTest([&now_ms]() { return now_ms; });
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-reads", std::string(kGroup)));
  ASSERT_NO_FATAL_FAILURE(Roster("call:members-reads", {Entry("account:peer"), Entry(local_identity_)}));
  ASSERT_GT(standing_reads_, 0) << "the screen read who is in the group";

  const int read = standing_reads_;
  for (int frame = 0; frame < 60; ++frame) {
    now_ms += 16;
    presenter_->Tick();
  }
  EXPECT_EQ(standing_reads_, read) << "a second's frames read nothing again";

  now_ms += 1'000;
  presenter_->Tick();
  EXPECT_GT(standing_reads_, read) << "the next second reads them again";
}

TEST_F(CallScreenMembersTest, SomeoneQuietReadsReconnectingAndThisDeviceNever) {
  standings_["account:peer"] = {.member = true};
  standings_["account:bob"] = {.member = true};
  standings_[local_identity_] = {.member = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-quiet", std::string(kGroup)));
  CallRosterEntry bob = Entry("account:bob");
  bob.audio_muted = true;
  ASSERT_NO_FATAL_FAILURE(Roster("call:members-quiet", {Entry("account:peer"), Entry(local_identity_), bob}));

  ASSERT_NO_FATAL_FAILURE(PlayQuiet({"account:bob", local_identity_}));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{{.identity = "account:peer"},
                                                     Local(),
                                                     {.identity = "account:bob",
                                                      .audio_muted = true,
                                                      .reconnecting = true,
                                                      .hearing = LiveHearing::Reconnecting}}))
      << "this device is never shown reconnecting to itself";

  ASSERT_NO_FATAL_FAILURE(PlayQuiet({}));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{
                           {.identity = "account:peer"}, Local(), {.identity = "account:bob", .audio_muted = true}}))
      << "heard again";
}

// MC004 4 since pp-cpp-comms v0.31.0: in a group call this device may stop hearing someone for the gone window while
// the key's coordinator keeps them in the call. Their row stays, reads "can't hear" (dimmed as reconnecting), and goes
// back to heard when their frames come again.
TEST_F(CallScreenMembersTest, SomeoneThisDeviceCantHearStaysInTheCallUntilHeardAgain) {
  standings_["account:peer"] = {.member = true};
  standings_["account:bob"] = {.member = true};
  standings_[local_identity_] = {.member = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-cant-hear", std::string(kGroup)));
  ASSERT_NO_FATAL_FAILURE(
      Roster("call:members-cant-hear", {Entry("account:peer"), Entry(local_identity_), Entry("account:bob")}));

  ASSERT_NO_FATAL_FAILURE(PlayQuiet({"account:bob"}, LiveHearing::CantHear));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{
                           {.identity = "account:peer"},
                           Local(),
                           {.identity = "account:bob", .reconnecting = true, .hearing = LiveHearing::CantHear}}))
      << "still in the call: can't hear them";

  ASSERT_NO_FATAL_FAILURE(PlayQuiet({}));
  EXPECT_EQ(Members(),
            ByIdentity(std::vector<Shown>{{.identity = "account:peer"}, Local(), {.identity = "account:bob"}}))
      << "heard again";
}

// V067 since pp-cpp-comms v0.11.0: a 1:1 call's peer can go quiet too (their media stopped, the link up). The screen
// says so on their row as on a group's, and the media frame marks them for the 1:1 page (CallMediaFrame).
TEST_F(CallScreenMembersTest, AQuietOneToOnePeerReadsReconnectingUntilHeardAgain) {
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-pair-quiet"));
  ASSERT_NO_FATAL_FAILURE(PlayQuiet({"account:peer"}));
  EXPECT_EQ(Members(),
            ByIdentity(std::vector<Shown>{
                {.identity = "account:peer", .reconnecting = true, .hearing = LiveHearing::Reconnecting}, Local()}));
  ASSERT_EQ(presenter_->Screen().status, CallScreen::Status::Connected) << "the kit's peer is connected";
  EXPECT_TRUE(presenter_->MediaScreen().media.peer_reconnecting) << "the 1:1 page marks them";

  ASSERT_NO_FATAL_FAILURE(PlayQuiet({}));
  EXPECT_EQ(Members(), ByIdentity(std::vector<Shown>{{.identity = "account:peer"}, Local()})) << "heard again";
  EXPECT_FALSE(presenter_->MediaScreen().media.peer_reconnecting);
}

// Someone the rows list and the call's session does not hold yet reads as their row says, on the stream their id gives
// (ShownOf checks it): what the screen showed before it read the session.
TEST_F(CallScreenMembersTest, SomeoneTheSessionWasNotToldOfReadsAsTheirRowSays) {
  standings_["account:peer"] = {.member = true};
  standings_["account:bob"] = {.member = true};
  standings_[local_identity_] = {.member = true};
  ASSERT_NO_FATAL_FAILURE(InCall("call:members-untold", std::string(kGroup)));
  CallRosterEntry bob = Entry("account:bob");
  bob.audio_muted = true;
  bob.video_paused = true;
  ASSERT_NO_FATAL_FAILURE(Roster("call:members-untold", {Entry("account:peer"), Entry(local_identity_), bob}));

  ASSERT_NO_FATAL_FAILURE(PlayUntold("account:bob"));
  EXPECT_EQ(Members(),
            ByIdentity(std::vector<Shown>{{.identity = "account:peer"},
                                          Local(),
                                          {.identity = "account:bob", .audio_muted = true, .video_paused = true}}));
}

} // namespace
} // namespace pp::dude::present
