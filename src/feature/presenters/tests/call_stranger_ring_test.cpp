// A stranger's call counts like a message: its chat is listed when it rings (after the ring is up); a followed ring
// that left leaves a line only on evidence. The ledger and the presenter's decisions, with no call stack behind them.
#include "feature/presenters/CallPresenter.h"
#include "feature/presenters/CallStrangerRing.h"

#include "calls/CallTypes.h"
#include "common/runtime/AppRuntime.h"
#include "live/types/MediaSessionsOwner.h"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <thread>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace pbr {
namespace {

constexpr const char* kCaller = "account:stranger";

PendingCallInvite Invite(const std::string& call_id, const std::string& caller = kCaller) {
  PendingCallInvite invite;
  invite.call_id = call_id;
  invite.inviter_identity = caller;
  return invite;
}

TEST(StrangerRingLedgerTest, ARingIsFollowedOnce) {
  StrangerRingLedger ledger;
  EXPECT_TRUE(ledger.Follow("c1", kCaller, false));
  EXPECT_FALSE(ledger.Follow("c1", kCaller, false)) << "the same ring again (every refresh says it)";
}

TEST(StrangerRingLedgerTest, ARingingCallIsNotOver) {
  StrangerRingLedger ledger;
  ledger.Follow("c1", kCaller, false);
  EXPECT_TRUE(ledger.Observe("c1", "", "", "").empty());
  EXPECT_TRUE(ledger.Observe("c1", "", "", "").empty());
}

TEST(StrangerRingLedgerTest, ARingThatLeavesIsToldOnce) {
  StrangerRingLedger ledger;
  ledger.Follow("c1", kCaller, true);
  const auto ended = ledger.Observe("", "", "", "");
  ASSERT_EQ(ended.size(), 1u);
  EXPECT_EQ(ended[0].call_id, "c1");
  EXPECT_EQ(ended[0].caller, kCaller);
  EXPECT_TRUE(ended[0].video);
  EXPECT_FALSE(ended[0].declined);
  EXPECT_TRUE(ledger.Observe("", "", "", "").empty()) << "the end seen twice";
}

TEST(StrangerRingLedgerTest, DecliningIsToldAsDeclined) {
  StrangerRingLedger ledger;
  ledger.Follow("c1", kCaller, false);
  const auto ended = ledger.Observe("c1", "", "", "c1"); // the click not taken by the stack yet
  ASSERT_EQ(ended.size(), 1u);
  EXPECT_TRUE(ended[0].declined);
}

TEST(StrangerRingLedgerTest, AnAnsweredCallIsNeverTold) {
  for (const auto& look : {std::array<std::string, 4>{"", "c1", "", ""},    // in the call
                           std::array<std::string, 4>{"c1", "", "c1", ""},  // Accept pressed, ring still up
                           std::array<std::string, 4>{"", "", "c1", ""}}) { // Accept pressed, the surface empty a moment
    StrangerRingLedger ledger;
    ledger.Follow("c1", kCaller, false);
    EXPECT_TRUE(ledger.Observe(look[0], look[1], look[2], look[3]).empty());
    EXPECT_TRUE(ledger.Observe("", "", "", "").empty()) << "and not after the call ends either";
  }
}

TEST(StrangerRingLedgerTest, ASecondRingTakingTheScreenLeavesTheFirstFollowedAndEnded) {
  StrangerRingLedger ledger;
  ledger.Follow("c1", kCaller, false);
  ledger.Follow("c2", kCaller, false);
  const auto ended = ledger.Observe("c2", "", "", "");
  ASSERT_EQ(ended.size(), 1u);
  EXPECT_EQ(ended[0].call_id, "c1");
  EXPECT_NE(ledger.Find("c2"), nullptr) << "the second is followed on";
}

class CallStrangerRingPresenterTest : public ::testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize(MediaSessionsManualRuntimeConfig());
    AppRuntime::InitializeUI();
    ports_.find_contact_by_identity = [this](const std::string&, mesh::ContactIdKind) -> Roe<std::optional<Contact>> {
      ++lookups_;
      if (lookup_fails_) {
        return Error("store busy");
      }
      return contact_;
    };
    presenter_.BindPorts(ports_);
    StrangerCallPorts stranger;
    stranger.keep_chat_listed = [this](const std::string& caller) { listed_.push_back(caller); };
    stranger.ring_timed_out = [this](const std::string&) -> std::function<bool()> {
      ++readers_made_;
      return [this]() {
        read_thread_ = std::this_thread::get_id();
        ++reads_;
        return timed_out_;
      };
    };
    stranger.record_missed_call = [this](const StrangerRing& ring) {
      write_thread_ = std::this_thread::get_id();
      missed_.push_back(ring);
    };
    presenter_.BindStrangerCallPorts(std::move(stranger));
  }
  void TearDown() override {
    (void)AppRuntime::DrainWorkersThenUI(std::chrono::milliseconds(1000));
    AppRuntime::ShutdownUI();
    AppRuntime::Shutdown();
  }
  /** The posted UI work, and the workers' reads with their replies. */
  void RunPosted() { (void)AppRuntime::DrainWorkersThenUI(std::chrono::milliseconds(1000)); }

  CallFunctionalPorts ports_;
  CallPresenter presenter_;
  bool lookup_fails_ = false;
  bool timed_out_ = false;
  int lookups_ = 0;
  std::atomic<int> reads_{0};
  int readers_made_ = 0;
  std::thread::id read_thread_;
  std::thread::id write_thread_;
  const std::thread::id ui_thread_ = std::this_thread::get_id();
  std::optional<Contact> contact_; // none: a stranger
  std::vector<std::string> listed_;
  std::vector<StrangerRing> missed_;
};

