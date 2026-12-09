#include "feature/presenters/ChatsReceivingWatch.h"

#include <gtest/gtest.h>

#include <chrono>

namespace pbr {
namespace {

using namespace std::chrono_literals;
using Clock = ChatsReceivingWatch::Clock;

const Clock::time_point t0{std::chrono::hours(10)};

/** A running app: messaging ready and online, the start's own receiving already over. */
ChatsReceivingWatch Settled() {
  ChatsReceivingWatch watch;
  watch.LinkOnline(t0 - 1h, true);
  watch.MessagingReady(t0 - 1h);
  watch.Tick(t0 - 1h + 61s);
  EXPECT_FALSE(watch.Receiving());
  return watch;
}

TEST(ChatsReceivingWatchTest, AwayFourMinutesShowsNothing) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  watch.WillEnterForeground(t0 + 4min);
  EXPECT_FALSE(watch.Receiving());
  EXPECT_FALSE(watch.Shown());
}

TEST(ChatsReceivingWatchTest, AwaySixMinutesOnlineNoMessagesShowsSixSeconds) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 5999ms);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 6s);
  EXPECT_FALSE(watch.Shown());
  EXPECT_FALSE(watch.Receiving());
}

TEST(ChatsReceivingWatchTest, AMessageAtFiveSecondsKeepsItToNine) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  watch.Arrival(back + 5s);
  watch.Tick(back + 8999ms);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 9s);
  EXPECT_FALSE(watch.Shown());
}

TEST(ChatsReceivingWatchTest, MessagesThatKeepComingStopAtSixtySeconds) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  for (int s = 1; s < 60; ++s) {
    watch.Arrival(back + std::chrono::seconds(s));
    watch.Tick(back + std::chrono::seconds(s));
    EXPECT_TRUE(watch.Shown()) << s;
  }
  watch.Tick(back + 60s);
  EXPECT_FALSE(watch.Shown());
  EXPECT_FALSE(watch.Receiving());
}

// Back while the link is still connecting: nothing shows (the connecting words do), the floor waits for online, then
// six more seconds.
TEST(ChatsReceivingWatchTest, OnlineOnlyAfterEightSecondsThenSixMore) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  watch.LinkOnline(t0 + 1s, false); // the link dropped while away
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  EXPECT_TRUE(watch.Receiving());
  EXPECT_FALSE(watch.Shown()) << "not online: the line shows the connection";
  watch.Tick(back + 7s);
  EXPECT_FALSE(watch.Shown());
  watch.LinkOnline(back + 8s, true);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 13999ms);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 14s);
  EXPECT_FALSE(watch.Shown());
  EXPECT_FALSE(watch.Receiving());
}

TEST(ChatsReceivingWatchTest, NeverOnlineShowsNothingAndEndsAtSixtySeconds) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  watch.LinkOnline(t0 + 1s, false);
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  watch.Tick(back + 59s);
  EXPECT_TRUE(watch.Receiving());
  EXPECT_FALSE(watch.Shown());
  watch.Tick(back + 60s);
  EXPECT_FALSE(watch.Receiving());
  watch.LinkOnline(back + 61s, true);
  EXPECT_FALSE(watch.Shown()) << "coming online later does not start it";
}

// A cold start counts as a long time away: the first messaging-ready starts it.
TEST(ChatsReceivingWatchTest, ColdStartStartsAtTheFirstMessagingReady) {
  ChatsReceivingWatch watch;
  watch.LinkOnline(t0, true);
  EXPECT_FALSE(watch.Receiving()) << "not before messaging is ready (a custom PIN: after the unlock)";
  watch.MessagingReady(t0 + 3s);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(t0 + 9s);
  EXPECT_FALSE(watch.Shown());
  // A later messaging-ready (a chats reset brings it back) does not start it again.
  watch.MessagingStopped();
  watch.MessagingReady(t0 + 100s);
  EXPECT_FALSE(watch.Receiving());
}

// The network drops and comes back while it shows: it is not started again (the floor resumes where it was).
TEST(ChatsReceivingWatchTest, AReconnectDoesNotStartItAgain) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  watch.LinkOnline(back + 2s, false);
  EXPECT_FALSE(watch.Shown());
  watch.LinkOnline(back + 10s, true);
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 13999ms); // 2 s + 4 s online
  EXPECT_TRUE(watch.Shown());
  watch.Tick(back + 14s);
  EXPECT_FALSE(watch.Receiving());
  watch.LinkOnline(back + 20s, false);
  watch.LinkOnline(back + 30s, true);
  EXPECT_FALSE(watch.Receiving()) << "a reconnect never starts it";
}

// Away long but locked (a custom PIN): it waits for messaging to be ready, then starts.
TEST(ChatsReceivingWatchTest, BackWhileMessagingIsDownStartsOnceReady) {
  ChatsReceivingWatch watch = Settled();
  watch.EnteredBackground(t0);
  watch.MessagingStopped();
  const auto back = t0 + 6min;
  watch.WillEnterForeground(back);
  EXPECT_FALSE(watch.Receiving());
  watch.MessagingReady(back + 20s);
  EXPECT_TRUE(watch.Shown());
}

TEST(ChatsReceivingWatchTest, MessagingStoppedEndsIt) {
  ChatsReceivingWatch watch;
  watch.LinkOnline(t0, true);
  watch.MessagingReady(t0);
  ASSERT_TRUE(watch.Receiving());
  watch.MessagingStopped();
  EXPECT_FALSE(watch.Receiving());
}

} // namespace
} // namespace pbr
