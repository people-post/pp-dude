// The phone's root pages (Home's minimal page, Chats, Me: the `root-scroll` scroller), a chat's transcript and the
// pushed pages (the `nav-bar-scroll` scroller: a file read in the app, a settings page, a person's or a group's page)
// move under a finger and spring back even when everything on them fits, as Me does on a phone where its list is a
// little taller than the screen. A pushed page does the same in a tablet's split column: its look and scroll are the
// page's (`shell-page`, ShellLayoutRml), not the phone layer's. Real stylesheets and the pages' own markup, a finger
// driven through the context; a wheel never moves a page that fits, and a pointer keeps plain overflow.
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
#include <utility>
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

size_t Count(const std::string& text, const std::string& part) {
  size_t n = 0;
  for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) {
    ++n;
  }
  return n;
}

struct RootPage {
  const char* name;
  const char* scroller_class;
  std::string rml;     // the page inside its panel
  bool pushed = false; // a pushed page (in a `shell-page` pane in either layout), not a tab's first page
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
      // Pushed pages: a file read in the app (one line of text, or a long file), a settings page, and a person's or a
      // group's page (contact_detail.rml, group_info.rml: the full-width scroller around the page's column).
      {"Document", "document-page",
       "<div class=\"document-page nav-bar-scroll\"><p class=\"document-block\">Words</p>" + filler + "</div>", true},
      {"Settings page", "settings-detail-body",
       "<div style=\"display: flex; flex-direction: column; height: 100%;\">"
       "<div class=\"settings-detail-body nav-bar-scroll stack\">"
       "<div class=\"settings-section stack\"><p>Words</p></div>" +
           filler + "</div></div>",
       true},
      {"Contact page", "contact-detail-scroll",
       "<div class=\"contact-detail-scroll nav-bar-scroll\"><div class=\"contact-detail-panel stack\">"
       "<div class=\"cd-card\"><p>Words</p></div>" +
           filler + "</div></div>",
       true},
      {"Group page", "group-page-scroll",
       "<div class=\"group-page-scroll nav-bar-scroll\"><div class=\"contact-detail-panel\">"
       "<div class=\"cd-card\"><p>Words</p></div>" +
           filler + "</div></div>",
       true},
  };
}

std::vector<RootPage> PushedPages(const std::string& filler = "") {
  std::vector<RootPage> pushed;
  for (RootPage& page : Pages(filler)) {
    if (page.pushed) {
      pushed.push_back(std::move(page));
    }
  }
  return pushed;
}

/** Where a page is laid out: a phone's window, a tablet's split column (touch), a computer's (pointer). */
enum class Frame { Phone, TabletSplit, Computer };

/** Rows enough to overflow any phone, as on a long Chats list or a Me page a little taller than the screen. */
const std::string kLongFiller = "<div style=\"height: 2000dp; flex: none;\"></div>";

constexpr const char* kContext = "root-page-scroll-test";
constexpr int kWidth = 390;
constexpr int kHeight = 844;

class RootPageScrollTest : public testing::Test {
protected:
  void TearDown() override { Unload(); }

  /**
   * `page` filling the window: in the phone's (compact) layer, or in a split's body by touch or by pointer, as
   * ShellLayoutRml puts it there (the window's input class on #shell-columns; a pushed page in a `shell-page` pane).
   */
  ui::Element* Load(const RootPage& page, const Frame frame) {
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
    const std::string size = "position: absolute; top: 0; left: 0; width: " + std::to_string(kWidth) +
                             "dp; height: " + std::to_string(kHeight) + "dp;";
    const std::string content = page.pushed ? "<div class=\"shell-pane shell-pane-transient shell-page\" style=\"" +
                                                  size + "\">" + page.rml + "</div>"
                                            : page.rml;
    const bool phone = frame == Frame::Phone;
    const std::string columns =
        std::string("<div id=\"shell-columns\" class=\"shell-columns ") + (phone ? "column--narrow" : "column--wide") +
        (frame == Frame::Computer ? " input--pointer" : " input--touch") + "\" style=\"" + size + "\">";
    const std::string inside =
        phone ? "<div class=\"shell-layer shell-layer-compact\" style=\"" + size + "\">" + content + "</div>" : content;
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/rail.rcss") + Asset("themes/colors-light.rcss") +
                            "</style></head><body class=\"" + (phone ? "shell-body--capsule" : "shell-body--rail") +
                            "\" style=\"padding: 0;\">" + columns + inside + "</div></body></rml>";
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
      ui::Element* scroller = Load(fits ? short_pages[i] : long_pages[i], Frame::Phone);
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
    EXPECT_FLOAT_EQ(settled[1], 0.f) << "and springs back all the way to the top";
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
    ui::Element* landing = Load(home, Frame::Phone);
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
    EXPECT_FLOAT_EQ(landing->Scroll().GetScrollTop(), 0.f) << "back at the top, as every root page comes to rest";
    Unload();
  }
}

