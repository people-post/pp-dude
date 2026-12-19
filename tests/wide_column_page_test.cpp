// The wide layout's detail column shows the shown stack's top (projects/adaptive-layout AL002): a page pushed there
// fills the column beside the list, with its back at its top and its content below that bar; a list's pick (a person
// from the contacts list) has no back, the list being beside it.
// The widths (AL001, AL003), through the host's frame as a window resize reaches it: from 600dp to 763dp the rail is
// beside a stacked column; the Contacts tab is the rail's, so it maps onto the capsule's contacts page and back.

#include "common/runtime/AppRuntime.h"
#include "i18n/LocalizationService.h"
#include "platform/IAssetLocator.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/DocumentLoader.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellHostPorts.h"
#include "view/ShellLayout.h"
#include "view/ViewCatalog.h"
#include "view/ViewSystem.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace pbr {

namespace {

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

class AssetsLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
  }
};

struct Box {
  float left, top, right, bottom;
};

class WideColumnPageTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ASSERT_TRUE(ui::Initialise());
    ASSERT_TRUE(ui::LoadFontFace(Path("fonts/LatoLatin-Regular.ttf")));
    ASSERT_TRUE(ui::LoadFontFace(Path("fonts/Inter-Regular.ttf"), /*fallback_face=*/true));
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    context_ = ui::CreateContext("wide-column-page-test", {1280, 800});
    ASSERT_NE(context_, nullptr);
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(&locator_);
    ViewCatalog::ClearCache();
    host_.Initialize(context_);
    ASSERT_TRUE(host_.RegisterWindowModel(context_));
    document_ = DocumentLoader::LoadFile(context_, Path("samples/window_shell.rml"));
    ASSERT_NE(document_, nullptr);
    host_.State().column_layout = ColumnLayout::Split;
    host_.State().rail = true;
    ShellLayout::SyncColumnLayoutString(host_.State());
    host_.State().titlebar_visible = false;
    host_.RegisterPane({.key = "sidebar", .rml_path = "views/sidebar.rml", .role = PaneRole::Secondary});
    host_.RegisterPane({.key = "contacts", .rml_path = "views/contacts.rml", .role = PaneRole::Secondary});
    host_.RegisterPane(
        {.key = "chat", .rml_path = "views/chat.rml", .role = PaneRole::Primary, .provides_composer = true});
    host_.RegisterPane({.key = "contact_detail", .rml_path = "views/contact_detail.rml"});
    host_.SettleStartupCoverArm();
  }

  void TearDown() override {
    Settle();
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(nullptr);
    ViewCatalog::ClearCache();
    DocumentLoader::CloseActive(context_);
    DataModelHost::Instance().Clear();
    ui::RemoveContext("wide-column-page-test");
    ui::Shutdown();
    ui::SetRenderInterface(nullptr);
  }

  static std::string Path(const char* relative) { return std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative; }

  void Settle() {
    host_.SyncLayout();
    for (int i = 0; i < 4; ++i) {
      AppRuntime::RunUITasks();
      context_->Update();
    }
  }

  ui::Element* Id(const char* id) { return document_->GetElementById(id); }

  /** The window turns `width_dp` wide: the next frame finds it (ShellHost::OnFrame). */
  void Resize(const int width_dp) {
    context_->SetDimensions({width_dp, 800});
    host_.Update(context_);
    Settle();
  }

  /** The tabs the rail or the capsule shows. */
  std::vector<std::string> TabsShown() {
    std::vector<std::string> tabs;
    ui::ElementList found;
    document_->GetElementsByClassName(found, "shell-nav-tab");
    for (ui::Element* tab : found) {
      if (tab->IsVisible() && tab->HasAttribute("tab")) {
        tabs.push_back(tab->GetAttribute<ui::String>("tab", "").c_str());
      }
    }
    return tabs;
  }

  static Box BoxOf(ui::Element* element) {
    const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Border);
    const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Border);
    return {at.x, at.y, at.x + size.x, at.y + size.y};
  }

  /** The column page's back button (null: none). */
  ui::Element* Back() {
    ui::Element* page = Id("shell-column-page");
    return page ? page->QuerySelector(".shell-back-btn") : nullptr;
  }

  NullRender renderer_;
  AssetsLocator locator_;
  ShellHost host_;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
};

} // namespace

