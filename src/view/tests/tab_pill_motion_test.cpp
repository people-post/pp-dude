// The phone tab bar's pill as a function of time (TabPillMotion): it slides to a newly chosen segment from wherever it
// is, and swells and settles when the chosen one is tapped again, whatever the shell rebuilds meanwhile.
#include "view/shell/Motion.h"
#include "view/shell/TabPillMotion.h"

#include <gtest/gtest.h>

namespace pp::dude::view {
namespace {

using Clock = TabPillMotion::Clock;

Clock::time_point At(const double seconds) {
  return Clock::time_point{} + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
}

constexpr float kThird = 1.f / 3.f;

TEST(TabPillMotionTest, TheFirstPlaceIsTakenAtOnce) {
  TabPillMotion motion;
  motion.MoveTo(2 * kThird, At(1.0));
  EXPECT_FLOAT_EQ(motion.At(At(1.0)).left, 2 * kThird);
  EXPECT_FLOAT_EQ(motion.At(At(1.0)).scale, 1.f);
  EXPECT_FALSE(motion.Moving(At(1.0)));
}

TEST(TabPillMotionTest, ANewPlaceIsSlidToAndTheSameOneChangesNothing) {
  TabPillMotion motion;
  motion.MoveTo(2 * kThird, At(0.0)); // Me
  motion.MoveTo(kThird, At(1.0));     // Chats
  EXPECT_FLOAT_EQ(motion.At(At(1.0)).left, 2 * kThird) << "starts where it was";
  EXPECT_TRUE(motion.Moving(At(1.0)));
  const float midway = motion.At(At(1.1)).left;
  EXPECT_LT(midway, 2 * kThird);
  EXPECT_GT(midway, kThird);
  motion.MoveTo(kThird, At(1.1)); // a rebuild on the same segment
  EXPECT_FLOAT_EQ(motion.At(At(1.1)).left, midway) << "goes on as it was";
  const double done = 1.0 + Motion::kTabSlide.seconds;
  EXPECT_FLOAT_EQ(motion.At(At(done)).left, kThird);
  EXPECT_FALSE(motion.Moving(At(done + 0.001)));
}

TEST(TabPillMotionTest, ASwitchMidSlideTurnsFromWhereThePillIs) {
  TabPillMotion motion;
  motion.MoveTo(0.f, At(0.0));
  motion.MoveTo(2 * kThird, At(1.0));
  const float there = motion.At(At(1.1)).left;
  motion.MoveTo(kThird, At(1.1));
  EXPECT_FLOAT_EQ(motion.At(At(1.1)).left, there) << "no jump";
  EXPECT_FLOAT_EQ(motion.At(At(1.1 + Motion::kTabSlide.seconds)).left, kThird);
}

TEST(TabPillMotionTest, APressSwellsLikeAButtonAndSettles) {
  TabPillMotion motion;
  motion.MoveTo(kThird, At(0.0));
  motion.Press(At(1.0));
  EXPECT_FLOAT_EQ(motion.At(At(1.0)).scale, 1.f) << "from rest";
  EXPECT_TRUE(motion.Moving(At(1.0)));
  EXPECT_FLOAT_EQ(motion.At(At(1.0 + Motion::kPress.seconds)).scale, TabPillMotion::kPressScale)
      << "full after a press's swell";
  const float settling = motion.At(At(1.0 + 2 * Motion::kPress.seconds)).scale;
  EXPECT_LT(settling, TabPillMotion::kPressScale);
  EXPECT_GT(settling, 1.f);
  EXPECT_FLOAT_EQ(motion.At(At(1.0 + 3 * Motion::kPress.seconds)).scale, 1.f);
  EXPECT_FALSE(motion.Moving(At(1.0 + 3 * Motion::kPress.seconds + 0.001)));
  EXPECT_FLOAT_EQ(motion.At(At(5.0)).left, kThird) << "a press does not move it";
}

} // namespace
} // namespace pp::dude::view
