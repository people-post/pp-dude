// A link code full screen: the layer opens and closes through the shell's layer mechanism, a tap / Back / swipe ends it
// and tells the host, the host closing it tells nobody; the view is white with the code and only its 4 digits; the
// shell's edge swipe and the view catalog know it.
#include "gui/QrFullController.h"
#include "lib/ui/ViewCatalog.h"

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
  Harness() {
    ShellNavigationPorts navigation;
    navigation.push_layer = [this](const PaneSpec& spec) {
      ++pushed;
      full_screen = spec.full_screen;
      key = spec.key;
      return 7;
    };
    navigation.close_layer = [this](int) { ++closed_layers; };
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
  EXPECT_EQ(QrFullController::SideFor(844.f, 390.f), 390) << "turned sideways";
  EXPECT_EQ(QrFullController::SideFor(320.f, 568.f), 320);
}

TEST(QrFullTest, OpenPushesOneFullScreenLayerWithBackAsItsCancel) {
  Harness h;
  int closed_by_person = 0;
  h.controller.Open("<rect/>", "0427", [&closed_by_person]() { ++closed_by_person; });
  EXPECT_EQ(h.pushed, 1);
  EXPECT_TRUE(h.full_screen);
  EXPECT_EQ(h.key, "qr_full");
  EXPECT_TRUE(h.controller.IsOpen());
  h.controller.Open("<rect/>", "0427");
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

TEST(QrFullTest, NothingOpensWithoutACode) {
  Harness h;
  h.controller.Open("", "0427");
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
  const std::string shell = ReadFile(std::string(PP_SOURCE_DIR) + "/src/gui/shell/ShellHost.cpp");
  EXPECT_NE(shell.find("key == \"qr_full\""), std::string::npos) << "the edge swipe closes it";
  const std::string settings = ReadFile(std::string(PP_SOURCE_DIR) + "/src/gui/SettingsSecurityActions.cpp");
  const size_t clear = settings.find("void SettingsSecurityActions::ClearLinkReply()");
  ASSERT_NE(clear, std::string::npos);
  EXPECT_NE(settings.substr(clear, 300).find("close_qr_full"), std::string::npos) << "closed with its page";
}

} // namespace
} // namespace pbr
