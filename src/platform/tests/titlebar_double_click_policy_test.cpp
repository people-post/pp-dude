#include "platform/ui/TitlebarDoubleClickPolicy.h"

#include <gtest/gtest.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

TEST(TitlebarDoubleClickPolicyTest, DoublePressOnDragAreaToggles) {
  EXPECT_EQ(DecideTitlebarDoubleClick(true, true, true, true), TitlebarAction::ToggleMaximize);
}

TEST(TitlebarDoubleClickPolicyTest, SinglePressLeavesTheDragAlone) {
  EXPECT_EQ(DecideTitlebarDoubleClick(true, true, true, false), TitlebarAction::None);
}

TEST(TitlebarDoubleClickPolicyTest, OffTheDragAreaOrOtherButtonOrMobileDoesNothing) {
  EXPECT_EQ(DecideTitlebarDoubleClick(true, true, false, true), TitlebarAction::None);
  EXPECT_EQ(DecideTitlebarDoubleClick(true, false, true, true), TitlebarAction::None);
  EXPECT_EQ(DecideTitlebarDoubleClick(false, true, true, true), TitlebarAction::None);
}

TEST(DragPressTrackerTest, SamePressDeliveredTwiceIsNotADouble) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  EXPECT_TRUE(t.Press(1000 + DragPressTracker::kMinGapMs, 100.f, 10.f));
}

TEST(DragPressTrackerTest, FirstPressIsNeverDouble) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
}

TEST(DragPressTrackerTest, SecondPressWithinIntervalAndRadiusIsDouble) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  EXPECT_TRUE(t.Press(1000 + DragPressTracker::kIntervalMs, 104.f, 12.f));
}

TEST(DragPressTrackerTest, SlowSecondPressStartsANewSequence) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  EXPECT_FALSE(t.Press(1000 + DragPressTracker::kIntervalMs + 1, 100.f, 10.f));
  EXPECT_TRUE(t.Press(1200 + DragPressTracker::kIntervalMs, 100.f, 10.f));
}

TEST(DragPressTrackerTest, DistantSecondPressIsNotDouble) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  EXPECT_FALSE(t.Press(1100, 140.f, 10.f));
}

TEST(DragPressTrackerTest, ThirdPressAfterADoubleStartsAnew) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  EXPECT_TRUE(t.Press(1100, 100.f, 10.f));
  EXPECT_FALSE(t.Press(1200, 100.f, 10.f));
  EXPECT_TRUE(t.Press(1300, 100.f, 10.f));
}

TEST(DragPressTrackerTest, ResetForgetsThePreviousPress) {
  DragPressTracker t;
  EXPECT_FALSE(t.Press(1000, 100.f, 10.f));
  t.Reset();
  EXPECT_FALSE(t.Press(1100, 100.f, 10.f));
}

} // namespace
} // namespace pp::dude::platform
