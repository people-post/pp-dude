#include "platform/ui/MinWindowSize.h"

#include <gtest/gtest.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

TEST(MinWindowSizeTest, WindowCoordsPerDpDividesTheDisplayScaleByThePixelDensity) {
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(2.0f, 2.0f), 1.0f); // Retina Mac: points, density 2
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(1.0f, 1.0f), 1.0f); // non-Retina Mac
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(1.0f, 1.0f), 1.0f); // Windows 100%
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(1.5f, 1.0f), 1.5f); // Windows 150%: pixels
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(2.0f, 1.0f), 2.0f); // Windows 200%
}

TEST(MinWindowSizeTest, AZeroOrNegativeDensityCountsAsOne) {
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(1.5f, 0.0f), 1.5f);
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(1.5f, -2.0f), 1.5f);
  EXPECT_FLOAT_EQ(WindowCoordsPerDp(0.0f, 1.0f), 1.0f); // a bad scale too
}

TEST(MinWindowSizeTest, ARetinaMacWithAUsableAreaOf1512x944IsNotClamped) {
  const WindowSizePx size = MinWindowSizePx(WindowCoordsPerDp(2.0f, 2.0f), 1512, 944);
  EXPECT_EQ(size, (WindowSizePx{360, 560}));
}

TEST(MinWindowSizeTest, FollowsTheWindowCoordsPerDp) {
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
} // namespace pp::dude::platform
