// A stranger's ring on the real call stack (as call_ui_never_detached_test drives it): what the presenter does through
// Refresh — the chat listed after the ring was announced, and a line only on evidence — with the call store's sign
// of a ring that ran out faked at the port.
//
// Media runs with its devices skipped (SetSkipDeviceOpenForTest): no microphone or camera is opened.
#include "feature/presenters/CallPresenter.h"

#include "calls/testing/call_stack_compose_support.h"
#include "calls/hub/CallUiBackend.h"
#include "calls/CallControlCodec.h"
#include "calls/CallTypes.h"
#include "live/types/MediaSessionsOwner.h"
#include "common/runtime/AppRuntime.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pbr {
namespace {

ByteVector TestMediaKey() {
  ByteVector key(32);
  for (size_t i = 0; i < key.size(); ++i) {
    key[i] = static_cast<uint8_t>(0x50 + i);
  }
  return key;
}

class CallStrangerRingFlowTest : public ::testing::Test {
protected:
  void SetUp() override {
    EnsureSodiumInit();
    AppRuntime::Initialize(MediaSessionsManualRuntimeConfig());
    AppRuntime::InitializeUI();
    test::StackSideOptions options;
    mesh::AddressDisclosurePolicy everyone;
    everyone.audience = mesh::DirectAudience::Everyone;
    options.disclosure = everyone;
    ASSERT_NO_FATAL_FAILURE(test::BuildStackSide(side_, "call-stranger-ring-test", 0xe0, options));
    ASSERT_NE(side_.stack->Engine(), nullptr) << "never a real microphone or camera: the kit skips the devices";
    ui_ = side_.ui.get();
    local_identity_ = side_.local_identity;
    side_.dial->connected["account:peer"] = true;
    side_.dial->endpoints["account:peer"] = "/ip4/127.0.0.1/udp/47100/adp/2/p2p/12D3KooWPeer";

    presenter_ = std::make_unique<CallPresenter>();
    CallFunctionalPorts ports;
    ports.initialized = []() { return true; };
    ports.backend = [this]() { return ui_; };
    ports.local_account_identity = [this]() { return std::optional<std::string>(local_identity_); };
    ports.find_contact_by_identity = [this](const std::string&, mesh::ContactIdKind) -> Roe<std::optional<Contact>> {
      return contact_;
    };
    CallPresenter::Callbacks callbacks;
    callbacks.notify = [this](const CallNotice& notice) {
      if (notice.kind == CallNotice::Kind::IncomingCall) {
        events_.push_back("ring notice");
      }
    };
    presenter_->BindCallbacks(std::move(callbacks));
    presenter_->BindPorts(std::move(ports));
    StrangerCallPorts stranger;
    stranger.keep_chat_listed = [this](const std::string&) { events_.push_back("listed"); };
    stranger.ring_timed_out = [this](const std::string&) -> std::function<bool()> {
      return [this]() { return timed_out_.load(); };
    };
    stranger.record_missed_call = [this](const StrangerRing& ring) {
      events_.push_back(ring.declined ? "declined row" : "missed row");
    };
    presenter_->BindStrangerCallPorts(std::move(stranger));
  }

