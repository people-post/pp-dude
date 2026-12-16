#include "platform/InboxArrivals.h"

#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

TEST(InboxArrivalsTest, EveryListenerHearsEachArrival) {
  InboxArrivals arrivals;
  int a = 0;
  int b = 0;
  const auto id_a = arrivals.AddListener([&]() { ++a; });
  const auto id_b = arrivals.AddListener([&]() { ++b; });
  EXPECT_NE(id_a, 0u);
  EXPECT_NE(id_a, id_b);
  arrivals.NoteArrival();
  arrivals.NoteArrival();
  EXPECT_EQ(a, 2);
  EXPECT_EQ(b, 2);
}

TEST(InboxArrivalsTest, ARemovedListenerHearsNothingMore) {
  InboxArrivals arrivals;
  int a = 0;
  int b = 0;
  const auto id_a = arrivals.AddListener([&]() { ++a; });
  arrivals.AddListener([&]() { ++b; });
  arrivals.NoteArrival();
  arrivals.RemoveListener(id_a);
  arrivals.RemoveListener(0); // nothing
  arrivals.NoteArrival();
  EXPECT_EQ(a, 1);
  EXPECT_EQ(b, 2);
}

// A listener that removes itself inside its call: no deadlock, and it is not called again.
TEST(InboxArrivalsTest, AListenerMayRemoveItselfInItsCall) {
  InboxArrivals arrivals;
  int calls = 0;
  InboxArrivals::ListenerId self = 0;
  self = arrivals.AddListener([&]() {
    ++calls;
    arrivals.RemoveListener(self);
  });
  arrivals.NoteArrival();
  arrivals.NoteArrival();
  EXPECT_EQ(calls, 1);
}

// One listener removes a later one during the same dispatch: the later one is not called.
TEST(InboxArrivalsTest, AListenerRemovedDuringADispatchIsSkipped) {
  InboxArrivals arrivals;
  int later_calls = 0;
  InboxArrivals::ListenerId later = 0;
  arrivals.AddListener([&]() { arrivals.RemoveListener(later); });
  later = arrivals.AddListener([&]() { ++later_calls; });
  arrivals.NoteArrival();
  EXPECT_EQ(later_calls, 0);
}

TEST(InboxArrivalsTest, MessagingReadyIsAFlag) {
  InboxArrivals arrivals;
  EXPECT_FALSE(arrivals.MessagingReady());
  arrivals.SetMessagingReady(true);
  EXPECT_TRUE(arrivals.MessagingReady());
  arrivals.SetMessagingReady(false);
  EXPECT_FALSE(arrivals.MessagingReady());
}

// Another thread adds and removes listeners while this one dispatches (10 groups of 1000 rounds each): nothing hangs
// or crashes, and the listener that stays hears every arrival. Run under ThreadSanitizer too (PLAN step 2).
TEST(InboxArrivalsTest, AddAndRemoveFromAnotherThreadDuringDispatches) {
  constexpr int kGroups = 10;
  constexpr int kRounds = 1000;
  for (int group = 0; group < kGroups; ++group) {
    InboxArrivals arrivals;
    std::atomic<int> steady{0};
    std::atomic<int> churned{0};
    arrivals.AddListener([&]() { steady.fetch_add(1, std::memory_order_relaxed); });
    std::atomic<bool> go{false};
    std::thread other([&]() {
      while (!go.load()) {
        std::this_thread::yield();
      }
      for (int round = 0; round < kRounds; ++round) {
        const auto id = arrivals.AddListener([&]() { churned.fetch_add(1, std::memory_order_relaxed); });
        arrivals.RemoveListener(id);
      }
    });
    go.store(true);
    for (int round = 0; round < kRounds; ++round) {
      arrivals.NoteArrival();
    }
    other.join();
    EXPECT_EQ(steady.load(), kRounds) << "group " << group;
    EXPECT_LE(churned.load(), kRounds) << "group " << group;
  }
}

} // namespace
} // namespace pp::dude::platform
