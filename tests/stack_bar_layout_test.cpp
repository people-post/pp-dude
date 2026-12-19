// The phone's stack bar (projects/nav-stacks NV001, NV003) as the engine lays it out: ShellLayoutRml's pushed page and
// stack bar, the real stylesheets. The chevron is the bar's and sits where the pages' own backs sat; it takes the tap
// over the page, the rest of the bar lets taps through to the page under it; its material shows once content is under
// it and it hides as the top page scrolls (ShellNavBarScroll), and shows again with the next page.
#include "view/ShellLayout.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellLayoutRml.h"
#include "view/shell/ShellNavBarScroll.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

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

class TestClock : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return now; }
  double now = 0.0;
};

std::string Asset(const std::string& relative) {
  std::ifstream in((std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string(), std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

constexpr const char* kContext = "stack-bar-layout-test";
constexpr int kWidth = 390;
constexpr int kHeight = 844;

class StackBarLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ui::SetSystemInterface(&clock_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    context_ = ui::CreateContext(kContext, {kWidth, kHeight});
    ASSERT_NE(context_, nullptr);
    context_->ActivateTheme("light", true);
    ASSERT_TRUE(DataModelHost::Instance().Register(context_, "window", [this](ui::DataModelConstructor& ctor) {
      ctor.Bind("stack_back_shown", &back_shown_);
      ctor.Bind("stack_title", &title_);
      ctor.Bind("stack_title_under", &title_under_);
      ctor.Bind("stack_first_page", &first_page_);
      ctor.Bind("large_title_collapsed", &collapsed_);
      ctor.BindEventCallback("stack_back",
                             [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) { ++backs_; });
      ctor.BindEventCallback("transient_back",
                             [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) { ++page_backs_; });
    }));
    // Home's own model (ChatController's "shell"), for its items in the bar.
    ASSERT_TRUE(DataModelHost::Instance().Register(context_, "shell", [this](ui::DataModelConstructor& ctor) {
      ctor.Bind("home_show_dynamic", &home_dynamic_);
      ctor.BindEventCallback("home_edit_open",
                             [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) { ++edits_; });
    }));

    // A blocked-people page pushed over Chats, as ShellHost builds the phone's root: the page, then the stack bar.
    ShellState state;
    state.column_layout = ColumnLayout::Stacked;
    state.rail = false;
    state.nav_tab = NavTab::Sessions;
    PaneState page;
    page.spec.key = "blocked_people";
    page.id = 1;
    ShellLayout::Stack(state).PushPage(page);
    const ShellLayoutRml layout(state, false, "");
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body class=\"shell-body shell-body--capsule\"><div class=\"shell-root\">" +
                            layout.ShellRoot() + "</div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    // The page's list: long enough to scroll its bar away.
    ui::Element* body = document_->GetElementById("pane-body-blocked_people");
    ASSERT_NE(body, nullptr);
    body->SetInnerRML(
        "<p class=\"page-large-title\" id=\"large-title\">Blocked</p><div class=\"nav-bar-scroll\" id=\"list\" "
        "style=\"position: absolute; top: 0; bottom: 0; "
        "left: 0; right: 0; overflow-y: auto;\"><div style=\"height: 3000dp;\"></div></div>");
    document_->Show();
    Step(0.0);
  }

  void TearDown() override {
    scroll_.Detach();
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext(kContext);
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  void Step(const double seconds) {
    clock_.now += seconds;
    context_->Update();
    context_->Update();
  }

  void Tap(const ui::Vector2f at) {
    context_->ProcessMouseMove(static_cast<int>(at.x), static_cast<int>(at.y), 0);
    context_->ProcessMouseButtonDown(0, 0);
    context_->ProcessMouseButtonUp(0, 0);
    Step(0.0);
  }

  void ScrollListTo(const float top) {
    ui::Element* list = document_->GetElementById("list");
    ASSERT_NE(list, nullptr);
    list->SetScrollTop(top);
    Step(1.0 / 60.0);
  }

  ui::Element* Bar() { return document_->GetElementById("shell-stack-bar"); }
  ui::Element* Back() { return document_->GetElementById("shell-stack-back"); }
  static ui::Vector2f At(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border); }
  static ui::Vector2f SizeOf(ui::Element* e) { return e->GetBox().GetSize(ui::BoxArea::Border); }
  /** How far the engine moved `e` down from where it is laid out, in dp (the context's ratio is 1): the window point
      at its corner, taken back into its own plane, lands that far the other way. */
  static float DroppedDp(ui::Element* e) {
    const ui::Vector2f at = At(e);
    ui::Vector2f point = at;
    return e->Project(point) ? at.y - point.y : 0.f;
  }

  NullRender renderer_;
  TestClock clock_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  pp::dude::view::ShellNavBarScroll scroll_;
  bool back_shown_ = true;
  ui::String title_ = "Blocked";
  ui::String title_under_ = "Contacts";
  bool first_page_ = false;
  bool home_dynamic_ = true;
  int edits_ = 0;
  bool collapsed_ = false;
  int backs_ = 0;
  int page_backs_ = 0;
};

TEST_F(StackBarLayoutTest, TheChevronSitsWhereThePagesBacksSatAndTakesTheTap) {
  ui::Element* back = Back();
  ASSERT_NE(back, nullptr);
  EXPECT_FLOAT_EQ(At(back).x, 12.f);
  EXPECT_FLOAT_EQ(At(back).y, 2.f);
  EXPECT_FLOAT_EQ(SizeOf(back).x, 52.f) << "the round button's target";
  Tap(At(back) + SizeOf(back) * 0.5f);
  EXPECT_EQ(backs_, 1) << "over the page: the bar's";
  EXPECT_EQ(page_backs_, 0) << "the page draws no back of its own";
}

// The page's name is the bar's, centred between the chevron and the bar's right buttons (NV004); the one under it waits
// see-through for a pop's cross-fade, and the page draws no title of its own on the phone.
TEST_F(StackBarLayoutTest, TheTitleIsTheBarsCentredAndThePageHasNone) {
  ui::Element* title = document_->GetElementById("shell-stack-title");
  ui::Element* under = document_->GetElementById("shell-stack-title-under");
  ASSERT_NE(title, nullptr);
  ASSERT_NE(under, nullptr);
  EXPECT_EQ(title->GetInnerRML(), "Blocked");
  EXPECT_FLOAT_EQ(At(title).x, 72.f);
  EXPECT_FLOAT_EQ(SizeOf(title).x, kWidth - 144.f);
  EXPECT_FLOAT_EQ(SizeOf(title).y, 56.f) << "the bar's row";
  EXPECT_FLOAT_EQ(title->GetProperty<float>("opacity"), 1.f);
  EXPECT_FLOAT_EQ(under->GetProperty<float>("opacity"), 0.f);
  ui::Element* large = document_->GetElementById("large-title");
  ASSERT_NE(large, nullptr);
  EXPECT_FALSE(large->IsVisible()) << "the wide layout's large title";
}

// On a tab's first page the title is its large title's: clear while that shows, faded in once it has scrolled away,
// gone at once when it is back; clear of Chats' two buttons on the right, and centred (NV004).
TEST_F(StackBarLayoutTest, OnAFirstPageTheTitleShowsOnceTheLargeTitleHasScrolledAway) {
  first_page_ = true;
  back_shown_ = false;
  title_ = "Chats";
  title_under_ = "";
  for (const char* name : {"stack_first_page", "stack_back_shown", "stack_title", "stack_title_under"}) {
    DataModelHost::Instance().Dirty("window", name);
  }
  Step(0.0);
  ui::Element* title = document_->GetElementById("shell-stack-title");
  ASSERT_NE(title, nullptr);
  EXPECT_FLOAT_EQ(At(title).x, 116.f);
  EXPECT_FLOAT_EQ(SizeOf(title).x, kWidth - 232.f);
  EXPECT_FLOAT_EQ(title->GetComputedValues().opacity(), 0.f) << "the large title shows";

  collapsed_ = true;
  DataModelHost::Instance().Dirty("window", "large_title_collapsed");
  Step(0.0);
  Step(0.1);
  const float midway = title->GetComputedValues().opacity();
  EXPECT_GT(midway, 0.f);
  EXPECT_LT(midway, 1.f) << "fading in";
  Step(0.2);
  EXPECT_FLOAT_EQ(title->GetComputedValues().opacity(), 1.f);

  collapsed_ = false;
  DataModelHost::Instance().Dirty("window", "large_title_collapsed");
  Step(0.0);
  EXPECT_FLOAT_EQ(title->GetComputedValues().opacity(), 0.f) << "at once, not over the large title";

  // A pushed page's title shows whatever the page under it does.
  first_page_ = false;
  DataModelHost::Instance().Dirty("window", "stack_first_page");
  Step(0.0);
  EXPECT_FLOAT_EQ(title->GetComputedValues().opacity(), 1.f);
  EXPECT_FLOAT_EQ(At(title).x, 72.f);
}

// A page's items in the bar (projects/nav-stacks § 3, `<key>_bar` views): a first page's left item where the chevron
// sits, its buttons at the right edge; the slot under the top one takes no touches, whatever it shows.
TEST_F(StackBarLayoutTest, APagesItemsSitWhereTheBarsPartsAreAndOnlyTheTopOnesTakeTaps) {
  ui::Element* top = document_->GetElementById("shell-stack-block");
  ui::Element* under = document_->GetElementById("shell-stack-block-under");
  ASSERT_NE(top, nullptr);
  ASSERT_NE(under, nullptr);
  back_shown_ = false;
  DataModelHost::Instance().Dirty("window", "stack_back_shown");
  top->SetInnerRML(Asset("views/home_bar.rml"));
  Step(0.0);
  ui::ElementList found;
  top->GetElementsByClassName(found, "home-drawer-btn");
  ASSERT_EQ(found.size(), 1u);
  ui::Element* menu = found.front();
  EXPECT_FLOAT_EQ(At(menu).x, 12.f) << "where the chevron is";
  EXPECT_FLOAT_EQ(At(menu).y, 2.f);
  // Its three lines in the secondary label colour, lighter than the chevron's one (label): it sits on the bar, not off it.
  ui::Element* lines = menu->QuerySelector("svg");
  ui::Element* chevron = Back()->QuerySelector("svg");
  ASSERT_TRUE(lines && chevron);
  EXPECT_EQ(lines->GetComputedValues().image_color(), ui::Colourb(0x3c, 0x3c, 0x43, 0x99)) << "label-2, light theme";
  EXPECT_EQ(chevron->GetComputedValues().image_color(), ui::Colourb(0, 0, 0, 255)) << "label";
  found.clear();
  top->GetElementsByClassName(found, "pane-nav-btn");
  ASSERT_EQ(found.size(), 1u);
  ui::Element* edit = found.front();
  EXPECT_FLOAT_EQ(At(edit).x + SizeOf(edit).x, kWidth - 12.f) << "12dp from the right edge";
  EXPECT_FLOAT_EQ(SizeOf(edit).x, 44.f);
  EXPECT_NEAR(At(edit).y + SizeOf(edit).y / 2.f, 28.f, 0.5f) << "centred in the 56dp bar";
  Tap(At(edit) + SizeOf(edit) * 0.5f);
  EXPECT_EQ(edits_, 1);

  // The same items under the top slot: seen through until a pop fades them in, never tapped.
  top->SetInnerRML("");
  under->SetInnerRML(Asset("views/home_bar.rml"));
  under->SetProperty("opacity", "1");
  Step(0.0);
  found.clear();
  under->GetElementsByClassName(found, "pane-nav-btn");
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found.front()->GetComputedValues().pointer_events(), ui::Style::PointerEvents::None);
  Tap(At(found.front()) + SizeOf(found.front()) * 0.5f);
  EXPECT_EQ(edits_, 1) << "not from under the top slot";
}

TEST_F(StackBarLayoutTest, OnlyTheChevronTakesTapsTheRestOfTheBarIsThePages) {
  context_->ProcessMouseMove(kWidth / 2, 28, 0);
  Step(0.0);
  ui::Element* hover = context_->GetHoverElement();
  ASSERT_NE(hover, nullptr);
  for (ui::Element* e = hover; e; e = e->GetParentNode()) {
    EXPECT_NE(e->GetId(), "shell-stack-bar-host") << "the middle of the bar is the page's";
  }
}

TEST_F(StackBarLayoutTest, NoChevronOnAFirstPage) {
  back_shown_ = false;
  DataModelHost::Instance().Dirty("window", "stack_back_shown");
  Step(0.0);
  ASSERT_NE(Back(), nullptr);
  EXPECT_FALSE(Back()->IsVisible());
}

TEST_F(StackBarLayoutTest, ItHidesAsTheTopPageScrollsAndShowsAgainWithTheNextPage) {
  using Top = pp::dude::view::ShellNavBarScroll::Top;
  scroll_.Attach(document_);
  scroll_.ShowTop(Top::Page, "shell-transient-layer");
  ScrollListTo(400.f);
  EXPECT_TRUE(Bar()->IsClassSet("shell-stack-bar--hidden"));
  for (int i = 0; i < 30; ++i) { // the transition (0.25s), drawn: the engine works out transforms as it draws
    Step(1.0 / 60.0);
    context_->Render();
  }
  EXPECT_FLOAT_EQ(DroppedDp(Bar()), -72.f) << "up by the bar and its fade, out of the clipped band";

  ScrollListTo(0.f);
  EXPECT_FALSE(Bar()->IsClassSet("shell-stack-bar--hidden")) << "back at the top: shown";

  ScrollListTo(400.f);
  ASSERT_TRUE(Bar()->IsClassSet("shell-stack-bar--hidden"));
  scroll_.ShowTop(Top::Page, "shell-transient-layer"); // another page on top
  EXPECT_FALSE(Bar()->IsClassSet("shell-stack-bar--hidden")) << "a page starts with the bar shown";
  scroll_.ShowTop(Top::FirstPage);
  ScrollListTo(800.f);
  EXPECT_FALSE(Bar()->IsClassSet("shell-stack-bar--hidden")) << "a page that is not on top sets nothing";
}

// One material for every page of the stack (nv5): the bar is clear at rest and takes its colour and fade once content is
// under it, read from the top page: a pushed page's scroller off its top, a first page's large title scrolled away, a
// chat always (its transcript runs under the bar).
TEST_F(StackBarLayoutTest, TheBarIsClearAtRestAndTakesItsMaterialOnceContentIsUnderIt) {
  using Top = pp::dude::view::ShellNavBarScroll::Top;
  ui::Element* material = Bar()->QuerySelector(".bar-material");
  ui::Element* fade = Bar()->QuerySelector(".bar-fade");
  ASSERT_NE(material, nullptr);
  ASSERT_NE(fade, nullptr);
  EXPECT_TRUE(material->IsClassSet("bar-material--frost")) << "the frosted surface of the top position";
  EXPECT_FLOAT_EQ(SizeOf(material).y, 56.f);
  EXPECT_FLOAT_EQ(At(fade).y, 56.f) << "the fade hangs under the bar";
  EXPECT_FLOAT_EQ(SizeOf(fade).y, 16.f);
  const auto settle = [this] {
    for (int i = 0; i < 20; ++i) { // the fade (0.2s)
      Step(1.0 / 60.0);
    }
  };
  scroll_.Attach(document_);
  scroll_.ShowTop(Top::Page, "shell-transient-layer");
  settle();
  EXPECT_FALSE(Bar()->IsClassSet("shell-stack-bar--scrolled"));
  EXPECT_FLOAT_EQ(material->GetProperty<float>("opacity"), 0.f) << "clear at rest";
  EXPECT_FLOAT_EQ(fade->GetProperty<float>("opacity"), 0.f);

  ScrollListTo(16.f); // under the bar, not yet far enough to hide it
  settle();
  EXPECT_TRUE(Bar()->IsClassSet("shell-stack-bar--scrolled"));
  EXPECT_FALSE(Bar()->IsClassSet("shell-stack-bar--hidden"));
  EXPECT_FLOAT_EQ(material->GetProperty<float>("opacity"), 1.f);
  EXPECT_FLOAT_EQ(fade->GetProperty<float>("opacity"), 1.f);

  scroll_.ShowTop(Top::FirstPage);
  EXPECT_FALSE(Bar()->IsClassSet("shell-stack-bar--scrolled")) << "a first page with its large title showing";
  scroll_.SetFirstPageScrolled(true);
  EXPECT_TRUE(Bar()->IsClassSet("shell-stack-bar--scrolled")) << "its large title has scrolled away";
  scroll_.ShowTop(Top::Chat);
  EXPECT_TRUE(Bar()->IsClassSet("shell-stack-bar--scrolled")) << "over a chat";
  scroll_.SetFirstPageScrolled(false);
  EXPECT_TRUE(Bar()->IsClassSet("shell-stack-bar--scrolled")) << "the first page under the chat sets nothing";
}

} // namespace
} // namespace pbr
