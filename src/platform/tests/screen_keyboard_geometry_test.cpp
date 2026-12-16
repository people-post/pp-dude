#include "platform/ScreenKeyboardGeometry.h"

#include <gtest/gtest.h>

#include <cmath>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

TEST(ScreenKeyboardGeometryTest, IphoneFullScreenDockedKeyboard) {
  // 393x852 window, keyboard 336 tall at the bottom: the same number as the screen-based maths gave.
  EXPECT_EQ(KeyboardInsetInWindow({0, 516, 393, 336}, 393, 852), 336);
}

TEST(ScreenKeyboardGeometryTest, IpadWindowNotTouchingTheScreenBottom) {
  // Window 820 tall inside a 1180 screen, 100 pt above the bottom; the keyboard (screen y 880..1180) reaches
  // 240 pt into it, in window coordinates y 580..880 (clipped to 820).
  EXPECT_EQ(KeyboardInsetInWindow({0, 580, 820, 300}, 820, 820), 240);
}

TEST(ScreenKeyboardGeometryTest, KeyboardBelowTheWindowCoversNothing) {
  EXPECT_EQ(KeyboardInsetInWindow({0, 900, 820, 300}, 820, 820), 0);
}

TEST(ScreenKeyboardGeometryTest, FloatingKeyboardIsLeftAlone) {
  EXPECT_EQ(KeyboardInsetInWindow({200, 300, 320, 260}, 820, 1000), 0);
}

TEST(ScreenKeyboardGeometryTest, ShortcutBarOnlyLiftsByItsHeight) {
  EXPECT_EQ(KeyboardInsetInWindow({0, 962, 820, 38}, 820, 1000), 38);
}

TEST(ScreenKeyboardGeometryTest, KeyboardPartlyOutsideTheWindowIsClipped) {
  // Narrow window beside the keyboard's left edge: still covered at the bottom; and a keyboard taller than the window.
  EXPECT_EQ(KeyboardInsetInWindow({-200, 700, 800, 300}, 500, 1000), 300);
  EXPECT_EQ(KeyboardInsetInWindow({0, -50, 500, 400}, 500, 300), 300);
}

TEST(ScreenKeyboardGeometryTest, HiddenOrEmptyKeyboardIsZero) {
  EXPECT_EQ(KeyboardInsetInWindow({}, 820, 1000), 0);
  EXPECT_EQ(KeyboardInsetInWindow({0, 1000, 820, 0}, 820, 1000), 0);
}

// The heights below (69, 45) are what the earlier code comments said a shortcut bar / suggestion strip measure; they
// are NOT backed by a device log (only the 120 pt threshold is a judgement call). The device run with the
// "soft keyboard" log line (ScreenKeyboard_Ios.mm) is what will settle the real numbers.
TEST(ScreenKeyboardGeometryTest, OnlyALettersKeyboardIsASoftKeyboard) {
  EXPECT_TRUE(IsSoftKeyboardFrameHeight(336)); // iPhone, docked
  EXPECT_TRUE(IsSoftKeyboardFrameHeight(300)); // iPad, docked or floating
  EXPECT_FALSE(IsSoftKeyboardFrameHeight(69)); // assumed: the iPad shortcut bar over a hardware keyboard
  EXPECT_FALSE(IsSoftKeyboardFrameHeight(45)); // assumed: the iPhone suggestion strip over a hardware keyboard
  EXPECT_FALSE(IsSoftKeyboardFrameHeight(0));  // hidden
}

// The frame iOS reports may be positioned mostly off the screen with only a strip visible; only what is on the screen
// counts.
TEST(SoftKeyboardVisibleTest, FullKeyboardOnScreenIsSoft) {
  const KeyboardRect screen{0, 0, 820, 1180};
  EXPECT_DOUBLE_EQ(VisibleKeyboardHeight({0, 880, 820, 300}, screen), 300);
  EXPECT_TRUE(IsSoftKeyboardVisible({0, 880, 820, 300}, screen));
  EXPECT_TRUE(IsSoftKeyboardVisible({0, 516, 393, 336}, {0, 0, 393, 852})); // iPhone, docked
}

TEST(SoftKeyboardVisibleTest, FrameMostlyBelowTheScreenWithAStripVisibleIsNotSoft) {
  const KeyboardRect screen{0, 0, 820, 1180};
  // A 300 tall frame whose top is 55 / 69 pt above the screen's bottom edge: a raw-height rule would say soft.
  EXPECT_DOUBLE_EQ(VisibleKeyboardHeight({0, 1125, 820, 300}, screen), 55);
  EXPECT_FALSE(IsSoftKeyboardVisible({0, 1125, 820, 300}, screen));
  EXPECT_DOUBLE_EQ(VisibleKeyboardHeight({0, 1111, 820, 300}, screen), 69);
  EXPECT_FALSE(IsSoftKeyboardVisible({0, 1111, 820, 300}, screen));
  EXPECT_FALSE(IsSoftKeyboardVisible({0, 1180, 820, 300}, screen)); // entirely below
}

TEST(SoftKeyboardVisibleTest, ZeroOrEmptyFrameIsNotSoft) {
  const KeyboardRect screen{0, 0, 820, 1180};
  EXPECT_DOUBLE_EQ(VisibleKeyboardHeight({}, screen), 0);
  EXPECT_FALSE(IsSoftKeyboardVisible({}, screen));
  EXPECT_FALSE(IsSoftKeyboardVisible({0, 880, 0, 300}, screen));
  EXPECT_FALSE(IsSoftKeyboardVisible({0, 880, 820, 300}, {}));
}

TEST(SoftKeyboardVisibleTest, LandscapeKeyboardIsShorterButStillSoft) {
  const KeyboardRect screen{0, 0, 1180, 820};
  EXPECT_TRUE(IsSoftKeyboardVisible({0, 570, 1180, 250}, screen));
  EXPECT_FALSE(IsSoftKeyboardVisible({0, 770, 1180, 250}, screen)); // 50 visible
}

TEST(SoftKeyboardVisibleTest, FramePartlyOffTheSideStillCountsByItsVisibleHeight) {
  const KeyboardRect screen{0, 0, 820, 1180};
  EXPECT_TRUE(IsSoftKeyboardVisible({-400, 880, 820, 300}, screen));
  EXPECT_TRUE(IsSoftKeyboardVisible({600, 880, 820, 300}, screen));
  EXPECT_FALSE(IsSoftKeyboardVisible({820, 880, 820, 300}, screen)); // wholly beside the screen
  EXPECT_FALSE(IsSoftKeyboardVisible({-820, 880, 820, 300}, screen));
}

TEST(SoftKeyboardVisibleTest, FloatingKeyboardInsideTheScreenIsSoft) {
  EXPECT_TRUE(IsSoftKeyboardVisible({200, 300, 320, 260}, {0, 0, 820, 1180}));
}

} // namespace
} // namespace pp::dude::platform