  void TearDown() override {
    (void)AppRuntime::DrainWorkersThenUI(std::chrono::milliseconds(2000));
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

  /** The posted work and the workers' reads with their replies. */
  void Settle() { (void)AppRuntime::DrainWorkersThenUI(std::chrono::milliseconds(1000)); }

  int Count(const std::string& event) const {
    return static_cast<int>(std::count(events_.begin(), events_.end(), event));
  }
  int IndexOf(const std::string& event) const {
    const auto it = std::find(events_.begin(), events_.end(), event);
    return it == events_.end() ? -1 : static_cast<int>(it - events_.begin());
  }

  Roe<void> Ingest(const CallControlType type, const std::string& detail) {
    auto msg = CallControlCodec::BuildSystemMessage("thread:inbox", type, "call control", detail, "account:peer");
    if (!msg) {
      return msg.error();
    }
    const auto family = side_.controls.Find(*msg);
    if (!family || !family->apply) {
      return Error("inbound not bound");
    }
    auto applied = family->apply(*msg, SystemControlContext{"account:peer", std::nullopt, std::nullopt});
    AppRuntime::RunUIAndOwnerTasks();
    return applied;
  }

  /** The peer's ring, up on the screen (the presenter refreshed until it shows). */
  void RingUp(const std::string& call_id) {
    CallInviteDetail invite;
    invite.call_id = call_id;
    invite.inviter_identity = "account:peer";
    invite.invitee_identity = local_identity_;
    invite.media_mode = CallMediaMode::Voice;
    invite.media_epoch = 1;
    invite.media_key_id = "mk:1";
    invite.expires_at = util::NowUnixMs() + kDefaultCallInviteTtlMs;
    auto detail = CallControlCodec::EncodeInvite(invite);
    ASSERT_TRUE(detail);
    ASSERT_TRUE(side_.stack->MediaKeys()->PutEpochKey(call_id, 1, TestMediaKey()));
    ASSERT_TRUE(Ingest(CallControlType::CallInvite, *detail));
    presenter_->Refresh();
    DrainUntil([&]() { return presenter_->Screen().kind == CallScreen::Kind::Ringing; });
    ASSERT_EQ(presenter_->Screen().kind, CallScreen::Kind::Ringing);
    DrainUntil([&]() { return Count("listed") > 0 || contact_.has_value(); }, 500);
  }

  void CallerHangsUp(const std::string& call_id) {
    CallEndedDetail ended;
    ended.call_id = call_id;
    auto detail = CallControlCodec::EncodeEnded(ended);
    ASSERT_TRUE(detail);
    ASSERT_TRUE(Ingest(CallControlType::CallEnded, *detail));
    DrainUntil([&]() {
      presenter_->Tick();
      presenter_->Refresh();
      return presenter_->Screen().kind == CallScreen::Kind::None;
    });
    ASSERT_EQ(presenter_->Screen().kind, CallScreen::Kind::None);
  }

  test::StackSide side_;
  CallUiBackend* ui_ = nullptr;
  std::unique_ptr<CallPresenter> presenter_;
  std::string local_identity_;
  std::optional<Contact> contact_; // none: a stranger
  std::atomic<bool> timed_out_{false};
  std::vector<std::string> events_;
};

TEST_F(CallStrangerRingFlowTest, AStrangersRingListsItsChatOnceAfterTheRingWasAnnounced) {
  ASSERT_NO_FATAL_FAILURE(RingUp("call:s1"));
  presenter_->Refresh();
  presenter_->Refresh();
  DrainUntil([]() { return false; }, 100);
  EXPECT_EQ(Count("ring notice"), 1);
  ASSERT_EQ(Count("listed"), 1);
  EXPECT_LT(IndexOf("ring notice"), IndexOf("listed")) << "the ring never waits for the listing";
}

TEST_F(CallStrangerRingFlowTest, DecliningLeavesOneDeclinedRow) {
  ASSERT_NO_FATAL_FAILURE(RingUp("call:s2"));
  ASSERT_EQ(presenter_->Decline(), "call:s2");
  DrainUntil([&]() {
    presenter_->Refresh();
    return Count("declined row") > 0;
  });
  presenter_->Refresh();
  Settle();
  EXPECT_EQ(Count("declined row"), 1);
  EXPECT_EQ(Count("missed row"), 0);
}

TEST_F(CallStrangerRingFlowTest, ARingThatRanOutLeavesOneMissedRow) {
  ASSERT_NO_FATAL_FAILURE(RingUp("call:s3"));
  timed_out_ = true;                                 // the call store's row for us says Missed
  ASSERT_NO_FATAL_FAILURE(CallerHangsUp("call:s3")); // the ring leaves the screen
  presenter_->Refresh();
  Settle();
  EXPECT_EQ(Count("missed row"), 1);
}

TEST_F(CallStrangerRingFlowTest, ARingThatLeavesWithNoEvidenceLeavesNoRow) {
  ASSERT_NO_FATAL_FAILURE(RingUp("call:s4"));
  timed_out_ = false; // answered on another device looks like this: the ring just goes
  ASSERT_NO_FATAL_FAILURE(CallerHangsUp("call:s4"));
  presenter_->Refresh();
  Settle();
  EXPECT_EQ(Count("missed row"), 0);
  EXPECT_EQ(Count("declined row"), 0);
}

TEST_F(CallStrangerRingFlowTest, AnAnsweredRingLeavesNoRow) {
  ASSERT_NO_FATAL_FAILURE(RingUp("call:s5"));
  timed_out_ = true;
  ASSERT_EQ(presenter_->Accept(/*voice_only=*/true, "call:s5"), "call:s5");
  DrainUntil([&]() {
    presenter_->Tick();
    return presenter_->Screen().kind == CallScreen::Kind::InCall;
  });
  ASSERT_EQ(presenter_->Leave(), "call:s5");
  DrainUntil([&]() {
    presenter_->Tick();
    return presenter_->Screen().kind == CallScreen::Kind::None;
  });
  Settle();
  EXPECT_EQ(Count("missed row"), 0);
  EXPECT_EQ(Count("declined row"), 0);
  EXPECT_EQ(Count("listed"), 1);
}

TEST_F(CallStrangerRingFlowTest, AContactsRingChangesNothing) {
  Contact known;
  known.id = "contact-1";
  contact_ = known;
  ASSERT_NO_FATAL_FAILURE(RingUp("call:s6"));
  timed_out_ = true;
  ASSERT_NO_FATAL_FAILURE(CallerHangsUp("call:s6"));
  presenter_->Refresh();
  Settle();
  EXPECT_EQ(Count("listed"), 0);
  EXPECT_EQ(Count("missed row"), 0);
  EXPECT_EQ(Count("ring notice"), 1) << "the ring itself is as before";
}

} // namespace
} // namespace pbr
