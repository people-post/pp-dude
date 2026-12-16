#include "present/settings/ReachabilityNudge.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace {

TEST(ReachabilityNudgeTest, SeverityOrdersBlockedAboveOutboundOnly) {
  EXPECT_EQ(pp::dude::present::ReachabilityNudgeSeverity(""), 0);
  EXPECT_EQ(pp::dude::present::ReachabilityNudgeSeverity("reachable"), 0);
  EXPECT_LT(pp::dude::present::ReachabilityNudgeSeverity("outbound_only"),
            pp::dude::present::ReachabilityNudgeSeverity("blocked"));
}

} // namespace
