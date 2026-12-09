#include "foundation/platform/ui/CloseRequestPolicy.h"

#include <gtest/gtest.h>

namespace pbr {
namespace {

constexpr bool kDesktop = true;
constexpr bool kMobile = false;
constexpr bool kMac = true;
constexpr bool kNotMac = false;

TEST(CloseRequestPolicyTest, MacTitlebarButtonAndCloseRequestHideTheWindow) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::TitlebarButton), CloseAction::Hide);
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::SystemCloseRequest), CloseAction::Hide);
}

TEST(CloseRequestPolicyTest, MacQuitCommandStillQuits) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::QuitCommand), CloseAction::Quit);
}

TEST(CloseRequestPolicyTest, WindowsAndLinuxTitlebarButtonMinimizes) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton), CloseAction::Minimize);
}

TEST(CloseRequestPolicyTest, WindowsAndLinuxAltF4AndQuitCommandQuit) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::SystemCloseRequest), CloseAction::Quit);
  EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::QuitCommand), CloseAction::Quit);
}

TEST(CloseRequestPolicyTest, PhonesAlwaysQuit) {
  for (const CloseSource source :
       {CloseSource::TitlebarButton, CloseSource::SystemCloseRequest, CloseSource::QuitCommand}) {
    EXPECT_EQ(DecideCloseAction(kMobile, kNotMac, source), CloseAction::Quit);
  }
}

} // namespace
} // namespace pbr