TEST_F(WideColumnPageTest, APagePushedOverTheChatFillsTheColumnBesideTheListWithItsBackOnTop) {
  host_.SelectNavTab(NavTab::Sessions);
  host_.OpenChatHere("t1");
  Settle();
  ui::Element* list = Id("shell-nav-content-mount");
  ASSERT_NE(list, nullptr);
  const Box list_box = BoxOf(list);
  ASSERT_NE(Id("pane-chat"), nullptr);
  const Box chat_box = BoxOf(Id("pane-chat"));

  host_.PushTransient({.key = "group_list", .rml_path = "views/group_list.rml"});
  Settle();
  ui::Element* page = Id("shell-column-page");
  ASSERT_NE(page, nullptr);
  EXPECT_NE(list, nullptr) << "the list stays beside";
  const Box column = BoxOf(page);
  EXPECT_GE(column.left, list_box.right - 1.f) << "right of the list";
  EXPECT_NEAR(column.left, chat_box.left, 1.f) << "where the chat was";
  EXPECT_NEAR(column.right, chat_box.right, 1.f);
  EXPECT_NEAR(column.top, chat_box.top, 1.f);
  EXPECT_NEAR(column.bottom, chat_box.bottom, 1.f) << "the column's full height";

  ui::Element* back = Back();
  ASSERT_NE(back, nullptr) << "over the chat: a back";
  const Box back_box = BoxOf(back);
  EXPECT_GE(back_box.left, column.left);
  EXPECT_LT(back_box.top, column.top + 48.f) << "at the column's top";
  ui::Element* body = Id("pane-body-group_list");
  ASSERT_NE(body, nullptr);
  const Box body_box = BoxOf(body);
  EXPECT_GE(body_box.top, BoxOf(back->GetParentNode()).bottom - 1.f) << "the page starts below its bar";
  EXPECT_GE(body_box.left, column.left - 1.f);
  EXPECT_LE(body_box.right, column.right + 1.f);
  EXPECT_NEAR(body_box.bottom, column.bottom, 1.f) << "and fills the rest of the column";
  ui::Element* title = page->QuerySelector(".page-large-title");
  ASSERT_NE(title, nullptr);
  EXPECT_TRUE(title->IsVisible()) << "a split column's page has its large title (a phone's is in the stack bar)";
  EXPECT_NEAR(BoxOf(title).bottom - BoxOf(title).top, 34.f, 1.f);
}

TEST_F(WideColumnPageTest, AListsPickHasNoBackAndStartsAtTheColumnsTop) {
  host_.SelectNavTab(NavTab::Contacts);
  (void)host_.ShowPage({.key = "contact_detail"});
  Settle();
  ui::Element* page = Id("shell-column-page");
  ASSERT_NE(page, nullptr);
  EXPECT_EQ(Back(), nullptr) << "the list is beside it";
  const Box column = BoxOf(page);
  EXPECT_GE(column.left, BoxOf(Id("shell-nav-content-mount")).right - 1.f);
  ui::Element* body = Id("pane-body-contact_detail");
  ASSERT_NE(body, nullptr);
  EXPECT_NEAR(BoxOf(body).top, column.top, 1.f) << "no bar to clear";
  ASSERT_NE(body->GetFirstChild(), nullptr);
  EXPECT_NEAR(body->GetFirstChild()->GetAbsoluteOffset(ui::BoxArea::Content).y, column.top, 1.f)
      << "as the wide pane showed it: no room kept for a bar";
  EXPECT_NEAR(BoxOf(body).bottom, column.bottom, 1.f);
}

TEST_F(WideColumnPageTest, From600To763dpTheRailIsBesideAStackedColumn) {
  Resize(700);
  ASSERT_TRUE(host_.State().rail);
  ASSERT_EQ(host_.State().column_layout, ColumnLayout::Stacked) << "a 636dp column is stacked";
  ui::Element* rail = Id("shell-nav-rail-mount");
  ASSERT_NE(rail, nullptr);
  EXPECT_NEAR(BoxOf(rail).left, 0.f, 1.f);
  EXPECT_NEAR(BoxOf(rail).right, 64.f, 1.f);
  EXPECT_EQ(Id("shell-bottom-chrome"), nullptr) << "no capsule beside the rail";
  EXPECT_EQ(TabsShown(), (std::vector<std::string>{"home", "sessions", "contacts", "me"}));
  EXPECT_EQ(Id("shell-nav-content-mount"), nullptr) << "no list column";

  host_.SelectNavTab(NavTab::Contacts);
  Settle();
  ASSERT_EQ(host_.State().nav_tab, NavTab::Contacts) << "the rail's Contacts tab";
  ui::Element* page = Id("shell-nav-page");
  ASSERT_NE(page, nullptr);
  EXPECT_NEAR(BoxOf(page).left, 64.f, 1.f) << "the list fills the column beside the rail";
  EXPECT_NEAR(BoxOf(page).right, 700.f, 1.f);
  ASSERT_NE(Id("pane-body-contacts"), nullptr);

  host_.ShowPage({.key = "contact_detail"});
  Settle();
  ASSERT_NE(Id("pane-body-contact_detail"), nullptr) << "pushed, one page at a time";
  EXPECT_EQ(Id("shell-column-page"), nullptr);
  const Box pushed = BoxOf(Id("pane-body-contact_detail"));
  EXPECT_NEAR(pushed.left, 64.f, 1.f);
  EXPECT_NEAR(pushed.right, 700.f, 1.f);
  ASSERT_NE(Id("shell-stack-back"), nullptr) << "with the stack's back";
  EXPECT_GE(BoxOf(Id("shell-stack-back")).left, 64.f);
}

