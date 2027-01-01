#include "platform/ui/renderer/TextLoupeGeometry.h"

#include <gtest/gtest.h>

#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

constexpr int kPhoneWidth = 390;
constexpr int kPhoneHeight = 844;

TEST(TextLoupeGeometryTest, TheLoupeIsACapsuleWiderThanItIsTall) {
  const LoupeShape shape = LoupeShapePx(1.f);
  EXPECT_FLOAT_EQ(shape.half_width_px, 70.f);
  EXPECT_FLOAT_EQ(shape.half_height_px, 24.f);
  EXPECT_FLOAT_EQ(shape.corner_radius_px, shape.half_height_px);

  const LoupeShape doubled = LoupeShapePx(2.f);
  EXPECT_FLOAT_EQ(doubled.half_width_px, 140.f);
  EXPECT_FLOAT_EQ(doubled.half_height_px, 48.f);
}

TEST(TextLoupeGeometryTest, TheCaptureIsTheLoupeOverTheZoomCentredOnTheTouch) {
  const LoupeCapture capture = LoupeCaptureFor({200.f, 400.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_EQ(capture.width, 104); // ceil(140 / 1.35)
  EXPECT_EQ(capture.height, 36); // ceil(48 / 1.35)
  EXPECT_EQ(capture.region.x0, 200 - 52);
  EXPECT_EQ(capture.region.x1, 200 + 52);
  EXPECT_EQ(capture.region.y0, 400 - 18);
  EXPECT_EQ(capture.region.y1, 400 + 18);
}

TEST(TextLoupeGeometryTest, TheCaptureScalesWithTheScreensDensity) {
  const LoupeCapture capture = LoupeCaptureFor({600.f, 1200.f}, 3.f, 1170, 2532);
  EXPECT_EQ(capture.width, 312);  // ceil(420 / 1.35)
  EXPECT_EQ(capture.height, 107); // ceil(144 / 1.35)
}

TEST(TextLoupeGeometryTest, NearAnEdgeTheCaptureMovesInsideTheScreenAtItsSize) {
  const LoupeCapture capture = LoupeCaptureFor({5.f, 3.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_EQ(capture.region.x0, 0);
  EXPECT_EQ(capture.region.y0, 0);
  EXPECT_EQ(capture.region.x1, capture.width);
  EXPECT_EQ(capture.region.y1, capture.height);

  const LoupeCapture far = LoupeCaptureFor({388.f, 843.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_EQ(far.region.x1, kPhoneWidth);
  EXPECT_EQ(far.region.y1, kPhoneHeight);
  EXPECT_EQ(far.region.x1 - far.region.x0, far.width);
  EXPECT_EQ(far.region.y1 - far.region.y0, far.height);
}

TEST(TextLoupeGeometryTest, AScreenSmallerThanTheCaptureIsTakenWhole) {
  const LoupeCapture capture = LoupeCaptureFor({40.f, 10.f}, 1.f, 80, 20);
  EXPECT_EQ(capture.region.x0, 0);
  EXPECT_EQ(capture.region.y0, 0);
  EXPECT_EQ(capture.region.x1, 80);
  EXPECT_EQ(capture.region.y1, 20);
}

TEST(TextLoupeGeometryTest, TheLoupeSitsALineAndAGapAboveTheTouch) {
  const LoupePoint centre = LoupeCentre({200.f, 400.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_FLOAT_EQ(centre.x, 200.f);
  EXPECT_FLOAT_EQ(centre.y, 400.f - 50.f);
  // The capsule's lower edge clears the line's top: 50 - 24 above the centre, 10 of it the half line.
  EXPECT_GT(400.f - 10.f - (centre.y + 24.f), 0.f);

  const LoupePoint dense = LoupeCentre({600.f, 1200.f}, 3.f, 1170, 2532);
  EXPECT_FLOAT_EQ(dense.y, 1200.f - 150.f);
}

TEST(TextLoupeGeometryTest, NearAnEdgeTheWholeLoupeStaysOnScreen) {
  const LoupePoint left_top = LoupeCentre({10.f, 20.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_FLOAT_EQ(left_top.x, 70.f);
  EXPECT_FLOAT_EQ(left_top.y, 24.f);

  const LoupePoint right = LoupeCentre({385.f, 400.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_FLOAT_EQ(right.x, kPhoneWidth - 70.f);

  const LoupePoint bottom = LoupeCentre({200.f, 900.f}, 1.f, kPhoneWidth, kPhoneHeight);
  EXPECT_FLOAT_EQ(bottom.y, kPhoneHeight - 24.f);
}

TEST(TextLoupeGeometryTest, AScreenNarrowerThanTheLoupeCentresIt) {
  const LoupePoint centre = LoupeCentre({10.f, 400.f}, 1.f, 100, kPhoneHeight);
  EXPECT_FLOAT_EQ(centre.x, 50.f);
}

} // namespace
} // namespace pp::dude::platform