TEST_F(CallStrangerRingPresenterTest, AStrangersRingListsItsChatOnceAndNotInTheRingsFrame) {
  presenter_.OnRingShown(Invite("c1"));
  EXPECT_TRUE(listed_.empty()) << "nothing but the ledger's note while the ring's frame runs";
  EXPECT_EQ(lookups_, 0);
  RunPosted();
  presenter_.OnRingShown(Invite("c1")); // every refresh says it
  RunPosted();
  ASSERT_EQ(listed_.size(), 1u);
  EXPECT_EQ(listed_[0], kCaller);
  EXPECT_EQ(lookups_, 1) << "the contact is read once per ring, not per refresh";
}

TEST_F(CallStrangerRingPresenterTest, ASecondRingTakingTheScreenIsFollowedAndListedToo) {
  presenter_.OnRingShown(Invite("c1", "account:one"));
  presenter_.OnRingShown(Invite("c2", "account:two"));
  RunPosted();
  ASSERT_EQ(listed_.size(), 2u);
  EXPECT_EQ(listed_[1], "account:two");
  presenter_.ObserveStrangerRing("c2", "", "", ""); // c1 left with no sign
  EXPECT_EQ(readers_made_, 0) << "nothing of c1's end runs in the new ring's frame";
  RunPosted();
  EXPECT_EQ(reads_, 1) << "c1 was a stranger: its store read runs, off the frame";
  EXPECT_TRUE(missed_.empty()) << "and says nothing";
}

TEST_F(CallStrangerRingPresenterTest, AContactsRingChangesNothing) {
  Contact known;
  known.id = "contact-1";
  contact_ = known;
  presenter_.OnRingShown(Invite("c1"));
  RunPosted();
  timed_out_ = true;
  presenter_.ObserveStrangerRing("", "", "", "");
  RunPosted();
  EXPECT_TRUE(listed_.empty());
  EXPECT_TRUE(missed_.empty());
  EXPECT_EQ(readers_made_, 0) << "a contact's ring end never reaches the store read";
  EXPECT_EQ(reads_, 0);
}

TEST_F(CallStrangerRingPresenterTest, AFailedContactLookupChangesNothing) {
  lookup_fails_ = true;
  presenter_.OnRingShown(Invite("c1"));
  RunPosted();
  EXPECT_TRUE(listed_.empty());
}

