// A stranger's call counts like a message: its chat is listed when it rings; a ring nobody answered here is told once.
#include "feature/presenters/CallPresenter.h"
#include "feature/presenters/CallStrangerRing.h"

#include "calls/CallTypes.h"

#include <gtest/gtest.h>

#include <array>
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
  EXPECT_TRUE(ledger.Begin("c1", kCaller, false));
  EXPECT_FALSE(ledger.Begin("c1", kCaller, false)) << "the same ring again (a redraw)";
}

TEST(StrangerRingLedgerTest, ARingingCallIsNotOver) {
  StrangerRingLedger ledger;
  ledger.Begin("c1", kCaller, false);
  EXPECT_FALSE(ledger.Observe("c1", "", "", ""));
  EXPECT_FALSE(ledger.Observe("c1", "", "", ""));
}

TEST(StrangerRingLedgerTest, ARingThatEndsUnansweredIsToldOnce) {
  StrangerRingLedger ledger;
  ledger.Begin("c1", kCaller, true);
  const auto ended = ledger.Observe("", "", "", "");
  ASSERT_TRUE(ended);
  EXPECT_EQ(ended->call_id, "c1");
  EXPECT_EQ(ended->caller, kCaller);
  EXPECT_TRUE(ended->video);
  EXPECT_FALSE(ended->declined);
  EXPECT_FALSE(ledger.Observe("", "", "", "")) << "the end seen twice";
}

TEST(StrangerRingLedgerTest, DecliningIsToldAsDeclined) {
  StrangerRingLedger ledger;
  ledger.Begin("c1", kCaller, false);
  const auto ended = ledger.Observe("c1", "", "", "c1"); // the click not taken by the stack yet
  ASSERT_TRUE(ended);
  EXPECT_TRUE(ended->declined);
}

TEST(StrangerRingLedgerTest, AnAnsweredCallIsNeverTold) {
  for (const auto& look : {std::array<std::string, 4>{"", "c1", "", ""},    // in the call
                           std::array<std::string, 4>{"c1", "", "c1", ""},  // Accept pressed, ring still up
                           std::array<std::string, 4>{"", "", "c1", ""}}) { // Accept pressed, the surface empty a moment
    StrangerRingLedger ledger;
    ledger.Begin("c1", kCaller, false);
    EXPECT_FALSE(ledger.Observe(look[0], look[1], look[2], look[3]));
    EXPECT_FALSE(ledger.Observe("", "", "", "")) << "and not after the call ends either";
  }
}

TEST(StrangerRingLedgerTest, ASecondRingEndsTheFirst) {
  StrangerRingLedger ledger;
  ledger.Begin("c1", kCaller, false);
  const auto ended = ledger.Observe("c2", "", "", "");
  ASSERT_TRUE(ended);
  EXPECT_EQ(ended->call_id, "c1");
}

class CallStrangerRingPresenterTest : public ::testing::Test {
protected:
  void SetUp() override {
    ports_.find_contact_by_identity = [this](const std::string&, mesh::ContactIdKind) -> Roe<std::optional<Contact>> {
      if (lookup_fails_) {
        return Error("store busy");
      }
      return contact_;
    };
    presenter_.BindPorts(ports_);
    StrangerCallPorts stranger;
    stranger.keep_chat_listed = [this](const std::string& caller) { listed_.push_back(caller); };
    stranger.record_missed_call = [this](const StrangerRing& ring) { missed_.push_back(ring); };
    presenter_.BindStrangerCallPorts(std::move(stranger));
  }

  CallFunctionalPorts ports_;
  CallPresenter presenter_;
  bool lookup_fails_ = false;
  std::optional<Contact> contact_; // none: a stranger
  std::vector<std::string> listed_;
  std::vector<StrangerRing> missed_;
};

TEST_F(CallStrangerRingPresenterTest, AStrangersRingListsItsChatOnce) {
  presenter_.OnRingShown(Invite("c1"));
  presenter_.OnRingShown(Invite("c1"));
  ASSERT_EQ(listed_.size(), 1u);
  EXPECT_EQ(listed_[0], kCaller);
}

TEST_F(CallStrangerRingPresenterTest, AContactsRingChangesNothing) {
  Contact known;
  known.id = "contact-1";
  contact_ = known;
  presenter_.OnRingShown(Invite("c1"));
  presenter_.ObserveStrangerRing("", "", "", "");
  EXPECT_TRUE(listed_.empty());
  EXPECT_TRUE(missed_.empty());
}

TEST_F(CallStrangerRingPresenterTest, AFailedContactLookupChangesNothing) {
  lookup_fails_ = true;
  presenter_.OnRingShown(Invite("c1"));
  EXPECT_TRUE(listed_.empty());
}

TEST_F(CallStrangerRingPresenterTest, AGroupsRingChangesNothing) {
  PendingCallInvite invite = Invite("c1");
  invite.origin_group_id = "group-1";
  presenter_.OnRingShown(invite);
  presenter_.ObserveStrangerRing("", "", "", "");
  EXPECT_TRUE(listed_.empty());
  EXPECT_TRUE(missed_.empty());
}

TEST_F(CallStrangerRingPresenterTest, AnUnansweredEndWritesOneLineEvenIfSeenTwice) {
  presenter_.OnRingShown(Invite("c1"));
  presenter_.ObserveStrangerRing("c1", "", "", "");
  EXPECT_TRUE(missed_.empty()) << "still ringing";
  presenter_.ObserveStrangerRing("", "", "", "");
  presenter_.ObserveStrangerRing("", "", "", "");
  ASSERT_EQ(missed_.size(), 1u);
  EXPECT_EQ(missed_[0].call_id, "c1");
  EXPECT_EQ(missed_[0].caller, kCaller);
}

TEST_F(CallStrangerRingPresenterTest, AnAnsweredCallWritesNoLine) {
  presenter_.OnRingShown(Invite("c1"));
  presenter_.ObserveStrangerRing("", "c1", "c1", "");
  presenter_.ObserveStrangerRing("", "", "", "");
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
  EXPECT_EQ(recorded.size(), 1u);
  EXPECT_TRUE(listed_.empty());
  presenter_.ObserveStrangerRing("", "", "", "");
  EXPECT_TRUE(missed_.empty());
}

} // namespace
} // namespace pbr
