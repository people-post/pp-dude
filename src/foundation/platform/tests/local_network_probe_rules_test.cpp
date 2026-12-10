#include "foundation/platform/LocalNetworkProbeRules.h"

#include <gtest/gtest.h>

namespace pbr {
namespace {

using Rules = LocalNetworkProbeRules;

// Runs ticks with the app in the foreground (or not) until the rules answer; returns the answer or nullopt.
std::optional<LocalNetworkAccess> TickFor(Rules& rules, const int ms, const bool active = true) {
  std::optional<LocalNetworkAccess> answer;
  for (int t = 0; t < ms; t += Rules::kTickMs) {
    answer = rules.OnTick(active);
    if (answer) {
      break;
    }
  }
  return answer;
}

TEST(LocalNetworkProbeRulesTest, ABrowseResultIsGrantedAtOnce) {
  Rules rules;
  rules.OnBrowseResult();
  EXPECT_EQ(rules.Decision(), LocalNetworkAccess::Granted);
}

TEST(LocalNetworkProbeRulesTest, ReadyAloneIsNotAnAnswer) {
  // The browser reaching `ready` is not reported to the rules at all: with nothing found, the probe runs to the
  // timeout and says Unknown, never Granted.
  Rules rules;
  const auto answer = TickFor(rules, Rules::kTimeoutActiveMs + Rules::kTickMs);
  EXPECT_EQ(answer, LocalNetworkAccess::Unknown);
}

TEST(LocalNetworkProbeRulesTest, ARefusalReportedAtOnceStillEndsDenied) {
  Rules rules;
  rules.OnPolicyDenied(); // before the first tick: the refusal is reported while the probe starts
  EXPECT_FALSE(rules.Decision());
  const auto answer = TickFor(rules, Rules::kDeniedSettleMs);
  EXPECT_EQ(answer, LocalNetworkAccess::Denied);
}

TEST(LocalNetworkProbeRulesTest, ARefusalAfterReadyAndAFewTicksIsDeniedAfterTheSettleTime) {
  Rules rules;
  EXPECT_FALSE(TickFor(rules, 1000)); // `ready` came first and said nothing
  rules.OnPolicyDenied();
  EXPECT_FALSE(TickFor(rules, Rules::kDeniedSettleMs - Rules::kTickMs));
  EXPECT_EQ(rules.OnTick(true), LocalNetworkAccess::Denied);
}

TEST(LocalNetworkProbeRulesTest, TimeSpentInTheBackgroundDoesNotSettleARefusal) {
  Rules rules;
  rules.OnPolicyDenied();
  EXPECT_FALSE(TickFor(rules, 20000, /*active=*/false)) << "the system's alert is up: the state is not trusted yet";
  EXPECT_EQ(TickFor(rules, Rules::kDeniedSettleMs, /*active=*/true), LocalNetworkAccess::Denied);
}

TEST(LocalNetworkProbeRulesTest, AResultBeatsARefusalThatHasNotSettled) {
  Rules rules;
  rules.OnPolicyDenied();
  EXPECT_FALSE(rules.OnTick(true));
  rules.OnBrowseResult();
  EXPECT_EQ(rules.Decision(), LocalNetworkAccess::Granted);
  EXPECT_EQ(rules.OnTick(true), LocalNetworkAccess::Granted) << "the first answer stands";
}

TEST(LocalNetworkProbeRulesTest, ARefusalThatSettledIsNotOverturnedByALateResult) {
  Rules rules;
  rules.OnPolicyDenied();
  ASSERT_EQ(TickFor(rules, Rules::kDeniedSettleMs), LocalNetworkAccess::Denied);
  rules.OnBrowseResult();
  EXPECT_EQ(rules.Decision(), LocalNetworkAccess::Denied);
}

TEST(LocalNetworkProbeRulesTest, AnotherBrowserFailureIsUnknown) {
  Rules rules;
  rules.OnOtherBrowserFailure();
  EXPECT_EQ(rules.Decision(), LocalNetworkAccess::Unknown);
}

TEST(LocalNetworkProbeRulesTest, TheTotalTimeoutEndsAProbeThatStayedInTheBackground) {
  Rules rules;
  EXPECT_EQ(TickFor(rules, Rules::kTimeoutTotalMs + Rules::kTickMs, /*active=*/false), LocalNetworkAccess::Unknown);
}

} // namespace
} // namespace pbr
