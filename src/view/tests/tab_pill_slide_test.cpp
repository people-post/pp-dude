// The phone tab bar's glass capsule: the pill slides from the segment it showed to the one chosen, although the shell
// rebuilds the bar (and so the pill) on every tab switch.
#include "view/shell/TabPillSlide.h"

#include <gtest/gtest.h>

namespace pp::dude::view {
namespace {

TEST(TabPillSlideTest, TheFirstBarStartsWhereItBelongs) {
  TabPillSlide slide;
  EXPECT_EQ(slide.OnBarDrawn("home"), "");
  EXPECT_FALSE(slide.Waiting());
  EXPECT_EQ(slide.OnFrame(), "");
}

TEST(TabPillSlideTest, ANewSegmentStartsAtTheOldOneAndLetsGoAfterTheHold) {
  TabPillSlide slide;
  slide.OnBarDrawn("home");
  EXPECT_EQ(slide.OnBarDrawn("sessions"), "home");
  EXPECT_TRUE(slide.Waiting());
  for (int frame = 1; frame < TabPillSlide::kHoldFrames; ++frame) {
    EXPECT_EQ(slide.OnFrame(), "") << "still held at frame " << frame;
  }
  EXPECT_EQ(slide.OnFrame(), "home") << "the from class goes once";
  EXPECT_FALSE(slide.Waiting());
  EXPECT_EQ(slide.OnFrame(), "");
}

TEST(TabPillSlideTest, ARebuildOnTheSameSegmentDoesNotSlide) {
  TabPillSlide slide;
  slide.OnBarDrawn("me");
  EXPECT_EQ(slide.OnBarDrawn("me"), "");
  EXPECT_FALSE(slide.Waiting());
}

TEST(TabPillSlideTest, ASwitchDuringASlideStartsFromTheLatestSegment) {
  TabPillSlide slide;
  slide.OnBarDrawn("home");
  slide.OnBarDrawn("sessions");
  EXPECT_EQ(slide.OnBarDrawn("me"), "sessions") << "the bar showed Chats last";
  for (int frame = 1; frame < TabPillSlide::kHoldFrames; ++frame) {
    slide.OnFrame();
  }
  EXPECT_EQ(slide.OnFrame(), "sessions");
}

TEST(TabPillSlideTest, ARebuildOnTheSameSegmentDropsAPendingSlide) {
  TabPillSlide slide;
  slide.OnBarDrawn("home");
  slide.OnBarDrawn("sessions");
  EXPECT_EQ(slide.OnBarDrawn("sessions"), "") << "the new pill is drawn at Chats, where the old one was going";
  EXPECT_FALSE(slide.Waiting());
  EXPECT_EQ(slide.OnFrame(), "");
}

} // namespace
} // namespace pp::dude::view
