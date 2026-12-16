#include "present/chat/InboundMessageRoute.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

using Clock = PendingNotificationTap::Clock;
const Clock::time_point t0{};

// The notification tap still opens its chat once its message is stored, and every stored message — the tapped one or
// not — is one arrival for the inbox watchers.
TEST(InboundMessageRouteTest, TheTappedMessageOpensItsChatAndEachMessageIsOneArrival) {
  PendingNotificationTap taps;
  InboxArrivals arrivals;
  int heard = 0;
  arrivals.AddListener([&]() { ++heard; });
  std::vector<std::string> opened;
  const auto open = [&](std::string thread_id) { opened.push_back(std::move(thread_id)); };

  taps.Record("", /*call_wake=*/false, "msg-1", t0); // a message alert's tap, waiting for msg-1

  RouteInboundMessage("msg-2", "thread-2", taps, t0, arrivals, open);
  EXPECT_TRUE(opened.empty()) << "another message does not take the tap";
  EXPECT_EQ(heard, 1);

  RouteInboundMessage("msg-1", "thread-1", taps, t0, arrivals, open);
  EXPECT_EQ(opened, (std::vector<std::string>{"thread-1"}));
  EXPECT_EQ(heard, 2);

  RouteInboundMessage("msg-1", "thread-1", taps, t0, arrivals, open);
  EXPECT_EQ(opened.size(), 1u) << "the tap is taken once";
  EXPECT_EQ(heard, 3);
}

TEST(InboundMessageRouteTest, WithoutATapItIsOnlyAnArrival) {
  PendingNotificationTap taps;
  InboxArrivals arrivals;
  int heard = 0;
  arrivals.AddListener([&]() { ++heard; });
  int opened = 0;
  RouteInboundMessage("msg-1", "thread-1", taps, t0, arrivals, [&](std::string) { ++opened; });
  EXPECT_EQ(opened, 0);
  EXPECT_EQ(heard, 1);
}

} // namespace
} // namespace pp::dude::present
