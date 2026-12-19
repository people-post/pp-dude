// A link code full screen: the layer opens and closes through the shell's layer mechanism, a tap / Back / swipe ends it
// and tells the host, the host closing it tells nobody; the view is white with the code and only its 4 digits; the
// shell's edge swipe and the view catalog know it.
#include "view/QrFullController.h"
#include "view/ViewCatalog.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>

namespace pbr {
namespace {

std::string ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

struct Harness {
  QrFullController controller;
  int pushed = 0;
  int closed_layers = 0;
  int begun = 0;
  int ended = 0;
  bool full_screen = false;
  std::string key;
  std::function<void()> cancel;
  ShellChromeSnapshot chrome; // a phone, upright, no call
  Harness() {
    chrome.column_layout = ColumnLayout::Stacked;
    ShellNavigationPorts navigation;
    navigation.push_layer = [this](const PaneSpec& spec) {
      ++pushed;
      full_screen = spec.full_screen;
      key = spec.key;
      return 7;
    };
    navigation.close_layer = [this](int) { ++closed_layers; };
    navigation.snapshot = [this]() { return chrome; };
    controller.BindShellNavigation(navigation);
    FlowCoordinatorPorts flow;
    flow.begin_modal = [this](int, std::function<bool()>, std::function<void()> on_cancel) {
      ++begun;
      cancel = std::move(on_cancel);
    };
    flow.end_modal = [this]() { ++ended; };
    controller.BindFlowCoordinator(flow);
  }
};

TEST(QrFullTest, TheCodeIsAsWideAsTheScreensShortSide) {
  EXPECT_EQ(QrFullController::SideFor(390.f, 844.f), 390);
  EXPECT_EQ(QrFullController::SideFor(320.f, 568.f), 320);
  EXPECT_EQ(QrFullController::SideFor(500.f, 520.f), 448) << "never so tall that the digits under it are cut off";
}

TEST(QrFullTest, OpenPushesOneFullScreenLayerWithBackAsItsCancel) {
  Harness h;
  int closed_by_person = 0;
  h.controller.Open("<rect/>", "0427", [&closed_by_person]() { ++closed_by_person; });
  EXPECT_EQ(h.pushed, 1);
  EXPECT_TRUE(h.full_screen);
  EXPECT_EQ(h.key, "qr_full");
  EXPECT_TRUE(h.controller.IsOpen());
  EXPECT_FALSE(h.controller.Open("<rect/>", "0427"));
  EXPECT_EQ(h.pushed, 1) << "one at a time";
  ASSERT_EQ(h.begun, 1);
  h.cancel(); // the back key or the edge swipe
  EXPECT_FALSE(h.controller.IsOpen());
  EXPECT_EQ(closed_by_person, 1);
}

TEST(QrFullTest, TheHostClosingItTellsNoOneAndClosesTheLayerOnce) {
  Harness h;
  int closed_by_person = 0;
  h.controller.Open("<rect/>", "0427", [&closed_by_person]() { ++closed_by_person; });
  h.controller.Close();
  EXPECT_FALSE(h.controller.IsOpen());
  EXPECT_EQ(h.closed_layers, 1);
  EXPECT_EQ(h.ended, 1);
  EXPECT_EQ(closed_by_person, 0);
  h.controller.Close();
  EXPECT_EQ(h.closed_layers, 1);
}

TEST(QrFullTest, ItOpensOnlyInTheCompactLayoutWithNoCallOnScreen) {
  Harness h;
  h.chrome.column_layout =
      ColumnLayout::Split; // a desktop window, an iPad's wide layout: a framed panel clips the code
  EXPECT_FALSE(h.controller.Open("<rect/>", "0427"));
  EXPECT_EQ(h.pushed, 0);
  h.chrome.column_layout = ColumnLayout::Stacked;
  h.chrome.call_shown = true; // a ring or a call screen: its hang-up and answer controls must stay in view
  EXPECT_FALSE(h.controller.Open("<rect/>", "0427"));
  EXPECT_EQ(h.pushed, 0);
  h.chrome.call_shown = false;
  EXPECT_TRUE(h.controller.Open("<rect/>", "0427"));
  EXPECT_EQ(h.pushed, 1);
}

TEST(QrFullTest, ACallComingUpClosesItAndTellsItsOpener) {
  Harness h;
  int told = 0;
  ASSERT_TRUE(h.controller.Open("<rect/>", "0427", [&told]() { ++told; }, QrFullController::Owner::Gate));
  h.chrome.call_shown = true;
  h.controller.CloseAndNotify(); // Application's call-screen hook
  EXPECT_FALSE(h.controller.IsOpen());
  EXPECT_EQ(h.closed_layers, 1);
  EXPECT_EQ(h.ended, 1);
  EXPECT_EQ(told, 1);
  h.controller.CloseAndNotify();
  EXPECT_EQ(told, 1) << "once";
}

TEST(QrFullTest, ALayerTheWindowNoLongerFitsClosesAtTheNextLayoutSyncAndTellsItsOpener) {
  Harness h;
  int told = 0;
  ASSERT_TRUE(h.controller.Open("<rect/>", "0427", [&told]() { ++told; }, QrFullController::Owner::Settings));
  h.controller.OnShellLayoutSynced();
  EXPECT_TRUE(h.controller.IsOpen()) << "still fits";
  h.chrome.column_layout = ColumnLayout::Split; // the window grew
  h.controller.OnShellLayoutSynced();
  EXPECT_FALSE(h.controller.IsOpen());
  EXPECT_EQ(told, 1);
}

TEST(QrFullTest, EachOpenerClosesOnlyItsOwnLayer) {
  Harness h;
  int gate_told = 0;
  ASSERT_TRUE(h.controller.Open("<rect/>", "0427", [&gate_told]() { ++gate_told; }, QrFullController::Owner::Gate));
  h.controller.Close(QrFullController::Owner::Settings); // Settings resets its page: not the gate's code
  EXPECT_TRUE(h.controller.IsOpen());
  EXPECT_EQ(h.closed_layers, 0);
  h.controller.Close(QrFullController::Owner::Gate);
  EXPECT_FALSE(h.controller.IsOpen());
  EXPECT_EQ(h.closed_layers, 1);
  EXPECT_EQ(gate_told, 0) << "an opener's own close tells nobody";
}

TEST(QrFullTest, AnOpenLayerRefusesASecondOpenerAndSaysSo) {
  Harness h;
  ASSERT_TRUE(h.controller.Open("<rect/>", "0427", {}, QrFullController::Owner::Settings));
  EXPECT_FALSE(h.controller.Open("<rect/>", "1111", {}, QrFullController::Owner::Gate));
}

TEST(QrFullTest, NothingOpensWithoutACode) {
  Harness h;
  EXPECT_FALSE(h.controller.Open("", "0427"));
  EXPECT_EQ(h.pushed, 0);
}

TEST(QrFullTest, TheViewIsWhiteWithTheCodeAndOnlyTheDigitsAndATapCloses) {
  const std::string rml = ReadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/views/qr_full.rml");
  EXPECT_NE(rml.find("data-event-click=\"qr_full_close()\""), std::string::npos);
  EXPECT_NE(rml.find("data-rml=\"qr_full_svg_rml\""), std::string::npos);
  EXPECT_NE(rml.find("{{qr_full_code}}"), std::string::npos);
  EXPECT_EQ(rml.find("<button"), std::string::npos) << "no controls: a tap anywhere closes it";
  EXPECT_EQ(rml.find("<h"), std::string::npos) << "no title";
  const std::string tmpl = ReadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/themes/colors.rcss.tmpl");
  EXPECT_NE(tmpl.find(".qr-full {\n  background-color: {{x-qr-paper}};"), std::string::npos);
}

TEST(QrFullTest, TheViewCatalogAndTheShellsEdgeSwipeKnowIt) {
  EXPECT_FALSE(ViewCatalog::LoadBody("qr_full").empty());
  const std::string shell = ReadFile(std::string(PP_SOURCE_DIR) + "/src/view/shell/ShellHost.cpp");
  EXPECT_NE(shell.find("key == \"qr_full\""), std::string::npos) << "the edge swipe closes it";
  const std::string app = ReadFile(std::string(PP_SOURCE_DIR) + "/src/app/Application.cpp");
  const size_t hook = app.find("call_->BindCallUiShown([this]()");
  ASSERT_NE(hook, std::string::npos);
  EXPECT_NE(app.substr(hook, 600).find("qr_full_->CloseAndNotify()"), std::string::npos)
      << "a call coming up closes the full-screen code";
  const std::string settings =
      ReadFile(std::string(PP_SOURCE_DIR) + "/src/present/settings/SettingsSecurityActions.cpp");
  const size_t clear = settings.find("void SettingsSecurityActions::ClearLinkReply()");
  ASSERT_NE(clear, std::string::npos);
  EXPECT_NE(settings.substr(clear, 300).find("close_qr_full"), std::string::npos) << "closed with its page";
}

} // namespace
} // namespace pbr
