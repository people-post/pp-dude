// The "call ended" tone as CallPresenter asks for it, with no call stack behind the screen (SetScreenForTest): what
// Leave and the new-call guard do. The connected-call flows over real stacks are in call_failed_redial_test.cpp.
#include "present/CallPresenter.h"

#include <gtest/gtest.h>

#include <functional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

CallScreen Page(const std::string& call_id, const bool connected, const std::string& thread_id = "dm:peer",
                const CallScreen::Status status = CallScreen::Status::Connected) {
  CallScreen s;
  s.kind = CallScreen::Kind::InCall;
  s.call_id = call_id;
  s.thread_id = thread_id;
  s.was_connected = connected;
  s.status = status;
  return s;
}

class CallEndToneWiringTest : public ::testing::Test {
protected:
  void SetUp() override {
    CallPresenter::Callbacks callbacks;
    callbacks.play_call_end_tone = [this]() { ++tones_; };
    callbacks.notify = [](const CallNotice&) {};
    callbacks.confirm_end_current_call = [](std::function<void(bool)> answer) { answer(true); };
    presenter_.BindCallbacks(std::move(callbacks));
  }

  CallPresenter presenter_;
  int tones_ = 0;
};

TEST_F(CallEndToneWiringTest, HangingUpAConnectedCallPlaysTheToneOnce) {
  presenter_.SetScreenForTest(Page("call:a", true));
  (void)presenter_.Leave();
  EXPECT_EQ(tones_, 1);
  (void)presenter_.Leave(); // a stale End: nothing on screen any more
  EXPECT_EQ(tones_, 1);
}

TEST_F(CallEndToneWiringTest, HangingUpACallThatNeverConnectedPlaysNothing) {
  presenter_.SetScreenForTest(Page("call:a", false, "dm:peer", CallScreen::Status::Connecting));
  (void)presenter_.Leave();
  EXPECT_EQ(tones_, 0);
}

TEST_F(CallEndToneWiringTest, AGroupCallWeLeavePlaysTheTone) {
  CallScreen group = Page("call:g", true, "thread-group");
  group.group = true;
  presenter_.SetScreenForTest(group);
  (void)presenter_.Leave();
  EXPECT_EQ(tones_, 1);
}

TEST_F(CallEndToneWiringTest, NoToneWhereTheSoundsAreNotAllowed) {
  CallPresenter::Callbacks callbacks;
  callbacks.play_call_end_tone = [this]() { ++tones_; };
  callbacks.call_end_tone_allowed = []() { return false; };
  presenter_.BindCallbacks(std::move(callbacks));
  presenter_.SetScreenForTest(Page("call:a", true));
  (void)presenter_.Leave();
  EXPECT_EQ(tones_, 0);
}

// "End and call" in another chat: the new call's ringback follows at once, so the old call's end is quiet.
TEST_F(CallEndToneWiringTest, ACallReplacedByANewOneInAnotherChatPlaysNothing) {
  presenter_.SetScreenForTest(Page("call:a", true, "dm:peer"));
  (void)presenter_.CallFromChat("dm:other", false);
  EXPECT_EQ(tones_, 0);
}

// A connected call that dropped keeps its "Call dropped" page for a while; Call pressed meanwhile clears it for the
// new call, with no tone over that call's ringback.
TEST_F(CallEndToneWiringTest, ADroppedCallsPageClearedByANewCallPlaysNothing) {
  presenter_.SetScreenForTest(Page("call:a", true, "dm:peer", CallScreen::Status::Disconnected));
  (void)presenter_.CallFromChat("dm:other", false);
  EXPECT_EQ(tones_, 0);
}

TEST_F(CallEndToneWiringTest, TheSamePageLeftByTheUserOnItsOwnStillPlays) {
  presenter_.SetScreenForTest(Page("call:a", true, "dm:peer", CallScreen::Status::Disconnected));
  (void)presenter_.Leave(); // the user taps End on the dropped page: it was connected, it ends here
  EXPECT_EQ(tones_, 1);
}

TEST_F(CallEndToneWiringTest, TheSuppressionDoesNotLeakIntoTheNextHangUp) {
  presenter_.SetScreenForTest(Page("call:a", true, "dm:peer"));
  (void)presenter_.CallFromChat("dm:other", false);
  EXPECT_EQ(tones_, 0);
  presenter_.SetScreenForTest(Page("call:b", true, "dm:peer"));
  (void)presenter_.Leave();
  EXPECT_EQ(tones_, 1);
}

} // namespace
} // namespace pp::dude::present
