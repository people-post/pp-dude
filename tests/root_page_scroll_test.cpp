// The phone's root pages (Home's minimal page, Chats, Me: the `root-scroll` scroller), a chat's transcript and the
// pushed pages (the `nav-bar-scroll` scroller: a file read in the app, a settings page) move under a finger and spring
// back even when everything on them fits, as Me does on a phone where its list is a little taller than the screen. Real stylesheets
// and the pages' own markup at a phone's size, a finger driven through the context; a wheel never moves a page that
// fits, and the desktop keeps plain overflow.
#include "view/shell/ShellDrawerOpenGesture.h"

#include <ui/core/Core.h>
#include <ui/base/SystemInterface.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/ElementScroll.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i& dimensions, const ui::String&) override {
    dimensions = {24, 24};
    return 2;
  }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

/** A clock the test moves, so a release's spring-back can run to its end. */
class StepClock : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return now; }
  double now = 0.0;
};

/** The asset with its CRs dropped: a Windows checkout has CRLF line ends (core.autocrlf), and `Part` matches "\n". */
std::string Asset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  std::erase(text, '\r');
  return text;
}

/** The part of a view from `begin` up to (not including) `end`, its bindings dropped. */
std::string Part(const std::string& view, const std::string& begin, const std::string& end) {
  const std::string rml = Asset("views/" + view);
  const size_t from = rml.find(begin);
  const size_t to = rml.find(end, from);
  EXPECT_NE(from, std::string::npos) << view << ": " << begin;
  EXPECT_NE(to, std::string::npos) << view << ": " << end;
  std::string part = rml.substr(from, to - from);
  part = std::regex_replace(part, std::regex(R"(<!--[\s\S]*?-->)"), "");
  part = std::regex_replace(part, std::regex(R"(\{\{[^}]*\}\})"), "Words");
  return std::regex_replace(part, std::regex(R"(\sdata-[a-z0-9-]+="[^"]*")"), "");
}

struct RootPage {
  const char* name;
  const char* scroller_class;
  std::string rml; // the page inside its panel
};

/** The phone's Home: its minimal page (the only one phones show), with the classes its bindings give it there, and
 *  `filler` after the chips. */
std::string HomePage(const std::string& filler) {
  std::string landing = Part("home.rml", "<div class=\"home-landing\"", "\n</div>\n");
  const std::string plain = "class=\"home-landing\"";
  landing.replace(landing.find(plain), plain.size(), "class=\"home-landing home-landing--minimal root-scroll\"");
  landing.insert(landing.rfind("</div>"), filler);
  return "<div class=\"home-panel\">" + landing + "</div>";
}

// Each page's top (its title, and Me's profile card), `filler`, then the spacer that clears the tab bar. With no filler
// the page fits.
std::vector<RootPage> Pages(const std::string& filler = "") {
  return {
      {"Chats", "sidebar-sessions",
       "<div class=\"sidebar-panel\">" +
           Part("sidebar.rml", "<div id=\"sidebar-sessions\"", "<div class=\"chat-search\">") + filler +
           "<div class=\"tab-bar-clear\"></div></div></div>"},
      {"Home", "home-landing", HomePage(filler)},
      {"Me", "settings-list-view",
       "<div class=\"settings-panel stack\">" +
           Part("settings.rml", "<div class=\"settings-list-view root-scroll\"", "<div class=\"group-card\">") +
           "</div>" + filler + "<div class=\"tab-bar-clear\"></div></div></div>"},
      // A chat pushed over Chats: its transcript in the phone's chat overlay (ShellLayoutRml), a few messages or many.
      {"Chat", "messages",
       "<div class=\"shell-chat-overlay\"><div class=\"shell-pane-body\"><div class=\"chat-panel stack\">"
       "<div class=\"chat-messages-wrap\"><div id=\"chat-messages\" class=\"messages\">"
       "<div class=\"message-row\"><p>Words</p></div>" +
           filler + "</div></div></div></div></div>"},
      // Pushed pages: a file read in the app (one line of text, or a long file) and a settings page.
      {"Document", "document-page",
       "<div class=\"document-page nav-bar-scroll\"><p class=\"document-block\">Words</p>" + filler + "</div>"},
      {"Settings page", "settings-detail-body",
       "<div style=\"display: flex; flex-direction: column; height: 100%;\">"
       "<div class=\"settings-detail-body nav-bar-scroll stack\">"
       "<div class=\"settings-section stack\"><p>Words</p></div>" +
           filler + "</div></div>"},
  };
}

/** Rows enough to overflow any phone, as on a long Chats list or a Me page a little taller than the screen. */
const std::string kLongFiller = "<div style=\"height: 2000dp; flex: none;\"></div>";

constexpr const char* kContext = "root-page-scroll-test";
constexpr int kWidth = 390;
constexpr int kHeight = 844;

class RootPageScrollTest : public testing::Test {
protected:
  void TearDown() override { Unload(); }

  /** `page` in the phone's (compact) layer or the desktop's (wide) body, filling the window. */
  ui::Element* Load(const RootPage& page, const bool compact) {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    EXPECT_TRUE(initialized);
    for (const char* face : {"fonts/LatoLatin-Regular.ttf", "fonts/Inter-Regular.ttf", "fonts/Inter-Bold.ttf"}) {
      EXPECT_TRUE(ui::LoadFontFace((std::filesystem::path(PP_BROWSER_ASSETS_DIR) / face).string()));
    }
    context = ui::CreateContext(kContext, {kWidth, kHeight});
    EXPECT_NE(context, nullptr);
    if (!context) {
      return nullptr;
    }
    context->ActivateTheme("light", true);
    const std::string layer = compact ? "shell-layer-compact" : "shell-body--rail";
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0;\"><div class=\"" + layer +
                            "\" style=\"position: absolute; top: 0; left: 0; width: " + std::to_string(kWidth) +
                            "dp; height: " + std::to_string(kHeight) + "dp;\">" + page.rml + "</div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    EXPECT_NE(document, nullptr);
    if (!document) {
      return nullptr;
    }
    document->Show();
    Settle();
    ui::ElementList found;
    document->GetElementsByClassName(found, page.scroller_class);
    return found.empty() ? nullptr : found.front();
  }

  void Unload() {
    if (context) {
      ui::RemoveContext(kContext);
      context = nullptr;
    }
    if (initialized) {
      ui::Shutdown();
      initialized = false;
    }
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
  }

  void Settle() {
    for (int frame = 0; frame < 240; ++frame) {
      clock.now += 1.0 / 60.0;
      context->Update();
    }
  }

  /** A finger from `start` (the middle of the page), `by` in 8 steps, still on the glass at the end. */
  void Drag(const ui::Vector2f by, const ui::Vector2f start = ui::Vector2f(kWidth / 2.f, kHeight / 2.f)) {
    held = {ui::Touch{1, start}};
    context->ProcessTouchStart(held, 0);
    for (int step = 1; step <= 8; ++step) {
      clock.now += 1.0 / 60.0;
      held.front().position = start + by * (static_cast<float>(step) / 8.f);
      context->ProcessTouchMove(held, 0);
      context->Update();
    }
  }
  void PullDown(const float distance_dp) { Drag(ui::Vector2f(0.f, distance_dp)); }

  void Release() {
    context->ProcessTouchEnd(held, 0);
    Settle();
  }

  NullRender renderer;
  StepClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::TouchList held;
};

// Pulled down from the top, a page that fits moves exactly as a page that overflows does: the finger drags it with the
// rubber band's resistance, and on release it springs back to where a long page comes to rest.
TEST_F(RootPageScrollTest, APageThatFitsFollowsTheFingerAndSpringsBackLikeALongOne) {
  const std::vector<RootPage> short_pages = Pages();
  const std::vector<RootPage> long_pages = Pages(kLongFiller);
  for (size_t i = 0; i < short_pages.size(); ++i) {
    SCOPED_TRACE(short_pages[i].name);
    float pulled[2] = {0.f, 0.f};
    float settled[2] = {0.f, 0.f};
    for (const bool fits : {true, false}) {
      ui::Element* scroller = Load(fits ? short_pages[i] : long_pages[i], /*compact=*/true);
      ASSERT_NE(scroller, nullptr);
      ASSERT_EQ(scroller->Scroll().GetScrollHeight() <= scroller->GetClientHeight(), fits) << "the premise";
      EXPECT_EQ(scroller->GetComputedValues().overflow_y(), ui::Style::Overflow::Scroll);
      EXPECT_FLOAT_EQ(scroller->GetClientWidth(), static_cast<float>(kWidth)) << "no width kept for a scrollbar";
      PullDown(120.f);
      pulled[fits] = scroller->Scroll().GetScrollTop();
      Release();
      settled[fits] = scroller->Scroll().GetScrollTop();
      Unload();
    }
    EXPECT_LT(pulled[1], -20.f) << "the page moves down with the finger";
    EXPECT_GT(pulled[1], -120.f) << "by less than the finger: it resists";
    EXPECT_FLOAT_EQ(pulled[1], pulled[0]) << "as far as a long page";
    EXPECT_GT(settled[1], -12.f) << "and springs back to the top";
    EXPECT_LE(settled[1], 0.f);
    EXPECT_FLOAT_EQ(settled[1], settled[0]) << "where a long page comes to rest";
  }
}

// Home's binding makes its minimal page the scroller (the test above sets the class as the binding does).
TEST(RootPageScrollSourceTest, TheMinimalHomeIsTheRootScroller) {
  const std::string rml = Asset("views/home.rml");
  const size_t landing = rml.find("id=\"home-landing\"");
  ASSERT_NE(landing, std::string::npos);
  const size_t tag_end = rml.find('>', landing);
  const std::string tag = rml.substr(landing, tag_end - landing);
  EXPECT_NE(tag.find("data-class-home-landing--minimal=\"!home_show_dynamic\""), std::string::npos);
  EXPECT_NE(tag.find("data-class-root-scroll=\"!home_show_dynamic\""), std::string::npos);
}

// Home's page scrolls up and down, and a drag to the right across it still opens the AI drawer (ShellDrawerOpenGesture,
// as ShellHost attaches it to #home-landing): each takes its own direction and leaves the other alone.
TEST_F(RootPageScrollTest, OnHomeASidewaysDragStillOpensTheDrawerAndAPullDoesNot) {
  const RootPage home = Pages()[1];
  ASSERT_STREQ(home.name, "Home");
  for (const bool sideways : {true, false}) {
    SCOPED_TRACE(sideways ? "sideways" : "down");
    ui::Element* landing = Load(home, /*compact=*/true);
    ASSERT_NE(landing, nullptr);
    int opened = 0;
    pp::dude::view::ShellDrawerOpenGesture gesture;
    gesture.Attach(landing, context, {}, [] { return true; }, [&opened] { ++opened; });
    // From the open space above the logo: the gesture leaves the field and the chips alone.
    const ui::Vector2f start(40.f, 120.f);
    Drag(sideways ? ui::Vector2f(120.f, 0.f) : ui::Vector2f(0.f, 120.f), start);
    const float top = landing->Scroll().GetScrollTop();
    Release();
    gesture.Detach();
    if (sideways) {
      EXPECT_EQ(opened, 1) << "the drawer opens";
      EXPECT_FLOAT_EQ(top, 0.f) << "the page did not move";
    } else {
      EXPECT_EQ(opened, 0) << "a pull is the page's";
      EXPECT_LT(top, -20.f) << "which follows it";
    }
    EXPECT_GT(landing->Scroll().GetScrollTop(), -12.f) << "back at the top, as every root page comes to rest";
    EXPECT_LE(landing->Scroll().GetScrollTop(), 0.f);
    Unload();
  }
}

TEST_F(RootPageScrollTest, AWheelDoesNotMoveAPageThatFits) {
  for (const RootPage& page : Pages()) {
    SCOPED_TRACE(page.name);
    ui::Element* scroller = Load(page, /*compact=*/true);
    ASSERT_NE(scroller, nullptr);
    context->ProcessMouseMove(kWidth / 2, kHeight / 2, 0);
    for (const float delta : {3.f, -3.f, 3.f}) {
      context->ProcessMouseWheel(ui::Vector2f(0.f, delta), 0);
      Settle();
      EXPECT_FLOAT_EQ(scroller->Scroll().GetScrollTop(), 0.f) << delta;
    }
    Unload();
  }
}

// The desktop lays the same page out without the phone's layer: it scrolls only when it overflows.
TEST_F(RootPageScrollTest, TheDesktopKeepsPlainOverflow) {
  ui::Element* chats = Load(Pages().front(), /*compact=*/false);
  ASSERT_NE(chats, nullptr);
  EXPECT_EQ(chats->GetComputedValues().overflow_y(), ui::Style::Overflow::Auto);
  EXPECT_EQ(chats->GetComputedValues().overscroll_behavior(), ui::Style::OverscrollBehavior::Auto);
}

} // namespace
} // namespace pbr