TEST_F(CallStrangerRingPresenterTest, AGroupsRingChangesNothing) {
  PendingCallInvite invite = Invite("c1");
  invite.origin_group_id = "group-1";
  presenter_.OnRingShown(invite);
  RunPosted();
  timed_out_ = true;
  presenter_.ObserveStrangerRing("", "", "", "");
  RunPosted();
  EXPECT_TRUE(listed_.empty());
  EXPECT_TRUE(missed_.empty());
  EXPECT_EQ(readers_made_, 0);
}

TEST_F(CallStrangerRingPresenterTest, ARingThatJustLeavesWithNoSignWritesNoLine) {
  presenter_.OnRingShown(Invite("c1"));
  RunPosted();
  presenter_.ObserveStrangerRing("c1", "", "", "");
  presenter_.ObserveStrangerRing("", "", "", ""); // answered on another device, or one empty frame
  RunPosted();
  EXPECT_EQ(reads_, 1) << "asked once, off the frame";
  EXPECT_TRUE(missed_.empty());
}

TEST_F(CallStrangerRingPresenterTest, ARingThatRanOutWritesOneLineEvenIfSeenTwice) {
  presenter_.OnRingShown(Invite("c1"));
  RunPosted();
  timed_out_ = true;
  presenter_.ObserveStrangerRing("c1", "", "", "");
  EXPECT_TRUE(missed_.empty()) << "still ringing";
  presenter_.ObserveStrangerRing("", "", "", "");
  presenter_.ObserveStrangerRing("", "", "", "");
  EXPECT_EQ(readers_made_, 0) << "nothing of it runs in the frame that saw the ring leave";
  EXPECT_TRUE(missed_.empty());
  RunPosted();
  EXPECT_EQ(reads_, 1) << "the store read, once";
  EXPECT_NE(read_thread_, ui_thread_) << "on a worker";
  EXPECT_EQ(write_thread_, ui_thread_) << "the line is written in the UI reply";
  ASSERT_EQ(missed_.size(), 1u);
  EXPECT_EQ(missed_[0].call_id, "c1");
  EXPECT_EQ(missed_[0].caller, kCaller);
  EXPECT_FALSE(missed_[0].declined);
}

TEST_F(CallStrangerRingPresenterTest, OurDeclineIsEvidenceByItself) {
  presenter_.OnRingShown(Invite("c1"));
  RunPosted();
  presenter_.ObserveStrangerRing("", "", "", "c1");
  EXPECT_TRUE(missed_.empty()) << "posted, not in the frame";
  RunPosted();
  EXPECT_EQ(reads_, 0) << "our own Decline needs no store read";
  ASSERT_EQ(missed_.size(), 1u);
  EXPECT_TRUE(missed_[0].declined);
}

TEST_F(CallStrangerRingPresenterTest, AnAnsweredCallWritesNoLine) {
  presenter_.OnRingShown(Invite("c1"));
  RunPosted();
  timed_out_ = true;
  presenter_.ObserveStrangerRing("", "c1", "c1", "");
  presenter_.ObserveStrangerRing("", "", "", "");
  RunPosted();
  EXPECT_EQ(reads_, 0);
  EXPECT_TRUE(missed_.empty());
  EXPECT_EQ(listed_.size(), 1u) << "the chat was listed when it rang";
}

TEST_F(CallStrangerRingPresenterTest, ACallRefusedByThePolicyStaysTheBlockedCallsPath) {
  // "Who can call me" drops the invite before any ring: the blocked path records its own line, this path never starts.
  std::vector<BlockedCallInvite> recorded;
  CallFunctionalPorts ports = ports_;
  ports.record_blocked_call = [&recorded](const BlockedCallInvite& blocked) { recorded.push_back(blocked); };
  presenter_.BindPorts(std::move(ports));
  BlockedCallInvite blocked;
  blocked.call_id = "c1";
  blocked.sender_identity = kCaller;
  presenter_.OnInviteBlocked(blocked);
  RunPosted();
  EXPECT_EQ(recorded.size(), 1u);
  EXPECT_TRUE(listed_.empty());
  timed_out_ = true;
  presenter_.ObserveStrangerRing("", "", "", "");
  RunPosted();
  EXPECT_TRUE(missed_.empty());
}

} // namespace
} // namespace pbr
