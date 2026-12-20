// Where the picture viewer draws its picture (projects/in-app-reader ir3): fitted, zoomed about a point, panned, never
// past its edges; looser while held (below the fit, pulled), springing back after.
#include "view/picture/PictureViewFrame.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

using Rect = PictureViewFrame::Rect;

// A 400 x 200 picture in a 200 x 400 dp viewport at 2 px a dp: fitted to the width, 200 x 100 dp, centred.
PictureViewFrame Wide() {
  PictureViewFrame frame(400, 200);
  frame.SetViewport(200, 400, 2.0);
  return frame;
}

TEST(PictureViewFrameTest, ThePictureIsFittedWholeAndCentred) {
  const Rect shown = Wide().Shown();
  EXPECT_DOUBLE_EQ(shown.width, 200.0);
  EXPECT_DOUBLE_EQ(shown.height, 100.0);
  EXPECT_DOUBLE_EQ(shown.x, -100.0);
  EXPECT_DOUBLE_EQ(shown.y, -50.0);
  PictureViewFrame tall(100, 400);
  tall.SetViewport(200, 400, 1.0);
  EXPECT_DOUBLE_EQ(tall.Shown().width, 100.0) << "fitted to the height";
  EXPECT_DOUBLE_EQ(tall.Shown().height, 400.0);
}

TEST(PictureViewFrameTest, ZoomKeepsThePointUnderTheFocusWhereItWas) {
  PictureViewFrame frame = Wide();
  // The picture's point at (50, 0) dp from the centre: 3/4 across, half down.
  frame.ZoomAt(50, 0, 2.0);
  const Rect shown = frame.Shown();
  EXPECT_DOUBLE_EQ(shown.width, 400.0);
  EXPECT_DOUBLE_EQ((50 - shown.x) / shown.width, 0.75);
  EXPECT_DOUBLE_EQ((0 - shown.y) / shown.height, 0.5);
  EXPECT_TRUE(frame.Zoomed());
}

TEST(PictureViewFrameTest, ZoomStaysBetweenTheFitAndTheMost) {
  PictureViewFrame frame = Wide();
  frame.ZoomAt(0, 0, 0.5);
  EXPECT_DOUBLE_EQ(frame.zoom(), 1.0) << "never smaller than the whole picture";
  frame.ZoomAt(0, 0, 1000.0);
  EXPECT_DOUBLE_EQ(frame.zoom(), frame.MaxZoom());
  // At most two screen pixels to a picture pixel, and never less than kMinMaxZoom: fitted, a pixel is 0.5 dp = 1 px.
  EXPECT_DOUBLE_EQ(frame.MaxZoom(), PictureViewFrame::kMinMaxZoom);
  PictureViewFrame small(40, 20);
  small.SetViewport(200, 400, 2.0); // fitted at 5 dp = 10 px a pixel already
  EXPECT_DOUBLE_EQ(small.MaxZoom(), PictureViewFrame::kMinMaxZoom);
  PictureViewFrame huge(4000, 2000);
  huge.SetViewport(200, 400, 1.0); // 0.05 dp a pixel: 40x to reach two pixels a pixel
  EXPECT_DOUBLE_EQ(huge.MaxZoom(), 40.0);
}

TEST(PictureViewFrameTest, PanStopsAtTheEdgesAndAFittingAxisStaysCentred) {
  PictureViewFrame frame = Wide();
  frame.Pan(30, 30);
  EXPECT_DOUBLE_EQ(frame.Shown().x, -100.0) << "fits the width: no room";
  EXPECT_DOUBLE_EQ(frame.Shown().y, -50.0);
  frame.ZoomAt(0, 0, 3.0); // 600 x 300 dp in 200 x 400: 200 dp of room each side across, none down
  frame.Pan(1000, 1000);
  EXPECT_DOUBLE_EQ(frame.Shown().x, -100.0) << "the left edge at the viewport's left edge";
  EXPECT_DOUBLE_EQ(frame.Shown().y, -150.0) << "still centred down";
  frame.Pan(-5000, 0);
  EXPECT_DOUBLE_EQ(frame.Shown().x + frame.Shown().width, 100.0) << "the right edge at the viewport's right edge";
}

TEST(PictureViewFrameTest, ADoubleTapZoomsInAboutTheTapAndThenBackToTheFit) {
  PictureViewFrame frame = Wide();
  frame.DoubleTap(40, 10);
  EXPECT_DOUBLE_EQ(frame.zoom(), PictureViewFrame::kDoubleTapZoom);
  const Rect in = frame.Shown();
  EXPECT_NEAR((40 - in.x) / in.width, (40 + 100) / 200.0, 1e-12) << "the tapped point stays under the finger";
  frame.DoubleTap(-80, 0);
  EXPECT_DOUBLE_EQ(frame.zoom(), 1.0);
  EXPECT_DOUBLE_EQ(frame.Shown().x, -100.0);
}

