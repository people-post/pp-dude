#include "present/InboxQuietWatch.h"

#include <gtest/gtest.h>

#include <chrono>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

using namespace std::chrono_literals;
using Clock = InboxQuietWatch::Clock;
using Reason = InboxQuietWatch::EndReason;

const Clock::time_point t0{std::chrono::hours(1)};

InboxQuietWatch Make() {
  return InboxQuietWatch({.floor = 6000ms, .arrival_quiet = 4000ms, .cap = 60000ms});
}

TEST(InboxQuietWatchTest, IdleUntilStarted) {
  InboxQuietWatch watch = Make();
  EXPECT_FALSE(watch.Active());
  EXPECT_FALSE(watch.Done());
  watch.Arrival(t0);
  watch.Tick(t0 + 100s);
  EXPECT_EQ(watch.Arrivals(), 0) << "nothing counts before Start";
  EXPECT_EQ(watch.Reason(), Reason::None);
}

TEST(InboxQuietWatchTest, WithoutArrivalsItEndsAtTheFloor) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 5999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 6s);
  EXPECT_TRUE(watch.Done());
  EXPECT_FALSE(watch.Active());
  EXPECT_EQ(watch.Reason(), Reason::Floor);
  EXPECT_EQ(watch.Arrivals(), 0);
}

// An arrival late in the floor: it ends `arrival_quiet` after that arrival.
TEST(InboxQuietWatchTest, AnArrivalMovesTheEndToQuietAfterIt) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  watch.Arrival(t0 + 5s);
  watch.Tick(t0 + 8999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 9s);
  EXPECT_TRUE(watch.Done());
  EXPECT_EQ(watch.Reason(), Reason::Quiet);
  EXPECT_EQ(watch.Arrivals(), 1);
}

// An arrival early in the floor: the floor is the later of the two, and it ends there.
TEST(InboxQuietWatchTest, AnEarlyArrivalLeavesTheFloor) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  watch.Arrival(t0 + 1s);
  watch.Tick(t0 + 5999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 6s);
  EXPECT_TRUE(watch.Done());
  EXPECT_EQ(watch.Reason(), Reason::Floor);
  EXPECT_EQ(watch.Arrivals(), 1);
}

TEST(InboxQuietWatchTest, ArrivalsInARowKeepMovingTheEnd) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  for (int s = 3; s <= 15; s += 3) {
    watch.Arrival(t0 + std::chrono::seconds(s));
    watch.Tick(t0 + std::chrono::seconds(s) + 2s);
    EXPECT_TRUE(watch.Active()) << s;
  }
  watch.Tick(t0 + 18999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 19s);
  EXPECT_EQ(watch.Reason(), Reason::Quiet);
  EXPECT_EQ(watch.Arrivals(), 5);
}

TEST(InboxQuietWatchTest, ArrivalsThatNeverStopEndAtTheCap) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  for (int s = 1; s < 60; ++s) {
    watch.Arrival(t0 + std::chrono::seconds(s));
    EXPECT_TRUE(watch.Active()) << s;
  }
  watch.Tick(t0 + 60s);
  EXPECT_TRUE(watch.Done());
  EXPECT_EQ(watch.Reason(), Reason::Cap);
  EXPECT_EQ(watch.Arrivals(), 59);
  watch.Arrival(t0 + 61s);
  EXPECT_EQ(watch.Arrivals(), 59) << "nothing counts once done";
}

// Paused: the floor and the quiet stand still, the cap goes on.
TEST(InboxQuietWatchTest, PauseHoldsTheFloorButNotTheCap) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  watch.Pause(t0);
  watch.Tick(t0 + 30s);
  EXPECT_TRUE(watch.Active()) << "the floor does not run while paused";
  watch.Resume(t0 + 30s);
  watch.Tick(t0 + 35999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 36s);
  EXPECT_EQ(watch.Reason(), Reason::Floor);

  InboxQuietWatch never = Make();
  never.Start(t0);
  never.Pause(t0 + 1s);
  never.Tick(t0 + 59999ms);
  EXPECT_TRUE(never.Active());
  never.Tick(t0 + 60s);
  EXPECT_EQ(never.Reason(), Reason::Cap);
}

// An arrival while paused gets its whole quiet once the watch runs again.
TEST(InboxQuietWatchTest, AnArrivalWhilePausedGetsItsQuietAfterResume) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  watch.Pause(t0 + 4s);    // 4 s run
  watch.Arrival(t0 + 10s); // at 4 s run: ends at 8 s run
  watch.Resume(t0 + 20s);
  watch.Tick(t0 + 23999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 24s);
  EXPECT_EQ(watch.Reason(), Reason::Quiet);
  EXPECT_EQ(watch.Arrivals(), 1);
}

TEST(InboxQuietWatchTest, PauseAndResumeTwiceAreHarmless) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  watch.Pause(t0 + 1s);
  watch.Pause(t0 + 3s);
  watch.Resume(t0 + 5s);
  watch.Resume(t0 + 7s); // already running: the run since 5 s keeps counting
  watch.Tick(t0 + 9999ms);
  EXPECT_TRUE(watch.Active());
  watch.Tick(t0 + 10s); // 1 s + 5 s
  EXPECT_EQ(watch.Reason(), Reason::Floor);
}

TEST(InboxQuietWatchTest, StartAgainBeginsAfresh) {
  InboxQuietWatch watch = Make();
  watch.Start(t0);
  watch.Arrival(t0 + 1s);
  watch.Tick(t0 + 6s);
  ASSERT_TRUE(watch.Done());
  watch.Start(t0 + 100s);
  EXPECT_TRUE(watch.Active());
  EXPECT_EQ(watch.Arrivals(), 0);
  EXPECT_EQ(watch.Reason(), Reason::None);
  watch.Tick(t0 + 106s);
  EXPECT_EQ(watch.Reason(), Reason::Floor);
}

} // namespace
} // namespace pp::dude::present
