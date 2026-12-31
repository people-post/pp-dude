#include "product/AccountsChangedTurn.h"

#include <gtest/gtest.h>

#include <atomic>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace pp::dude::product {
namespace {

// Kept cards changing for three accounts before the owner's turn runs: one turn is asked for, and it takes all three.
TEST(AccountsChangedTurnTest, ChangesBeforeTheTurnRideOneTurn) {
  AccountsChangedTurn turn;
  EXPECT_TRUE(turn.Note("acct-a")) << "the first asks for the turn";
  EXPECT_FALSE(turn.Note("acct-b"));
  EXPECT_FALSE(turn.Note("acct-a"));
  EXPECT_FALSE(turn.Note("acct-c"));
  EXPECT_EQ(turn.Take(), (std::unordered_set<std::string>{"acct-a", "acct-b", "acct-c"}));
  EXPECT_TRUE(turn.Note("acct-d")) << "after the take, a change asks for a new turn";
  EXPECT_EQ(turn.Take(), std::unordered_set<std::string>{"acct-d"});
  EXPECT_TRUE(turn.Take().empty());
}

// Workers noting at once: exactly one of them posts, and the turn takes every account.
TEST(AccountsChangedTurnTest, ManyThreadsAskForOneTurn) {
  AccountsChangedTurn turn;
  std::atomic<int> posts{0};
  std::vector<std::thread> workers;
  for (int i = 0; i < 8; ++i) {
    workers.emplace_back([&turn, &posts, i]() {
      for (int j = 0; j < 100; ++j) {
        if (turn.Note("acct-" + std::to_string(i * 100 + j))) {
          ++posts;
        }
      }
    });
  }
  for (std::thread& worker : workers) {
    worker.join();
  }
  EXPECT_EQ(posts.load(), 1);
  EXPECT_EQ(turn.Take().size(), 800u);
}

} // namespace
} // namespace pp::dude::product