TEST(PictureViewFrameTest, ANewViewportKeepsTheZoomAndClampsThePan) {
  PictureViewFrame frame = Wide();
  frame.ZoomAt(0, 0, 3.0);
  frame.Pan(1000, 0);
  ASSERT_DOUBLE_EQ(frame.Shown().x, -100.0); // 200 dp right: the left edge at the viewport's left edge
  frame.SetViewport(100, 400, 2.0);          // narrower: fitted 100 x 50, zoomed 300 x 150, 100 dp of room each side
  EXPECT_DOUBLE_EQ(frame.zoom(), 3.0);
  EXPECT_DOUBLE_EQ(frame.Shown().width, 300.0);
  EXPECT_DOUBLE_EQ(frame.Shown().x, -50.0) << "the pan clamped: the left edge at the new viewport's left edge";
}

TEST(PictureViewFrameTest, BrokenNumbersAndEmptySizesAreIgnored) {
  PictureViewFrame frame = Wide();
  const double nan = std::numeric_limits<double>::quiet_NaN();
  frame.Pan(nan, 1);
  frame.ZoomAt(0, 0, nan);
  frame.ZoomAt(0, 0, -2);
  EXPECT_DOUBLE_EQ(frame.zoom(), 1.0);
  EXPECT_DOUBLE_EQ(frame.Shown().x, -100.0);
  PictureViewFrame none(0, 0);
  none.SetViewport(0, 0, 0);
  none.ZoomAt(0, 0, 2.0);
  EXPECT_TRUE(std::isfinite(none.Shown().x));
  EXPECT_GE(none.zoom(), 1.0);
}

TEST(PictureViewFrameTest, AHeldPinchGoesBelowTheFitAtHalfTheFingersAndComesBackTheSameWay) {
  PictureViewFrame frame = Wide();
  frame.ZoomAt(0, 0, 0.64, true);
  EXPECT_NEAR(frame.zoom(), 0.8, 1e-12) << "half the fingers' step, in the log: sqrt(0.64)";
  EXPECT_TRUE(frame.Loose());
  EXPECT_DOUBLE_EQ(frame.Shown().width, 160.0) << "drawn smaller, centred";
  EXPECT_DOUBLE_EQ(frame.Shown().x, -80.0);
  frame.ZoomAt(0, 0, 1.0 / 0.64, true);
  EXPECT_NEAR(frame.zoom(), 1.0, 1e-12) << "the fingers back where they started: the fit";
  frame.ZoomAt(0, 0, 0.001, true);
  EXPECT_DOUBLE_EQ(frame.zoom(), PictureViewFrame::kLeastHeldZoom);
  frame.SetViewport(200, 400, 2.0);
  EXPECT_DOUBLE_EQ(frame.zoom(), PictureViewFrame::kLeastHeldZoom) << "a layout pass keeps the hold";
  // Across the fit in one step: the part below counts half.
  PictureViewFrame across = Wide();
  across.ZoomAt(0, 0, 2.0, true);
  across.ZoomAt(0, 0, 0.125, true); // 2 -> 1 at full rate, then 1/4 at half: 1/2
  EXPECT_NEAR(across.zoom(), 0.5, 1e-12);
}

TEST(PictureViewFrameTest, AHeldDragAtTheFitPullsUpOrDownAndFarEnoughCloses) {
  PictureViewFrame frame = Wide();
  frame.Pan(30, 40, true);
  EXPECT_DOUBLE_EQ(frame.Shown().x, -100.0) << "sideways it stays centred";
  EXPECT_DOUBLE_EQ(frame.Shown().y, -10.0) << "down it follows the finger";
  EXPECT_DOUBLE_EQ(frame.pull(), 40.0);
  EXPECT_FALSE(frame.PullCloses());
  frame.Pan(0, -40 - PictureViewFrame::kPullClosesDp, true);
  EXPECT_TRUE(frame.PullCloses()) << "up closes too";
  frame.Fit();
  EXPECT_FALSE(frame.Loose());
  // Zoomed in, a held drag pans (no pull), and a pull that was there never closes while zoomed.
  frame.ZoomAt(0, 0, 3.0);
  frame.Pan(0, 500, true);
  EXPECT_DOUBLE_EQ(frame.pull(), 0.0);
  EXPECT_FALSE(frame.PullCloses());
  // Not held: the old pan, centred at the fit.
  PictureViewFrame plain = Wide();
  plain.Pan(0, 500);
  EXPECT_DOUBLE_EQ(plain.Shown().y, -50.0);
}

TEST(PictureViewFrameTest, SettleSpringsBackToTheFitAndStops) {
  PictureViewFrame frame = Wide();
  frame.ZoomAt(0, 0, 0.25, true);
  frame.Pan(0, 60, true);
  ASSERT_TRUE(frame.Loose());
  const double first = frame.zoom();
  EXPECT_TRUE(frame.Settle(1.0 / 60.0));
  EXPECT_GT(frame.zoom(), first) << "on its way back";
  EXPECT_LT(frame.pull(), 60.0);
  int frames = 1;
  while (frame.Settle(1.0 / 60.0) && frames < 1000) {
    ++frames;
  }
  EXPECT_LT(frames, 60) << "within a second";
  EXPECT_DOUBLE_EQ(frame.zoom(), 1.0);
  EXPECT_DOUBLE_EQ(frame.pull(), 0.0);
  EXPECT_DOUBLE_EQ(frame.Shown().y, -50.0);
  EXPECT_FALSE(frame.Settle(1.0 / 60.0)) << "nothing left to do";
}

} // namespace
} // namespace pp::dude::view
