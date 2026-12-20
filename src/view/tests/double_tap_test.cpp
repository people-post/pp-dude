// Double taps on a touch surface (projects/in-app-reader ir3, the picture viewer): two quick, short, still taps close
// together; anything else is not one.
#include "view/touch/DoubleTap.h"
#include "view/touch/SurfaceTouch.h"

#include <gtest/gtest.h>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

using K = FingerEventKind;

// One finger down at `t` and up at `t + held`, at (x, y); true when the up ended a double tap.
bool Tap(DoubleTap& d, const int64_t id, const double x, const double y, const uint64_t t, const uint64_t held = 80,
         DoubleTap::Point* at = nullptr) {
  EXPECT_FALSE(d.OnEvent(K::Down, id, x, y, t, at));
  return d.OnEvent(K::Up, id, x, y, t + held, at);
}

TEST(DoubleTapTest, TwoQuickTapsCloseTogetherAreADoubleTapWhereTheSecondWent) {
  DoubleTap d;
  DoubleTap::Point at;
  EXPECT_FALSE(Tap(d, 1, 10, 10, 1000));
  EXPECT_TRUE(Tap(d, 2, 20, 14, 1200, 80, &at));
  EXPECT_DOUBLE_EQ(at.x, 20);
  EXPECT_DOUBLE_EQ(at.y, 14);
  EXPECT_FALSE(Tap(d, 3, 20, 14, 1400)) << "a third tap starts afresh";
  EXPECT_TRUE(Tap(d, 4, 20, 14, 1600));
}

TEST(DoubleTapTest, TooSlowTooFarTooLongOrMovedIsNotOne) {
  DoubleTap d;
  EXPECT_FALSE(Tap(d, 1, 0, 0, 1000));
  EXPECT_FALSE(Tap(d, 2, 0, 0, 1000 + 80 + DoubleTap::kGapMs + 1)) << "the gap";
  EXPECT_FALSE(Tap(d, 3, 0, 0, 5000));
  EXPECT_FALSE(Tap(d, 4, DoubleTap::kDoubleTapSlopDp + 1, 0, 5150)) << "too far from the first";
  d.Reset();
  EXPECT_FALSE(Tap(d, 5, 0, 0, 9000));
  EXPECT_FALSE(Tap(d, 6, 0, 0, 9150, DoubleTap::kTapMaxMs + 1)) << "held: a long press";
  d.Reset();
  EXPECT_FALSE(Tap(d, 7, 0, 0, 12000));
  EXPECT_FALSE(d.OnEvent(K::Down, 8, 0, 0, 12150, nullptr));
  EXPECT_FALSE(d.OnEvent(K::Move, 8, DoubleTap::kTapSlopDp, 0, 12180, nullptr));
  EXPECT_FALSE(d.OnEvent(K::Up, 8, DoubleTap::kTapSlopDp, 0, 12200, nullptr)) << "a drag";
}

TEST(DoubleTapTest, ASecondFingerOrACancelForgetsTheTap) {
  DoubleTap d;
  EXPECT_FALSE(Tap(d, 1, 0, 0, 1000));
  EXPECT_FALSE(d.OnEvent(K::Down, 2, 0, 0, 1150, nullptr));
  EXPECT_FALSE(d.OnEvent(K::Down, 3, 50, 0, 1160, nullptr)) << "a pinch starts";
  EXPECT_FALSE(d.OnEvent(K::Up, 3, 50, 0, 1170, nullptr));
  EXPECT_FALSE(d.OnEvent(K::Up, 2, 0, 0, 1180, nullptr));
  EXPECT_FALSE(Tap(d, 4, 0, 0, 1300)) << "the pinch was not a first tap";
  EXPECT_FALSE(d.OnEvent(K::Cancel, 9, 0, 0, 1400, nullptr));
  EXPECT_FALSE(Tap(d, 5, 0, 0, 1450)) << "cancelled: this is a first tap again";
}

// The surface's routing is unchanged; double taps are looked for only when the page turns them on.
TEST(DoubleTapTest, ASurfaceReportsDoubleTapsOnlyWhenTurnedOnRelativeToItsCentre) {
  TouchSpace space; // a 1000 x 1000 px window at 1 px a dp, the surface its whole area
  space.window_w_px = 1000.0f;
  space.window_h_px = 1000.0f;
  space.box_w = 1000.0f;
  space.box_h = 1000.0f;
  const auto taps = [&space](SurfaceTouch& touch) {
    for (const uint64_t t : {uint64_t{1000}, uint64_t{1200}}) {
      EXPECT_TRUE(touch.OnFinger(K::Down, static_cast<int64_t>(t), 0.6f, 0.5f, t, space));
      EXPECT_TRUE(touch.OnFinger(K::Up, static_cast<int64_t>(t), 0.6f, 0.5f, t + 50, space));
    }
  };
  SurfaceTouch off;
  taps(off);
  EXPECT_FALSE(off.TakeDoubleTap().has_value());
  SurfaceTouch on;
  on.SetDoubleTaps(true);
  taps(on);
  const std::optional<DoubleTap::Point> at = on.TakeDoubleTap();
  ASSERT_TRUE(at.has_value());
  EXPECT_NEAR(at->x, 100.0, 1e-3);
  EXPECT_NEAR(at->y, 0.0, 1e-3);
  EXPECT_FALSE(on.TakeDoubleTap().has_value()) << "taken once";
}

} // namespace
} // namespace pp::dude::view