TEST_F(RootPageScrollTest, AWheelDoesNotMoveAPageThatFits) {
  for (const RootPage& page : Pages()) {
    SCOPED_TRACE(page.name);
    ui::Element* scroller = Load(page, Frame::Phone);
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

// A tablet's split column shows a pushed page as the phone does: it follows a finger and springs back even when it
// fits, with no width kept for a scrollbar and no thumb drawn. Me → Profile there took no drag at all: its scroller
// kept `auto`, and an `auto` scroller that fits is passed over for a touch.
TEST_F(RootPageScrollTest, APushedPageInATabletsSplitFollowsTheFingerAsOnAPhone) {
  const std::vector<RootPage> short_pages = PushedPages();
  const std::vector<RootPage> long_pages = PushedPages(kLongFiller);
  ASSERT_EQ(short_pages.size(), 4u);
  for (size_t i = 0; i < short_pages.size(); ++i) {
    SCOPED_TRACE(short_pages[i].name);
    for (const bool fits : {true, false}) {
      SCOPED_TRACE(fits ? "fits" : "overflows");
      ui::Element* scroller = Load(fits ? short_pages[i] : long_pages[i], Frame::TabletSplit);
      ASSERT_NE(scroller, nullptr);
      ASSERT_EQ(scroller->Scroll().GetScrollHeight() <= scroller->GetClientHeight(), fits) << "the premise";
      EXPECT_EQ(scroller->GetComputedValues().overflow_y(), ui::Style::Overflow::Scroll);
      EXPECT_EQ(scroller->GetComputedValues().overscroll_behavior(), ui::Style::OverscrollBehavior::Contain);
      EXPECT_FLOAT_EQ(scroller->GetClientWidth(), static_cast<float>(kWidth)) << "no width kept for a scrollbar";
      PullDown(120.f);
      EXPECT_LT(scroller->Scroll().GetScrollTop(), -20.f) << "the page moves down with the finger";
      Release();
      EXPECT_GT(scroller->Scroll().GetScrollTop(), -12.f) << "and springs back to the top";
      EXPECT_LE(scroller->Scroll().GetScrollTop(), 0.f);
      Unload();
    }
  }
}

// A pointer lays the same pages out with plain overflow: they scroll only when they overflow.
TEST_F(RootPageScrollTest, APointerKeepsPlainOverflow) {
  std::vector<RootPage> pages = PushedPages();
  pages.insert(pages.begin(), Pages().front()); // Chats
  for (const RootPage& page : pages) {
    SCOPED_TRACE(page.name);
    ui::Element* scroller = Load(page, Frame::Computer);
    ASSERT_NE(scroller, nullptr);
    EXPECT_EQ(scroller->GetComputedValues().overflow_y(), ui::Style::Overflow::Auto);
    EXPECT_EQ(scroller->GetComputedValues().overscroll_behavior(), ui::Style::OverscrollBehavior::Auto);
    Unload();
  }
}

// A pushed page's grey is the page's own: Me → Profile (a settings section) and the group's page are grey to the
// column's edges in a split as on a phone, under their white cards (the split showed them white on its white pane).
TEST_F(RootPageScrollTest, APushedPagesGreyIsThePagesOwnInEveryLayout) {
  const std::vector<RootPage> pages = {
      {"Settings section", "settings-detail-view",
       Part("settings_section.rml", "<div class=\"settings-detail-panel", "\n</div>") + "</div>", true},
      {"Group page", "group-page-scroll",
       Part("group_info.rml", "<div class=\"group-page-scroll", "\n</div>") + "</div>", true},
  };
  for (const RootPage& page : pages) {
    SCOPED_TRACE(page.name);
    ui::Colourb grey[2];
    for (const Frame frame : {Frame::Phone, Frame::TabletSplit}) {
      ui::Element* view = Load(page, frame);
      ASSERT_NE(view, nullptr);
      EXPECT_NEAR(view->GetClientWidth(), static_cast<float>(kWidth), 0.5f) << "edge to edge";
      grey[frame == Frame::TabletSplit] = view->GetComputedValues().background_color();
      Unload();
    }
    EXPECT_EQ(grey[1], grey[0]) << "the split's page is the phone's colour";
    EXPECT_NE(grey[0], ui::Colourb(255, 255, 255, 255)) << "grey, not the pane's white";
    EXPECT_EQ(grey[0].alpha, 255) << "drawn by the page, not let through";
  }
}

// The group's page scrolls as the person's does (Hongwei: the person's felt better; the group's borrowed the Add contact
// page's scroller): their own markup, a short page and a long one, by touch on a phone and in a split, hold the same
// scroller and move the same under a finger, and come to rest at the same place.
TEST_F(RootPageScrollTest, TheGroupsPageScrollsAsThePersonsDoes) {
  const auto pages = [](const std::string& filler) {
    return std::vector<RootPage>{
        {"Person", "contact-detail-scroll",
         Part("contact_detail.rml", "<div class=\"contact-detail-scroll", "\n</div>\n</div>") + filler + "</div></div>",
         true},
        {"Group", "group-page-scroll",
         Part("group_info.rml", "<div class=\"group-page-scroll", "\n  </div>\n</div>") + filler + "</div></div>",
         true},
    };
  };
  for (const Frame frame : {Frame::Phone, Frame::TabletSplit}) {
    for (const std::string& filler : {std::string(), kLongFiller}) {
      SCOPED_TRACE(std::string(frame == Frame::Phone ? "phone" : "split") + (filler.empty() ? ", short" : ", long"));
      struct Feel {
        ui::Style::Overflow overflow;
        ui::Style::OverscrollBehavior overscroll;
        float height, width, pulled, settled;
      } feel[2];
      const std::vector<RootPage> both = pages(filler);
      for (size_t i = 0; i < both.size(); ++i) {
        ui::Element* scroller = Load(both[i], frame);
        ASSERT_NE(scroller, nullptr) << both[i].name;
        feel[i].overflow = scroller->GetComputedValues().overflow_y();
        feel[i].overscroll = scroller->GetComputedValues().overscroll_behavior();
        feel[i].height = scroller->GetClientHeight();
        feel[i].width = scroller->GetClientWidth();
        PullDown(120.f);
        feel[i].pulled = scroller->Scroll().GetScrollTop();
        Release();
        feel[i].settled = scroller->Scroll().GetScrollTop();
        Unload();
      }
      EXPECT_EQ(feel[1].overflow, feel[0].overflow);
      EXPECT_EQ(feel[1].overflow, ui::Style::Overflow::Scroll);
      EXPECT_EQ(feel[1].overscroll, feel[0].overscroll);
      EXPECT_FLOAT_EQ(feel[1].height, feel[0].height) << "the whole page, edge to edge";
      EXPECT_FLOAT_EQ(feel[1].width, feel[0].width);
      EXPECT_LT(feel[0].pulled, -20.f) << "the person's page follows the finger";
      EXPECT_FLOAT_EQ(feel[1].pulled, feel[0].pulled) << "the group's as far";
      EXPECT_FLOAT_EQ(feel[1].settled, feel[0].settled) << "and springs back to the same place";
    }
  }
}

// The person's and the group's pages each have one scroller in every layout, their own: the full-width one, marked as
// the page's.
TEST(RootPageScrollSourceTest, ThePersonsAndTheGroupsPageScrollTheirFullWidthScroller) {
  for (const auto& [view, scroller] : {std::pair{"views/contact_detail.rml", "contact-detail-scroll"},
                                       std::pair{"views/group_info.rml", "group-page-scroll"}}) {
    SCOPED_TRACE(view);
    const std::string rml = std::regex_replace(Asset(view), std::regex(R"(<!--[\s\S]*?-->)"), "");
    EXPECT_NE(rml.find(std::string("<div class=\"") + scroller + " nav-bar-scroll\""), std::string::npos);
    EXPECT_EQ(Count(rml, "nav-bar-scroll"), 1u) << "one scroller";
    EXPECT_EQ(rml.find("ac-scroll"), std::string::npos);
  }
}

} // namespace
} // namespace pbr
