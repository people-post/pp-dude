// The short "call ended" tone: which call ends get it (a pure decision, no audio).
#include "present/CallEndToneRule.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

CallEndToneFacts Facts(const CallEndCause cause, const bool connected = true) {
  CallEndToneFacts f;
  f.was_connected = connected;
  f.cause = cause;
  return f;
}

CallScreen InCall(const std::string& call_id, const bool connected) {
  CallScreen s;
  s.kind = CallScreen::Kind::InCall;
  s.call_id = call_id;
  s.was_connected = connected;
  return s;
}

TEST(CallEndToneRuleTest, ADirectCallThatWasConnectedEndsWithTheToneHoweverItEnds) {
  for (const CallEndCause cause : {CallEndCause::LeftHere, CallEndCause::RemoteEnded, CallEndCause::WentAway}) {
    EXPECT_TRUE(CallEndToneWanted(Facts(cause))) << static_cast<int>(cause);
  }
}

TEST(CallEndToneRuleTest, ACallThatNeverConnectedHasNoTone) {
  // Declined, missed, cancelled, failed to connect: none of them was ever live.
  for (const CallEndCause cause : {CallEndCause::LeftHere, CallEndCause::RemoteEnded, CallEndCause::WentAway}) {
    EXPECT_FALSE(CallEndToneWanted(Facts(cause, /*connected=*/false))) << static_cast<int>(cause);
  }
}

TEST(CallEndToneRuleTest, AGroupCallHasTheToneWhenThisDeviceLeavesOrItDropsNotWhenTheOtherSideEndsIt) {
  CallEndToneFacts f = Facts(CallEndCause::LeftHere);
  f.group = true;
  EXPECT_TRUE(CallEndToneWanted(f)); // we left (End, or the alone wait ran out)
  f.cause = CallEndCause::WentAway;
  EXPECT_TRUE(CallEndToneWanted(f)); // it dropped, as a 1:1 call does
  f.cause = CallEndCause::RemoteEnded;
  EXPECT_FALSE(CallEndToneWanted(f));
}

TEST(CallEndToneRuleTest, AGroupMemberLeavingDoesNotEndOurCall) {
  CallScreen before = InCall("call:g", true);
  before.group = true;
  CallScreen after = before; // the roster loses one member; the page stays
  after.members.resize(0);
  EXPECT_FALSE(EndsConnectedCall(before, after));
}

TEST(CallEndToneRuleTest, TheCauseOfAPageGoing) {
  EXPECT_EQ(CallEndCauseOf(true, false), CallEndCause::RemoteEnded);
  EXPECT_EQ(CallEndCauseOf(true, true), CallEndCause::RemoteEnded);
  EXPECT_EQ(CallEndCauseOf(false, true), CallEndCause::LeftHere); // the group's alone wait ran out: we left
  EXPECT_EQ(CallEndCauseOf(false, false), CallEndCause::WentAway);
  CallEndToneFacts alone = Facts(CallEndCauseOf(false, true));
  alone.group = true;
  EXPECT_TRUE(CallEndToneWanted(alone)); // a group's wait-alone end plays
}

TEST(CallEndToneRuleTest, NoToneWhereSoundsAreNotAllowed) {
  CallEndToneFacts f = Facts(CallEndCause::LeftHere);
  f.sounds_allowed = false;
  EXPECT_FALSE(CallEndToneWanted(f));
}

TEST(CallEndToneRuleTest, NoToneWhileAnotherCallIsLiveOrRinging) {
  CallEndToneFacts f = Facts(CallEndCause::RemoteEnded);
  f.other_call_live = true;
  EXPECT_FALSE(CallEndToneWanted(f));
}

TEST(CallEndToneRuleTest, TheToneIsTakenOncePerCall) {
  CallEndToneOnce once;
  // A remote end, then the screen going / the engine reaching Idle: the same call's end seen again.
  EXPECT_TRUE(once.Take("call:a", Facts(CallEndCause::RemoteEnded)));
  EXPECT_FALSE(once.Take("call:a", Facts(CallEndCause::WentAway)));
  EXPECT_FALSE(once.Take("call:a", Facts(CallEndCause::LeftHere)));
  // The next call has its own.
  EXPECT_TRUE(once.Take("call:b", Facts(CallEndCause::LeftHere)));
}

TEST(CallEndToneRuleTest, ARefusedEndIsNotRememberedAsPlayed) {
  CallEndToneOnce once;
  CallEndToneFacts busy = Facts(CallEndCause::RemoteEnded);
  busy.other_call_live = true;
  EXPECT_FALSE(once.Take("call:a", busy));
  EXPECT_TRUE(once.Take("call:a", Facts(CallEndCause::LeftHere)));
}

TEST(CallEndToneRuleTest, NoCallIdNoTone) {
  CallEndToneOnce once;
  EXPECT_FALSE(once.Take("", Facts(CallEndCause::LeftHere)));
}

TEST(CallEndToneRuleTest, OldCallsAreForgottenAfterManyOthers) {
  CallEndToneOnce once;
  EXPECT_TRUE(once.Take("call:0", Facts(CallEndCause::LeftHere)));
  for (int i = 1; i <= 20; ++i) {
    EXPECT_TRUE(once.Take("call:" + std::to_string(i), Facts(CallEndCause::LeftHere)));
  }
  EXPECT_TRUE(once.Take("call:0", Facts(CallEndCause::LeftHere))); // far in the past: ids never come back anyway
  EXPECT_FALSE(once.Take("call:20", Facts(CallEndCause::LeftHere)));
}

TEST(CallEndToneRuleTest, EndsConnectedCallSeesTheConnectedCallGoing) {
  const CallScreen connected = InCall("call:a", true);
  EXPECT_TRUE(EndsConnectedCall(connected, CallScreen{}));
  CallScreen ring;
  ring.kind = CallScreen::Kind::Ringing;
  ring.ring_call_id = "call:b";
  EXPECT_TRUE(EndsConnectedCall(connected, ring)); // ended under a ring: the caller then withholds the tone
  EXPECT_TRUE(EndsConnectedCall(connected, InCall("call:b", true)));
}

TEST(CallEndToneRuleTest, EndsConnectedCallIgnoresTheCallStayingOrNeverConnected) {
  EXPECT_FALSE(EndsConnectedCall(InCall("call:a", true), InCall("call:a", true)));
  EXPECT_FALSE(EndsConnectedCall(InCall("call:a", false), CallScreen{}));
  EXPECT_FALSE(EndsConnectedCall(CallScreen{}, CallScreen{}));
  CallScreen ring;
  ring.kind = CallScreen::Kind::Ringing;
  ring.ring_call_id = "call:a";
  EXPECT_FALSE(EndsConnectedCall(ring, CallScreen{})); // a ring that went (missed / declined)
  EXPECT_FALSE(EndsConnectedCall(InCall("", true), CallScreen{}));
}

} // namespace
} // namespace pp::dude::present
