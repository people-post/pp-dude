#include "platform/CallKitDiagnostics.h"

#include <gtest/gtest.h>

namespace pbr {

// The CallKit timing lines are written wherever a QA origin is compiled in (today every iOS build).
TEST(CallKitDiagnosticsGateTest, OffWithoutAQaAddressOnWithOne) {
  EXPECT_FALSE(CallKitDiagnosticsEnabled(""));
  EXPECT_FALSE(CallKitDiagnosticsEnabled(nullptr));
  EXPECT_TRUE(CallKitDiagnosticsEnabled("https://qa.example.test"));
}

} // namespace pbr
