#include "foundation/platform/ui/MinWindowSize.h"

#include <gtest/gtest.h>

namespace pbr {
namespace {

TEST(MinWindowSizeTest, FollowsTheWindowsDisplayScale) {
  EXPECT_EQ(MinWindowSizePx(1.0f), (WindowSizePx{360, 560}));
  EXPECT_EQ(MinWindowSizePx(1.5f), (WindowSizePx{540, 840}));
  EXPECT_EQ(MinWindowSizePx(2.0f), (WindowSizePx{720, 1120}));
}

TEST(MinWindowSizeTest, NeverLargerThanTheUsableDisplay) {
  EXPECT_EQ(MinWindowSizePx(2.0f, 600, 1000), (WindowSizePx{600, 1000}));
  EXPECT_EQ(MinWindowSizePx(1.0f, 1920, 1040), (WindowSizePx{360, 560}));
  EXPECT_EQ(MinWindowSizePx(1.0f, 0, 0), (WindowSizePx{360, 560})); // unknown bounds: no limit
}

TEST(MinWindowSizeTest, ABadScaleCountsAsOne) {
  EXPECT_EQ(MinWindowSizePx(0.f), (WindowSizePx{360, 560}));
  EXPECT_EQ(MinWindowSizePx(-2.f), (WindowSizePx{360, 560}));
}

} // namespace
} // namespace pbr
