#include "present/chat/ReadWhenLooking.h"

#include <gtest/gtest.h>

namespace pp::dude::present {
namespace {

/** What the shell says shows (ProjectShellChromeSnapshot): no layout is asked. */
ShellChromeSnapshot Showing(NavTab tab, bool chat_shows) {
  ShellChromeSnapshot chrome;
  chrome.nav_tab = tab;
  chrome.chat_shows = chat_shows;
  return chrome;
}

TEST(ReadWhenLookingTest, ReadsOnlyWhenEveryConditionHolds) {
  EXPECT_TRUE(ShouldMarkOpenChatRead(true, true, true, true, false));
}

TEST(ReadWhenLookingTest, EveryOtherCombinationLeavesItUnread) {
  for (int bits = 0; bits < 31; ++bits) { // 31 = attentive, open, on screen, unread, no veto: the case above
    const bool attentive = (bits & 1) != 0;
    const bool open = (bits & 2) != 0;
    const bool shows = (bits & 4) != 0;
    const bool unread = (bits & 8) != 0;
    const bool veto = (bits & 16) == 0; // bit clear = a tap is pending elsewhere
    EXPECT_FALSE(ShouldMarkOpenChatRead(attentive, open, shows, unread, veto)) << "bits=" << bits;
  }
}

// An AI conversation on Home is on screen as much as a chat on Chats; ChatPageShows says no for Home, which is right for
// its other users.
TEST(ChatTranscriptOnScreenTest, TheOpenChatShowingOnEitherTabIsOnScreen) {
  EXPECT_TRUE(ChatTranscriptOnScreen(Showing(NavTab::Home, true), "t1", "t1"));
  EXPECT_FALSE(ChatPageShows(Showing(NavTab::Home, true), "t1", "t1")) << "why ChatPageShows is not used here";
  EXPECT_TRUE(ChatTranscriptOnScreen(Showing(NavTab::Sessions, true), "t1", "t1"));
}

// The list in front, another page in the column, or the call's picture filling the window: the shell says the chat
// does not show, and nothing is read.
TEST(ChatTranscriptOnScreenTest, AChatThatDoesNotShowIsNotOnScreen) {
  EXPECT_FALSE(ChatTranscriptOnScreen(Showing(NavTab::Sessions, false), "t1", "t1"));
  EXPECT_FALSE(ChatTranscriptOnScreen(Showing(NavTab::Home, false), "t1", "t1"));
}

TEST(ChatTranscriptOnScreenTest, AnotherThreadOrNoThreadIsNotOnScreen) {
  EXPECT_FALSE(ChatTranscriptOnScreen(Showing(NavTab::Sessions, true), "t1", "t2"));
  EXPECT_FALSE(ChatTranscriptOnScreen(Showing(NavTab::Sessions, true), "", ""));
}

TEST(TapPendingElsewhereTest, NoTapNoVeto) {
  EXPECT_FALSE(TapPendingElsewhere(std::nullopt, false, "t1"));
}

TEST(TapPendingElsewhereTest, ATapOfAnotherChatVetoes) {
  EXPECT_TRUE(TapPendingElsewhere(std::string("t2"), false, "t1"));
}

TEST(TapPendingElsewhereTest, ATapOfTheOpenChatDoesNot) {
  EXPECT_FALSE(TapPendingElsewhere(std::string("t1"), false, "t1"));
}

TEST(TapPendingElsewhereTest, AnAlertTapWithAnUnknownChatVetoes) {
  EXPECT_TRUE(TapPendingElsewhere(std::nullopt, true, "t1"));
  EXPECT_TRUE(TapPendingElsewhere(std::string(), true, "t1"));
}

} // namespace
} // namespace pp::dude::present
