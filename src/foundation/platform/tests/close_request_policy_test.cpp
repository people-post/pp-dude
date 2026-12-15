#include "foundation/platform/ui/CloseRequestPolicy.h"

#include <gtest/gtest.h>

namespace pbr {
namespace {

constexpr bool kDesktop = true;
constexpr bool kMobile = false;
constexpr bool kMac = true;
constexpr bool kNotMac = false;
constexpr bool kNoCall = false;
constexpr bool kCall = true;

TEST(CloseRequestPolicyTest, MacTitlebarButtonAndCloseRequestHideTheWindow) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::TitlebarButton, kNoCall), CloseAction::Hide);
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::SystemCloseRequest, kNoCall), CloseAction::Hide);
}

TEST(CloseRequestPolicyTest, MacDuringACallMinimizesInsteadOfHiding) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::TitlebarButton, kCall), CloseAction::Minimize);
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::SystemCloseRequest, kCall), CloseAction::Minimize);
}

TEST(CloseRequestPolicyTest, MacQuitCommandStillQuitsWithOrWithoutACall) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::QuitCommand, kNoCall), CloseAction::Quit);
  EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::QuitCommand, kCall), CloseAction::Quit);
}

TEST(CloseRequestPolicyTest, WindowsAndLinuxTitlebarButtonMinimizesWithOrWithoutACall) {
  EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton, kNoCall), CloseAction::Minimize);
  EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton, kCall), CloseAction::Minimize);
}

TEST(CloseRequestPolicyTest, WindowsAndLinuxAltF4AndQuitCommandQuitWithOrWithoutACall) {
  for (const bool call : {kNoCall, kCall}) {
    EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::SystemCloseRequest, call), CloseAction::Quit);
    EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::QuitCommand, call), CloseAction::Quit);
  }
}

TEST(CloseRequestPolicyTest, PhonesAlwaysQuit) {
  for (const CloseSource source :
       {CloseSource::TitlebarButton, CloseSource::SystemCloseRequest, CloseSource::QuitCommand}) {
    for (const bool call : {kNoCall, kCall}) {
      EXPECT_EQ(DecideCloseAction(kMobile, kNotMac, source, call), CloseAction::Quit);
    }
  }
}

TEST(CloseRequestPolicyTest, NoticeShownOnlyWhereTheTitlebarButtonMinimizesAndNotYetDismissed) {
  constexpr bool kShow = false;
  constexpr bool kDismissed = true;
  for (const bool call : {kNoCall, kCall}) {
    EXPECT_TRUE(ShouldShowCloseNotice(kDesktop, kNotMac, CloseSource::TitlebarButton, call, kShow));
    EXPECT_FALSE(ShouldShowCloseNotice(kDesktop, kNotMac, CloseSource::TitlebarButton, call, kDismissed));
    // Alt+F4 and a quit command quit: nothing is running on afterwards to explain.
    EXPECT_FALSE(ShouldShowCloseNotice(kDesktop, kNotMac, CloseSource::SystemCloseRequest, call, kShow));
    EXPECT_FALSE(ShouldShowCloseNotice(kDesktop, kNotMac, CloseSource::QuitCommand, call, kShow));
    // macOS: hides to the Dock (or minimizes during a call), as before; no notice.
    EXPECT_FALSE(ShouldShowCloseNotice(kDesktop, kMac, CloseSource::TitlebarButton, call, kShow));
    EXPECT_FALSE(ShouldShowCloseNotice(kMobile, kNotMac, CloseSource::TitlebarButton, call, kShow));
  }
}

TEST(CloseRequestPolicyTest, NoticeSettingAppliesToWindowsAndLinuxDesktopOnly) {
  EXPECT_TRUE(CloseNoticeApplies(kDesktop, kNotMac));
  EXPECT_FALSE(CloseNoticeApplies(kDesktop, kMac));
  EXPECT_FALSE(CloseNoticeApplies(kMobile, kNotMac));
}

} // namespace
} // namespace pbr