TEST_F(WideColumnPageTest, TheLookAndTheLayersFollowTheRailNotTheColumn) {
  // The display picks the look, the window's chrome and what goes over the window (AL008): the rail beside a stacked
  // column (700dp) has the rail's body class and status bar and shows a task as the centred card, as a split does; the
  // capsule shows the page sheet.
  struct Case {
    int width_dp;
    bool rail;
    ColumnLayout column;
  };
  for (const Case c : {Case{500, false, ColumnLayout::Stacked}, Case{700, true, ColumnLayout::Stacked},
                       Case{1000, true, ColumnLayout::Split}}) {
    SCOPED_TRACE(c.width_dp);
    Resize(c.width_dp);
    ASSERT_EQ(host_.State().rail, c.rail);
    ASSERT_EQ(host_.State().column_layout, c.column);
    EXPECT_EQ(document_->IsClassSet("shell-body--rail"), c.rail);
    EXPECT_EQ(document_->IsClassSet("shell-body--capsule"), !c.rail);
    EXPECT_EQ(host_.State().statusbar_visible, c.rail && host_.State().desktop_computer)
        << "the rail's status bar, at any column, with a pointer";

    const int layer = host_.PushLayer({.key = "people_picker", .page_sheet = true, .modal = true});
    Settle();
    const std::string id = std::to_string(layer);
    EXPECT_EQ(Id(("shell-modal-stage-" + id).c_str()) != nullptr, c.rail);
    EXPECT_EQ(Id(("shell-page-sheet-" + id).c_str()) != nullptr, !c.rail);
    EXPECT_EQ(document_->IsClassSet("shell-body--modal"), c.rail);
    host_.CloseLayer(layer);
    Settle();
  }
}

TEST_F(WideColumnPageTest, TheStatusBarRunsUnderTheHomeIndicatorAndTheColumnEndsAboveIt) {
  // A tablet with the rail and a pointer: the bar owns the screen's bottom edge, its content above the home indicator
  // (20dp here), and the column above the bar takes no inset of its own. A keyboard covers the bar: the column lifts
  // above it alone.
  host_.State().desktop_computer = true; // the pointer
  Resize(1000);
  ASSERT_TRUE(host_.State().statusbar_visible);
  host_.State().safe_area_bottom_dp = 20;
  Settle();
  ui::Element* bar = Id("shell-statusbar");
  ASSERT_NE(bar, nullptr);
  EXPECT_NEAR(BoxOf(bar).bottom, 800.f, 1.f);
  EXPECT_NEAR(BoxOf(bar).top, 800.f - 44.f, 1.f) << "24dp of bar over the 20dp inset";
  EXPECT_NEAR(BoxOf(Id("shell-root")).bottom, 800.f - 44.f, 1.f);

  host_.State().safe_area_bottom_dp = 300; // a keyboard
  Settle();
  EXPECT_NEAR(BoxOf(Id("shell-root")).bottom, 500.f, 1.f) << "the keyboard alone, no bar between";
}

TEST_F(WideColumnPageTest, TheRailsContactsTabMapsOntoTheCapsulesContactsPageAndBack) {
  Resize(390);
  EXPECT_EQ(TabsShown(), (std::vector<std::string>{"home", "sessions", "me"})) << "the capsule's three";
  Resize(700);
  host_.SelectNavTab(NavTab::Contacts);
  const int person = host_.ShowPage({.key = "contact_detail"});
  Settle();

  Resize(390);
  ASSERT_FALSE(host_.State().rail);
  EXPECT_EQ(host_.State().nav_tab, NavTab::Sessions) << "the capsule has no Contacts tab";
  EXPECT_EQ(Id("shell-nav-rail-mount"), nullptr) << "nor a capsule over the contacts page (NV008)";
  const std::vector<NavEntry>& chats = ShellLayout::Stack(host_.State()).Entries();
  ASSERT_EQ(chats.size(), 2u);
  EXPECT_EQ(chats[0].page.spec.key, "contacts") << "the list pushed on Chats";
  EXPECT_EQ(chats[1].page.id, person) << "the person over it, the same page";

  Resize(700);
  ASSERT_TRUE(host_.State().rail);
  EXPECT_EQ(host_.State().nav_tab, NavTab::Contacts) << "the Contacts tab again";
  EXPECT_TRUE(ShellLayout::StackOf(host_.State(), NavTab::Sessions).Empty());
  ASSERT_NE(ShellLayout::Stack(host_.State()).TopPage(), nullptr);
  EXPECT_EQ(ShellLayout::Stack(host_.State()).TopPage()->id, person);

  Resize(1280);
  EXPECT_EQ(host_.State().column_layout, ColumnLayout::Split);
  EXPECT_EQ(host_.State().nav_tab, NavTab::Contacts) << "split: the tab is the same";
  EXPECT_EQ(ShellLayout::ColumnKey(host_.State()), "contact_detail") << "beside the list";
}

// ShellHost::Initialize starts from a fresh state: the computer flag the link pages and the views' pointer words read
// is set again there (it was the constructor's alone, so the app always had it false).
TEST_F(WideColumnPageTest, TheHostKnowsItIsOnAComputerOnceSetUp) {
  EXPECT_EQ(host_.State().desktop_computer, ViewOnDesktop());
}

} // namespace pbr
