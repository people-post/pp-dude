#include "platform/CallSystemUi.h"

#include <gtest/gtest.h>

#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

using SystemCall = ICallSystemUi::SystemCall;

// The audio owner's hint (pp-cpp-comms AudioOwner::NoteSystemCall) reads the system screen's calls: a call answered
// there is the call's own (the system gives it the session), whatever else is up; then one shown and not answered;
// then a push's call the app is ending at once.
TEST(CallSystemUiSystemCallTest, AnAnsweredCallComesFirstThenAShownOneThenOneEndingAtOnce) {
  EXPECT_EQ(ICallSystemUi::SystemCallOf(true, true, true), SystemCall::CallsOwn);
  EXPECT_EQ(ICallSystemUi::SystemCallOf(true, false, false), SystemCall::CallsOwn);
  EXPECT_EQ(ICallSystemUi::SystemCallOf(false, true, true), SystemCall::ShownPending);
  EXPECT_EQ(ICallSystemUi::SystemCallOf(false, true, false), SystemCall::ShownPending);
  EXPECT_EQ(ICallSystemUi::SystemCallOf(false, false, true), SystemCall::EndsAtOnce);
}

TEST(CallSystemUiSystemCallTest, NothingOnTheSystemScreenIsNoSystemCall) {
  EXPECT_EQ(ICallSystemUi::SystemCallOf(false, false, false), SystemCall::None);
}

} // namespace
} // namespace pp::dude::platform
