#include "platform/ui/CloseRequestPolicy.h"

#include <gtest/gtest.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {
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

constexpr bool kTray = true;
constexpr bool kNoTray = false;

TEST(CloseRequestPolicyTest, WindowsAndLinuxBackgroundHidesIntoTheTrayOrMinimizesWithoutOne) {
  for (const CloseChoice choice : {CloseChoice::Ask, CloseChoice::Background}) {
    EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton, kNoCall, kTray, choice),
              CloseAction::Hide);
    EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton, kNoCall, kNoTray, choice),
              CloseAction::Minimize);
    // A call keeps the window in the taskbar, as on macOS: nothing else on screen can hang up.
    EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton, kCall, kTray, choice),
              CloseAction::Minimize);
  }
}

TEST(CloseRequestPolicyTest, WindowsAndLinuxQuitChoiceQuitsWithOrWithoutATrayOrACall) {
  for (const bool tray : {kTray, kNoTray}) {
    for (const bool call : {kNoCall, kCall}) {
      EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::TitlebarButton, call, tray, CloseChoice::Quit),
                CloseAction::Quit);
    }
  }
}

TEST(CloseRequestPolicyTest, WindowsAndLinuxAltF4AndQuitCommandQuitWhateverWasChosen) {
  for (const CloseChoice choice : {CloseChoice::Ask, CloseChoice::Background, CloseChoice::Quit}) {
    for (const bool tray : {kTray, kNoTray}) {
      EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::SystemCloseRequest, kNoCall, tray, choice),
                CloseAction::Quit);
      EXPECT_EQ(DecideCloseAction(kDesktop, kNotMac, CloseSource::QuitCommand, kNoCall, tray, choice),
                CloseAction::Quit);
    }
  }
}

TEST(CloseRequestPolicyTest, MacAndPhonesIgnoreTheStoredChoiceAndTheTray) {
  for (const CloseChoice choice : {CloseChoice::Ask, CloseChoice::Background, CloseChoice::Quit}) {
    EXPECT_EQ(DecideCloseAction(kDesktop, kMac, CloseSource::TitlebarButton, kNoCall, kTray, choice),
              CloseAction::Hide);
    EXPECT_EQ(DecideCloseAction(kMobile, kNotMac, CloseSource::TitlebarButton, kNoCall, kTray, choice),
              CloseAction::Quit);
  }
}

TEST(CloseRequestPolicyTest, AskedOnlyForTheTitlebarButtonWhereTheChoiceAppliesAndNotYetRemembered) {
  EXPECT_TRUE(ShouldAskCloseChoice(kDesktop, kNotMac, CloseSource::TitlebarButton, CloseChoice::Ask));
  EXPECT_FALSE(ShouldAskCloseChoice(kDesktop, kNotMac, CloseSource::TitlebarButton, CloseChoice::Background));
  EXPECT_FALSE(ShouldAskCloseChoice(kDesktop, kNotMac, CloseSource::TitlebarButton, CloseChoice::Quit));
  // Alt+F4 and a quit command quit: nothing is running on afterwards to ask about.
  EXPECT_FALSE(ShouldAskCloseChoice(kDesktop, kNotMac, CloseSource::SystemCloseRequest, CloseChoice::Ask));
  EXPECT_FALSE(ShouldAskCloseChoice(kDesktop, kNotMac, CloseSource::QuitCommand, CloseChoice::Ask));
  EXPECT_FALSE(ShouldAskCloseChoice(kDesktop, kMac, CloseSource::TitlebarButton, CloseChoice::Ask));
  EXPECT_FALSE(ShouldAskCloseChoice(kMobile, kNotMac, CloseSource::TitlebarButton, CloseChoice::Ask));
}

TEST(CloseRequestPolicyTest, ChoiceAppliesToWindowsAndLinuxDesktopOnly) {
  EXPECT_TRUE(CloseChoiceApplies(kDesktop, kNotMac));
  EXPECT_FALSE(CloseChoiceApplies(kDesktop, kMac));
  EXPECT_FALSE(CloseChoiceApplies(kMobile, kNotMac));
}

TEST(CloseRequestPolicyTest, StoredIdsRoundTripAndUnknownMeansAsk) {
  for (const CloseChoice choice : {CloseChoice::Ask, CloseChoice::Background, CloseChoice::Quit}) {
    EXPECT_EQ(CloseChoiceFromId(CloseChoiceId(choice)), choice);
  }
  EXPECT_EQ(CloseChoiceFromId(""), CloseChoice::Ask);
  EXPECT_EQ(CloseChoiceFromId("minimize"), CloseChoice::Ask);
}

} // namespace
} // namespace pp::dude::platform
