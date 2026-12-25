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
#include <ui/dom/ElementUtilities.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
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
  landing.replace(landing.find(plain), plain.size(),
                  "class=\"home-landing home-landing--minimal root-scroll page-scroll\"");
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
           Part("settings.rml", "<div class=\"settings-list-view root-scroll page-scroll\"",
                "<div class=\"group-card\">") +
           "</div>" + filler + "<div class=\"tab-bar-clear\"></div></div></div>"},
      // A chat pushed over Chats: its transcript in the phone's chat overlay (ShellLayoutRml), a few messages or many.
      {"Chat", "messages",
       "<div class=\"shell-chat-overlay\"><div class=\"shell-pane-body\"><div class=\"chat-panel stack\">"
       "<div class=\"chat-messages-wrap\"><div id=\"chat-messages\" class=\"messages page-scroll\">"
       "<div class=\"message-row\"><p>Words</p></div>" +
           filler + "</div></div></div></div></div>"},
      // Pushed pages: a file read in the app (one line of text, or a long file), a settings page, and a person's or a
      // group's page (contact_detail.rml, group_info.rml: the full-width scroller around the page's column).
      {"Document", "document-page",
       "<div class=\"document-page nav-bar-scroll page-scroll\"><p class=\"document-block\">Words</p>" + filler +
           "</div>",
       true},
      {"Settings page", "settings-detail-body",
       "<div style=\"display: flex; flex-direction: column; height: 100%;\">"
       "<div class=\"settings-detail-body nav-bar-scroll page-scroll stack\">"
       "<div class=\"settings-section stack\"><p>Words</p></div>" +
           filler + "</div></div>",
       true},
      {"Contact page", "contact-detail-scroll",
       "<div class=\"contact-detail-scroll nav-bar-scroll page-scroll\"><div class=\"contact-detail-panel stack\">"
       "<div class=\"cd-card\"><p>Words</p></div>" +
           filler + "</div></div>",
       true},
      {"Group page", "group-page-scroll",
       "<div class=\"group-page-scroll nav-bar-scroll page-scroll\"><div class=\"contact-detail-panel\">"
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

// A chat of a few messages, pulled down past its top on a tablet or a phone: its bubbles are cut at the transcript's
// box, not drawn over what is above it (they were drawn over the system's and the app's status bars on a tablet).
TEST_F(RootPageScrollTest, AShortChatPulledPastItsTopIsCutAtItsBox) {
  const std::vector<RootPage> pages = Pages();
  const auto chat =
      std::find_if(pages.begin(), pages.end(), [](const RootPage& page) { return std::string(page.name) == "Chat"; });
  ASSERT_NE(chat, pages.end());
  for (const Frame frame : {Frame::TabletSplit, Frame::Phone}) {
    SCOPED_TRACE(frame == Frame::Phone ? "phone" : "tablet");
    ui::Element* transcript = Load(*chat, frame);
    ASSERT_NE(transcript, nullptr);
    ASSERT_LE(transcript->Scroll().GetScrollHeight(), transcript->GetClientHeight()) << "the premise: it fits";
    PullDown(120.f);
    ASSERT_LT(transcript->Scroll().GetScrollTop(), -20.f) << "pulled past its top";
    ui::Rectanglei clip;
    ASSERT_TRUE(ui::ElementUtilities::GetClippingRegion(transcript->GetFirstChild(), clip)) << "nothing cuts it";
    EXPECT_GE(static_cast<float>(clip.Top()), transcript->GetAbsoluteTop() - 1.f);
    EXPECT_LE(static_cast<float>(clip.Bottom()), transcript->GetAbsoluteTop() + transcript->GetOffsetHeight() + 1.f);
    Release();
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
      EXPECT_FLOAT_EQ(scroller->Scroll().GetScrollTop(), 0.f) << "and springs back all the way to the top";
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
    EXPECT_NE(rml.find(std::string("<div class=\"") + scroller + " nav-bar-scroll page-scroll\""), std::string::npos);
    EXPECT_EQ(Count(rml, "nav-bar-scroll"), 1u) << "one scroller";
    EXPECT_EQ(rml.find("ac-scroll"), std::string::npos);
  }
}

/** The page's scroller in a view's markup: the `page-scroll` class (not a page's own class ending in it). */
const std::regex kPageScrollClass(R"(class="([^"]*\s)?page-scroll(\s[^"]*)?")");

/**
 * A page's whole view, as it is mounted (its notes and bindings dropped, each `data-if` part shown, a class a binding
 * sets for the page's scroller set). With `long_page`, a tall block first in its scroller.
 */
std::string WholeView(const std::string& view, const bool long_page) {
  std::string rml = std::regex_replace(Asset("views/" + view), std::regex(R"(<!--[\s\S]*?-->)"), "");
  for (const std::string hook : {"page-scroll", "nav-bar-scroll"}) {
    rml = std::regex_replace(rml, std::regex("class=\"([^\"]*)\"([^>]*?)data-class-" + hook + "=\"[^\"]*\""),
                             "class=\"$1 " + hook + "\"$2");
  }
  std::smatch scroller;
  if (long_page && std::regex_search(rml, scroller, kPageScrollClass)) {
    rml.insert(rml.find('>', static_cast<size_t>(scroller.position(0))) + 1, kLongFiller);
  }
  rml = std::regex_replace(rml, std::regex(R"(\{\{[^}]*\}\})"), "Words");
  return std::regex_replace(rml, std::regex(R"(\sdata-[a-z0-9-]+="[^"]*")"), "");
}

/** Every page by its own view: the tabs' first pages and the pushed ones (the AI list is Home's in a split). */
std::vector<RootPage> EveryPage(const bool long_page) {
  std::vector<RootPage> pages;
  for (const char* first : {"sidebar.rml", "settings.rml", "ai_list.rml"}) {
    pages.push_back({first, "page-scroll", WholeView(first, long_page)});
  }
  for (const char* pushed : {"contact_detail.rml", "group_info.rml", "settings_section.rml", "storage_manage.rml",
                             "node_page.rml", "document.rml", "blocked_people.rml", "group_list.rml", "new_chat.rml",
                             "add_contact.rml", "contacts.rml", "people_picker.rml", "people_picker_name.rml"}) {
    pages.push_back({pushed, "page-scroll", WholeView(pushed, long_page), true});
  }
  return pages;
}

/** The elements of `document` whose scroll top is off 0. */
std::vector<ui::Element*> Moved(ui::Element* element) {
  std::vector<ui::Element*> moved;
  if (std::abs(element->Scroll().GetScrollTop()) > 0.5f) {
    moved.push_back(element);
  }
  for (int i = 0; i < element->GetNumChildren(); ++i) {
    for (ui::Element* child : Moved(element->GetChild(i))) {
      moved.push_back(child);
    }
  }
  return moved;
}

// Every page scrolls one way, the person's page's and a chat's (Hongwei: "Is it possible to unify the scroll behavior
// instead of having each page write their own?"): by touch, on a phone and in a tablet's split, a page's one scroller
// (`page-scroll`) is under the finger anywhere across the page, its edges too. A page that fits follows a pull exactly
// as far as the person's page does and comes to rest where it does; a long one moves up under the finger, and nothing
// else on the page moves.
TEST_F(RootPageScrollTest, EveryPageScrollsAsThePersonsPageDoes) {
  const std::vector<RootPage> short_pages = EveryPage(false);
  const std::vector<RootPage> long_pages = EveryPage(true);
  ASSERT_STREQ(short_pages[3].name, "contact_detail.rml");
  for (const Frame frame : {Frame::Phone, Frame::TabletSplit}) {
    SCOPED_TRACE(frame == Frame::Phone ? "phone" : "split");
    float person_pulled = 0.f;
    float person_settled = 0.f;
    for (const size_t i : [&short_pages] {
           std::vector<size_t> order{3}; // the person's page first: the others are held to it
           for (size_t k = 0; k < short_pages.size(); ++k) {
             if (k != 3) {
               order.push_back(k);
             }
           }
           return order;
         }()) {
      SCOPED_TRACE(short_pages[i].name);
      for (const ui::Vector2f start : {ui::Vector2f(kWidth / 2.f, kHeight * 0.6f), ui::Vector2f(6.f, kHeight * 0.6f)}) {
        SCOPED_TRACE(start.x < 10.f ? "at its edge" : "in its middle");
        ui::Element* scroller = Load(short_pages[i], frame);
        ASSERT_NE(scroller, nullptr);
        EXPECT_EQ(scroller->GetComputedValues().overflow_y(), ui::Style::Overflow::Scroll);
        EXPECT_EQ(scroller->GetComputedValues().overscroll_behavior(), ui::Style::OverscrollBehavior::Contain);
        EXPECT_NEAR(scroller->GetClientWidth(), static_cast<float>(kWidth), 0.5f) << "edge to edge, no scrollbar";
        Drag(ui::Vector2f(0.f, 120.f), start);
        const std::vector<ui::Element*> moved = Moved(document);
        ASSERT_EQ(moved.size(), 1u) << "one thing moves";
        EXPECT_EQ(moved.front(), scroller) << "the page's scroller";
        const float pulled = scroller->Scroll().GetScrollTop();
        // Pulled past its edge, what it holds is cut at its box, though it all fits (a short chat on a tablet drew its
        // bubbles over the status bars).
        ui::Element* held = scroller->GetFirstChild();
        while (held && !held->IsVisible()) {
          held = held->GetNextSibling();
        }
        ASSERT_NE(held, nullptr);
        ui::Rectanglei clip;
        ASSERT_TRUE(ui::ElementUtilities::GetClippingRegion(held, clip)) << "nothing cuts it";
        EXPECT_GE(static_cast<float>(clip.Top()), scroller->GetAbsoluteTop() - 1.f);
        EXPECT_LE(static_cast<float>(clip.Bottom()), scroller->GetAbsoluteTop() + scroller->GetOffsetHeight() + 1.f);
        Release();
        const float settled = scroller->Scroll().GetScrollTop();
        if (i == 3 && start.x > 10.f) {
          person_pulled = pulled;
          person_settled = settled;
          EXPECT_LT(pulled, -20.f) << "the person's page follows the finger";
        }
        EXPECT_FLOAT_EQ(pulled, person_pulled) << "as far as the person's page";
        EXPECT_FLOAT_EQ(settled, person_settled) << "and comes to rest where it does";
        Unload();
      }
      ui::Element* scroller = Load(long_pages[i], frame);
      ASSERT_NE(scroller, nullptr);
      Drag(ui::Vector2f(0.f, -300.f), ui::Vector2f(kWidth / 2.f, kHeight * 0.7f));
      const std::vector<ui::Element*> moved = Moved(document);
      ASSERT_EQ(moved.size(), 1u) << "a long page: one thing moves";
      EXPECT_EQ(moved.front(), scroller);
      EXPECT_GT(scroller->Scroll().GetScrollTop(), 100.f) << "up under the finger";
      Release();
      Unload();
    }
  }
}

// One scroller a page, marked as such; the people picker's list is it only when the picker is a page (its sheets'
// list stays the sheet's).
TEST(RootPageScrollSourceTest, EachPageHasOnePageScroller) {
  for (const char* view : {"sidebar.rml",           "settings.rml",       "home.rml",           "chat.rml",
                           "ai_list.rml",           "contact_detail.rml", "group_info.rml",     "settings_section.rml",
                           "settings_subpages.rml", "storage_manage.rml", "storage_items.rml",  "node_page.rml",
                           "node_add.rml",          "node_end.rml",       "node_pay.rml",       "node_price.rml",
                           "node_share.rml",        "document.rml",       "blocked_people.rml", "group_list.rml",
                           "new_chat.rml",          "add_contact.rml",    "contacts.rml",       "people_picker.rml",
                           "people_picker_name.rml"}) {
    SCOPED_TRACE(view);
    const std::string rml =
        std::regex_replace(Asset(std::string("views/") + view), std::regex(R"(<!--[\s\S]*?-->)"), "");
    const std::regex bound("data-class-page-scroll=");
    const auto marked = static_cast<size_t>(
        std::distance(std::sregex_iterator(rml.begin(), rml.end(), kPageScrollClass), std::sregex_iterator()) +
        std::distance(std::sregex_iterator(rml.begin(), rml.end(), bound), std::sregex_iterator()));
    EXPECT_EQ(marked, std::string(view) == "home.rml" ? 2u : 1u) << "Home: its full page or its minimal one";
  }
  const std::string picker = Asset("views/people_picker.rml");
  EXPECT_NE(picker.find("class=\"people-picker-list\" data-class-page-scroll=\"as_page\""), std::string::npos);
}

// How a page scrolls is written once: no other rule turns touch scrolling or the rubber band on.
TEST(RootPageScrollSourceTest, OnlyThePageScrollRuleScrollsByTouch) {
  for (const char* sheet : {"themes/foundation.rcss", "themes/components.rcss", "themes/rail.rcss"}) {
    SCOPED_TRACE(sheet);
    const std::string rcss = std::regex_replace(Asset(sheet), std::regex(R"(/\*[\s\S]*?\*/)"), "");
    const size_t scroll = Count(rcss, "overflow-y: scroll") + Count(rcss, "overflow: scroll");
    const size_t contain = Count(rcss, "overscroll-behavior");
    const bool components = std::string(sheet) == "themes/components.rcss";
    EXPECT_EQ(scroll, components ? 1u : 0u);
    EXPECT_EQ(contain, components ? 1u : 0u);
    if (components) {
      const size_t rule = rcss.find("#shell-columns.input--touch .page-scroll {");
      ASSERT_NE(rule, std::string::npos);
      EXPECT_LT(rule, rcss.find("overflow-y: scroll"));
      EXPECT_GT(rcss.find("}", rule), rcss.find("overscroll-behavior"));
    }
  }
}

} // namespace
} // namespace pbr
