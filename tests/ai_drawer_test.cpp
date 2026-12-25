// DEV/PLAN-minimal-nav.md B / C: the phone's AI conversation list is a drawer from the left on the AI page. Its open
// paths, its close paths and resets, the drag that opens it, and (with the real view mounted) its rows' swipes.
#include "common/runtime/AppRuntime.h"
#include "i18n/LocalizationService.h"
#include "platform/IAssetLocator.h"
#include "view/CallChromeSync.h"
#include "view/chat/AiDrawerCount.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellCallChromePorts.h"
#include "view/shell/ShellDrawerOpenGesture.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellLayoutRml.h"
#include "view/DataEvent.h"
#include "view/ShellLayout.h"
#include "view/ViewCatalog.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace pbr {
namespace {

bool Has(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

// RequestSyncLayout / RemountAiDrawer queue UI tasks that hold the host; kept to the end of the process (see
// shell_host_test.cpp).
ShellHost& KeptHost() {
  static std::vector<std::unique_ptr<ShellHost>> hosts;
  return *hosts.emplace_back(std::make_unique<ShellHost>());
}

ShellHost& PhoneHost(const NavTab tab = NavTab::Home) {
  ShellHost& host = KeptHost();
  host.State().column_layout = ColumnLayout::Stacked;
  host.State().rail = false;
  ShellLayout::SyncColumnLayoutString(host.State());
  host.SelectNavTab(tab);
  return host;
}

ShellHost& PhoneHostWithDrawerOpen() {
  ShellHost& host = PhoneHost();
  host.OpenAiDrawer();
  EXPECT_TRUE(host.State().ai_drawer_open);
  return host;
}

// --- open / close / resets (state) ------------------------------------------------------------------------------

TEST(AiDrawerTest, OpensAndCloses) {
  ShellHost& host = PhoneHost();
  EXPECT_TRUE(host.HomeRootShown());
  host.OpenAiDrawer();
  EXPECT_TRUE(host.State().ai_drawer_open);
  EXPECT_FALSE(host.HomeRootShown()) << "the drawer is over the AI page";
  host.OpenAiDrawer();
  EXPECT_TRUE(host.State().ai_drawer_open);
  host.CloseAiDrawer();
  EXPECT_FALSE(host.State().ai_drawer_open);
  EXPECT_TRUE(host.HomeRootShown());
}

TEST(AiDrawerTest, ASecondTapOnAiDoesNotOpenIt) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OnNavTabClicked("home");
  EXPECT_FALSE(host.State().ai_drawer_open) << "the first tap goes to the AI page";
  host.OnNavTabClicked("home");
  EXPECT_FALSE(host.State().ai_drawer_open) << "a second tap stays on the AI page";
  host.OpenAiDrawer();
  EXPECT_TRUE(host.State().ai_drawer_open);
}

TEST(AiDrawerTest, ResetsOnATabPick) {
  for (const NavTab tab : {NavTab::Home, NavTab::Sessions, NavTab::Me}) { // a phone's tabs: Contacts is a page
    ShellHost& host = PhoneHostWithDrawerOpen();
    host.SelectNavTab(tab);
    EXPECT_FALSE(host.State().ai_drawer_open) << ShellLayout::NavTabString(tab);
  }
}

TEST(AiDrawerTest, ResetsWhenAChatOverlayOpens) {
  ShellHost& host = PhoneHostWithDrawerOpen();
  host.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  host.OpenChatHere("chat-1");
  EXPECT_FALSE(host.State().ai_drawer_open);
  EXPECT_TRUE(ShellLayout::ChatOpen(host.State()));
}

TEST(AiDrawerTest, ResetsWhenAPageOrALayerIsPushed) {
  ShellHost& pushed = PhoneHostWithDrawerOpen();
  pushed.PushTransient({.key = "contact_detail"});
  EXPECT_FALSE(pushed.State().ai_drawer_open) << "a pushed page";

  ShellHost& layered = PhoneHostWithDrawerOpen();
  layered.PushLayer({.key = "new_chat", .page_sheet = true});
  EXPECT_FALSE(layered.State().ai_drawer_open) << "a layer";
}

TEST(AiDrawerTest, ResetsWhenARingOrTheCallScreenRises) {
  ShellHost& ring = PhoneHostWithDrawerOpen();
  CallChromeSnapshot ringing;
  ringing.ring.active = true;
  ring.ApplyCallChromeSnapshot(ringing, CallChromeUpdate::Remount);
  EXPECT_FALSE(ring.State().ai_drawer_open) << "an incoming call";

  ShellHost& call = PhoneHostWithDrawerOpen();
  CallChromeSnapshot screen;
  screen.in_progress.active = true;
  screen.in_progress.mode = CallChromeMode::Expanded;
  call.ApplyCallChromeSnapshot(screen, CallChromeUpdate::Remount);
  EXPECT_FALSE(call.State().ai_drawer_open) << "the call screen";

  ShellHost& chip = PhoneHostWithDrawerOpen();
  CallChromeSnapshot minimised;
  minimised.in_progress.active = true;
  minimised.in_progress.mode = CallChromeMode::Minimized;
  chip.ApplyCallChromeSnapshot(minimised, CallChromeUpdate::Remount);
  EXPECT_TRUE(chip.State().ai_drawer_open) << "the minimised call chip leaves the page usable";
}

TEST(AiDrawerTest, TheDesktopNeverHasIt) {
  ShellHost& desktop = KeptHost();
  desktop.SelectNavTab(NavTab::Home);
  ASSERT_EQ(desktop.State().column_layout, ColumnLayout::Split);
  desktop.OpenAiDrawer();
  EXPECT_FALSE(desktop.State().ai_drawer_open);
  desktop.OnNavTabClicked("home");
  EXPECT_FALSE(desktop.State().ai_drawer_open);

  ShellState state;
  state.column_layout = ColumnLayout::Split;
  state.rail = true;
  state.nav_tab = NavTab::Home;
  state.ai_drawer_open = true; // even if set
  EXPECT_TRUE(ShellLayoutRml(state, false, "").AiDrawer().empty());
  EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").ShellRoot(), "shell-drawer-layer"));
}

TEST(AiDrawerTest, TheSystemBackClosesTheDrawerAndNothingElse) {
  ShellHost& host = PhoneHost();
  host.PushTransient({.key = "contact_detail"}); // a page under the drawer
  host.OpenAiDrawer();
  ASSERT_TRUE(host.State().ai_drawer_open);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(host.State().ai_drawer_open);
  EXPECT_TRUE(ShellLayout::Stack(host.State()).HasPages()) << "only the drawer";
  EXPECT_EQ(host.State().nav_tab, NavTab::Home);
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages()) << "the next back goes on down the order";
  EXPECT_FALSE(host.HandleDismiss()) << "then the platform's (minimise)";
}

// Its ✕ and its scrim slide it out first (Slide::Drawer) and close it when the slide is done; anything that closes it
// at once meanwhile (a tab, a chat, a ring) closes it, and the next back is not held up by the slide it cut short.
TEST(AiDrawerTest, ItsCloseAndScrimSlideItOutFirst) {
  ShellHost& host = PhoneHostWithDrawerOpen();
  EXPECT_TRUE(host.RequestDismiss(DismissStyle::Animated, DismissTarget::AiDrawer));
  EXPECT_TRUE(host.State().ai_drawer_open) << "still there while it slides out";
  host.SelectNavTab(NavTab::Sessions);
  EXPECT_FALSE(host.State().ai_drawer_open) << "a tab closes it at once";
  host.PushTransient({.key = "contact_detail"});
  EXPECT_TRUE(host.HandleDismiss());
  EXPECT_FALSE(ShellLayout::Stack(host.State()).HasPages()) << "the cut-short slide holds no back up";
}

// --- markup ---------------------------------------------------------------------------------------------------

TEST(AiDrawerTest, TheLayerIsAboveTheTabBarWithAScrimThatCloses) {
  ShellState state;
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  state.nav_tab = NavTab::Home;
  EXPECT_TRUE(ShellLayoutRml(state, false, "").AiDrawer().empty()) << "closed";
  state.ai_drawer_open = true;
  const std::string layer = ShellLayoutRml(state, false, "").AiDrawer();
  EXPECT_TRUE(Has(layer, "<div class=\"shell-layer shell-layer-compact shell-drawer-layer\" data-model=\"window\">"));
  EXPECT_TRUE(Has(layer, "<div class=\"shell-scrim shell-drawer-scrim\" data-event-click=\"close_ai_drawer()\">"));
  EXPECT_TRUE(Has(layer, "id=\"shell-ai-drawer-mount\""));
  const std::string root = ShellLayoutRml(state, false, "").ShellRoot();
  EXPECT_TRUE(Has(root, "id=\"shell-ai-drawer-host\"")) << "the drawer's own host, filled apart from the root";
  EXPECT_TRUE(Has(root, "id=\"shell-bottom-chrome\"")) << "the tab bar stays, under the scrim";
  EXPECT_EQ(ShellLayout::CompactTabBarDp(state), ShellConfig{}.compact_nav_height_dp);
}

// Its bar is the chat's in the stack bar (chat_bar.rml, projects/nav-stacks § 3); the shell's chrome is its material.
TEST(AiDrawerTest, AnAiConversationsBarHasANewConversationButton) {
  ShellState state;
  state.column_layout = ColumnLayout::Stacked;
  state.rail = false;
  state.nav_tab = NavTab::Home;
  ShellLayout::Stack(state).OpenChat();
  EXPECT_EQ(ViewCatalog::BarKey(ShellLayout::StackBarView(state, ShellLayout::Stack(state).Top())), "chat_bar");
  EXPECT_FALSE(Has(ShellLayoutRml(state, false, "").ShellRoot(), "new_chat()"));
  const std::string bar = ViewCatalog::LoadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/views/chat_bar.rml");
  EXPECT_TRUE(Has(bar, "<div class=\"stack-bar-items row only-narrow\" data-if=\"thread_is_ai\">"))
      << "the stack bar's; a split has the AI list's own";
  EXPECT_TRUE(Has(bar, "data-model=\"shell\" data-event-click=\"new_chat()\""));
}

// --- the drag that opens it -------------------------------------------------------------------------------------

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 0; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

class ContextTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    context_ = ui::CreateContext("ai-drawer-test", {400, 800});
    ASSERT_NE(context_, nullptr);
  }

  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext("ai-drawer-test");
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  void Press(const int x, const int y) {
    context_->ProcessMouseMove(x, y, 0);
    context_->ProcessMouseButtonDown(0, 0);
  }

  void Drag(const int from_x, const int from_y, const int to_x, const int to_y) {
    Press(from_x, from_y);
    const int steps = 10;
    for (int i = 1; i <= steps; ++i) {
      context_->ProcessMouseMove(from_x + (to_x - from_x) * i / steps, from_y + (to_y - from_y) * i / steps, 0);
      context_->Update();
    }
    context_->ProcessMouseButtonUp(0, 0);
    context_->Update();
  }

  void Tap(ui::Element* element) {
    ASSERT_NE(element, nullptr);
    const ui::Vector2f at =
        element->GetAbsoluteOffset(ui::BoxArea::Border) + element->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    context_->ProcessMouseMove(static_cast<int>(at.x), static_cast<int>(at.y), 0);
    context_->ProcessMouseButtonDown(0, 0);
    context_->ProcessMouseButtonUp(0, 0);
    context_->Update();
  }

  NullRender renderer_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
};

constexpr const char* kPageRml = R"(<rml><head><style>
body { display: block; width: 400px; height: 800px; margin: 0; }
div, p, textarea, button { display: block; }
#page { width: 400px; height: 800px; }
#home-composer-mount { height: 80px; }
.home-suggestions { height: 40px; }
#plain { height: 400px; }
</style></head><body><div id="page">
<div id="home-composer-mount"><div class="prompt-composer" style="height: 60px; width: 380px;"></div></div>
<div class="home-suggestions"><button id="chip" style="height: 32px; width: 100px;"></button></div>
<div id="plain"></div>
</div></body></rml>)";

class DrawerOpenGestureTest : public ContextTest {
protected:
  void SetUp() override {
    ContextTest::SetUp();
    document_ = context_->LoadDocumentFromMemory(kPageRml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    gesture_.Attach(
        document_->GetElementById("page"), context_, {}, [this]() { return can_open_; }, [this]() { ++opened_; });
  }

  void TearDown() override {
    gesture_.Detach();
    ContextTest::TearDown();
  }

  ui::ElementDocument* document_ = nullptr;
  ShellDrawerOpenGesture gesture_;
  bool can_open_ = true;
  int opened_ = 0;
};

// The plain area of the page (the composer is 0-80, the chips 80-120).
constexpr int kPlainY = 300;

TEST(DrawerOpenRule, MoreThanSixtyDpToTheRightAndMoreSidewaysThanNot) {
  EXPECT_FALSE(ShellDrawerOpenGesture::Opens(59.f, 0.f));
  EXPECT_FALSE(ShellDrawerOpenGesture::Opens(60.f, 0.f));
  EXPECT_TRUE(ShellDrawerOpenGesture::Opens(61.f, 0.f));
  EXPECT_TRUE(ShellDrawerOpenGesture::Opens(80.f, -40.f));
  EXPECT_FALSE(ShellDrawerOpenGesture::Opens(80.f, 80.f)) << "as much up or down as across";
  EXPECT_FALSE(ShellDrawerOpenGesture::Opens(-120.f, 0.f)) << "leftward";
}

TEST_F(DrawerOpenGestureTest, FiftyNineDpDoesNotOpenSixtyOneDoes) {
  ASSERT_EQ(context_->GetDensityIndependentPixelRatio(), 1.f);
  Drag(50, kPlainY, 109, kPlainY);
  EXPECT_EQ(opened_, 0) << "59dp";
  Drag(50, kPlainY, 111, kPlainY);
  EXPECT_EQ(opened_, 1) << "61dp";
}

TEST_F(DrawerOpenGestureTest, AMostlyVerticalDragDoesNotOpen) {
  Drag(50, 200, 130, 600);
  EXPECT_EQ(opened_, 0);
  Drag(250, kPlainY, 50, kPlainY);
  EXPECT_EQ(opened_, 0) << "leftward";
}

TEST_F(DrawerOpenGestureTest, NotWhenThePageSaysNo) {
  can_open_ = false; // the drawer already open, or a chat overlay over the AI page (ShellHost::HomeRootShown)
  Drag(50, kPlainY, 200, kPlainY);
  EXPECT_EQ(opened_, 0);
}

TEST_F(DrawerOpenGestureTest, NotFromTheComposerOrTheChips) {
  Drag(20, 30, 200, 30);
  EXPECT_EQ(opened_, 0) << "the composer";
  Drag(20, 96, 200, 96);
  EXPECT_EQ(opened_, 0) << "the chips";
  Drag(20, kPlainY, 200, kPlainY);
  EXPECT_EQ(opened_, 1) << "the page itself";
}

namespace {
class CountClicks : public ui::EventListener {
public:
  void ProcessEvent(ui::Event&) override { ++count; }
  int count = 0;
};
} // namespace

// The click that ends the drag which opened the drawer is swallowed however long the drag took, and only that one.
TEST_F(DrawerOpenGestureTest, ASlowDragStillSwallowsItsOwnClickAndOnlyThat) {
  ui::Element* plain = document_->GetElementById("plain");
  ASSERT_NE(plain, nullptr);
  CountClicks clicks;
  plain->AddEventListener(ui::EventId::Click, &clicks);

  Press(50, kPlainY);
  for (int i = 1; i <= 10; ++i) {
    context_->ProcessMouseMove(50 + 8 * i, kPlainY, 0);
    context_->Update();
  }
  ASSERT_EQ(opened_, 1);
  std::this_thread::sleep_for(std::chrono::milliseconds(400)); // the finger stays down well past the old window
  context_->ProcessMouseButtonUp(0, 0);
  context_->Update();
  EXPECT_EQ(clicks.count, 0) << "the drag's own click is swallowed";

  Tap(plain);
  EXPECT_EQ(clicks.count, 1) << "a later, unrelated click is not";
  plain->RemoveEventListener(ui::EventId::Click, &clicks);
}

TEST(AiDrawerTest, TheDragIsOfferedOnlyOnTheBareAiPage) {
  // ShellHost asks HomeRootShown (and that the page is the minimal one) before the drag may open the drawer.
  ShellHost& open = PhoneHostWithDrawerOpen();
  EXPECT_FALSE(open.HomeRootShown()) << "already open";
  ShellHost& chat = PhoneHost();
  chat.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
  chat.OpenChatHere("chat-1");
  EXPECT_FALSE(chat.HomeRootShown()) << "a chat over the AI page";
  EXPECT_FALSE(PhoneHost(NavTab::Sessions).HomeRootShown()) << "not the AI page";
}

std::string ReadAsset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

// --- the real shell and the real ai_drawer view -------------------------------------------------------------------

class AssetsLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
  }
};

// The shell's geometry, enough for the hit tests: the drawer 86% wide, 60px rows whose swipe buttons sit outside them.
// No chat model is bound here, so the parts its `ai_mode` hides (the AI mode's bar and labels) are hidden by a rule.
constexpr const char* kShellRml = R"(<rml><head><style>
body { display: block; width: 400px; height: 800px; margin: 0; }
div, p, button, span { display: block; }
#shell-root { position: absolute; top: 0; left: 0; width: 400px; height: 800px; }
.shell-layer { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
.shell-drawer-host { position: absolute; top: 0; left: 0; right: 0; bottom: 0; z-index: 28; pointer-events: none; }
.shell-drawer-host .shell-layer { pointer-events: auto; }
.shell-scrim { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
.shell-drawer { position: absolute; top: 0; left: 0; bottom: 0; width: 86%; }
.shell-drawer-body { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
.ai-drawer-head { height: 44px; }
#ai-list-sessions { height: 600px; overflow-x: hidden; }
.sidebar-session { position: relative; height: 60px; }
.session-swipe { display: none; }
.sidebar-session.session-swipe-shown .session-swipe { display: flex; flex-direction: row; position: absolute; top: 0; bottom: 0; }
.session-swipe--end { left: 100%; }
.session-swipe--start { right: 100%; }
.session-swipe-btn { width: 74px; height: 60px; }
#home-landing { height: 500px; }
.prompt-ai-mode, .prompt-composer-label--ai { display: none; }
</style></head><body><input id="probe" type="text" style="width: 100px; height: 20px;"/>
<div id="shell-root"></div><div id="shell-statusbar-strip" class="shell-statusbar-strip"></div>
<div id="shell-home-indicator-strip" class="shell-home-indicator-strip"></div></body></rml>)";

SessionDisplayRow AiRow(const char* id, const char* title) {
  SessionDisplayRow row;
  row.id = id;
  row.title = title;
  row.kind = "ai";
  return row;
}

class ShellDrawerTest : public ContextTest {
protected:
  void SetUp() override {
    ContextTest::SetUp();
    // A fresh UI queue: tasks other tests left behind hold objects that are gone.
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(&locator_);
    ViewCatalog::ClearCache();
    host_.Initialize(context_);
    ASSERT_TRUE(host_.RegisterWindowModel(context_));
    shell_.ai_sessions = {AiRow("ai1", "First"), AiRow("ai2", "Second")};
    ASSERT_TRUE(DataModelHost::Instance().Register(context_, "shell", [this](ui::DataModelConstructor& ctor) {
      BindChatShellState(ctor, shell_);
      // As ChatController: an AI conversation picked opens the chat overlay over the AI page.
      ctor.BindEventCallback("select_thread", DataEvent<std::string>([this](const std::string& id) {
                               selected_ = id;
                               host_.OpenChatHere("chat-1");
                               attached_after_pick_ = host_.AiDrawerRowSwipesAttached();
                             }));
      ctor.BindEventCallback("toggle_archived_ai", DataEvent([] {}));
      ctor.BindEventCallback("new_chat", DataEvent([] {}));
    }));
    host_.SetOnSessionSwipeAction([this](const std::string& thread_id, const SessionSwipeAction action) {
      actions_.push_back(thread_id + ":" + std::to_string(static_cast<int>(action)));
    });
    document_ = context_->LoadDocumentFromMemory(kShellRml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    host_.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
    host_.State().column_layout = ColumnLayout::Stacked;
    host_.State().rail = false;
    ShellLayout::SyncColumnLayoutString(host_.State());
    host_.SelectNavTab(NavTab::Home);
    host_.SyncLayout();
    Settle();
  }

  void TearDown() override {
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(nullptr);
    ViewCatalog::ClearCache();
    ContextTest::TearDown();
  }

  /** The next UI turns (the deferred remounts), then a layout pass. */
  void Settle() {
    for (int i = 0; i < 3; ++i) {
      AppRuntime::RunUITasks();
      context_->Update();
    }
  }

  ui::Element* ById(const char* id) const { return document_->GetElementById(id); }

  ui::Element* Row(const char* session_id) const {
    ui::Element* list = ById("ai-list-sessions");
    if (!list) {
      return nullptr;
    }
    ui::ElementList rows;
    list->GetElementsByClassName(rows, "sidebar-session");
    for (ui::Element* row : rows) {
      if (row->GetAttribute("session-id", ui::String()) == session_id) {
        return row;
      }
    }
    return nullptr;
  }

  AssetsLocator locator_;
  ShellHost host_;
  ChatShellState shell_;
  ui::ElementDocument* document_ = nullptr;
  std::string selected_;
  bool attached_after_pick_ = true;
  std::vector<std::string> actions_;
};

TEST_F(ShellDrawerTest, TheRealViewMountsAndItsRowsSwipe) {
  EXPECT_EQ(ById("shell-ai-drawer-mount"), nullptr) << "closed: nothing in the host";
  host_.OpenAiDrawer();
  Settle();
  ASSERT_NE(ById("shell-ai-drawer-mount"), nullptr);
  ASSERT_NE(ById("ai-list-sessions"), nullptr) << "the ai_drawer view is mounted";
  EXPECT_TRUE(host_.AiDrawerRowSwipesAttached());
  ui::Element* row = Row("ai1");
  ASSERT_NE(row, nullptr);
  ASSERT_NE(Row("ai2"), nullptr);

  // A left swipe on the first row shows its actions; More gets its tap (ChatController opens the action sheet).
  const ui::Vector2f top_left = row->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = row->GetBox().GetSize(ui::BoxArea::Border);
  const int y = static_cast<int>(top_left.y + size.y * 0.5f);
  const int right = static_cast<int>(top_left.x + size.x);
  Drag(right - 14, y, right - 14 - 222, y);
  ASSERT_TRUE(row->IsClassSet("session-swipe-shown"));
  ui::ElementList more;
  row->QuerySelectorAll(more, "[swipe-action=more]");
  ASSERT_EQ(more.size(), 1u);
  Tap(more.front());
  EXPECT_EQ(actions_, std::vector<std::string>{"ai1:" + std::to_string(static_cast<int>(SessionSwipeAction::More))});
}

// Owner 2026-11-14 (mockup 43, option 4): the phone drawer is the history list only. No avatar, name or link status
// (Settings is the bottom bar's segment; the chat page shows the link status); the list's end spacer ends the list.
TEST_F(ShellDrawerTest, TheDrawerHasNoMeBlockAndTheListEndsIt) {
  host_.OpenAiDrawer();
  Settle();
  EXPECT_EQ(ById("ai-drawer-me"), nullptr);
  ASSERT_NE(ById("ai-list-sessions"), nullptr);
  ui::Element* mount = ById("shell-ai-drawer-mount");
  ASSERT_NE(mount, nullptr);
  for (const char* cls :
       {"ai-drawer-me", "ai-drawer-me-avatar", "ai-drawer-me-name", "ai-drawer-me-link", "link-dot"}) {
    ui::ElementList found;
    mount->GetElementsByClassName(found, cls);
    EXPECT_TRUE(found.empty()) << cls;
  }
  const std::string rml = ReadAsset("views/ai_list.rml");
  EXPECT_FALSE(Has(rml, "ai-drawer-me"));
  EXPECT_FALSE(Has(rml, "profile_nickname"));
  EXPECT_FALSE(Has(rml, "chats_link_"));
  const size_t list = rml.find("id=\"ai-list-sessions\"");
  const size_t spacer = rml.find("id=\"ai-drawer-list-end\"");
  ASSERT_NE(list, std::string::npos);
  ASSERT_NE(spacer, std::string::npos);
  EXPECT_LT(list, spacer);
  EXPECT_EQ(rml.find("<button", spacer), std::string::npos) << "nothing after the list's end spacer but closers";
}

// Owner 2026-11-14 (mockup 44 section 10, suggestion 2, lower strip): a frosted strip at the drawer's bottom, 40dp plus
// the home indicator, no line on top, the list scrolling under it, one small grey count line in it. Built like the
// other frosted bars: a material element without children and a text sibling.
TEST(AiDrawerStripTest, TheCountLineIsTheWholeListsNotTheSearchsAndEmptyWhenThereAreNone) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  for (const char* language : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(language);
    const bool en = std::string(language) == "en";
    EXPECT_EQ(AiDrawerCountLabel(0), "") << "empty history: nothing in the strip";
    EXPECT_EQ(AiDrawerCountLabel(1), en ? "1 conversation" : "共 1 个对话");
    EXPECT_EQ(AiDrawerCountLabel(23), en ? "23 conversations" : "共 23 个对话");
    // The archived view says what it counts.
    EXPECT_EQ(AiDrawerCountLabel(0, true), "");
    EXPECT_EQ(AiDrawerCountLabel(1, true), en ? "1 archived conversation" : "共 1 个已归档对话");
    EXPECT_EQ(AiDrawerCountLabel(23, true), en ? "23 archived conversations" : "共 23 个已归档对话");
  }
  LocalizationService::Instance().SetPreferredLanguage("en");
  // A search narrows ai_sessions, not the count: ApplySessionList passes the unfiltered row count.
  std::ifstream source(std::filesystem::path(PP_SOURCE_DIR) / "src/present/chat/ChatController.cpp");
  std::stringstream text;
  text << source.rdbuf();
  const std::string controller = text.str();
  const size_t count = controller.find("AiDrawerCountLabel(list.ai_rows.size(), list.showing_archived_ai)");
  const size_t filter = controller.find("const std::string ai_query = LowerAscii(shell_.ai_sessions_query.c_str());");
  ASSERT_NE(count, std::string::npos);
  ASSERT_NE(filter, std::string::npos);
  EXPECT_LT(count, filter) << "taken before any filtering";
  EXPECT_EQ(controller.find("AiDrawerCountLabel(shell_.ai_sessions.size())"), std::string::npos);
}

TEST(AiDrawerStripTest, TheStripIsAChildlessMaterialWithATextSiblingAndNothingTappable) {
  const std::string rml = ReadAsset("views/ai_list.rml");
  const size_t list_end = rml.find("id=\"ai-drawer-list-end\"");
  const size_t strip = rml.find("<div class=\"ai-drawer-strip only-narrow\" id=\"ai-drawer-strip\"></div>");
  const size_t count = rml.find("id=\"ai-drawer-count\"");
  ASSERT_NE(strip, std::string::npos) << "the material element has no children (the engine draws no blur otherwise)";
  ASSERT_NE(count, std::string::npos);
  EXPECT_LT(list_end, strip);
  EXPECT_LT(strip, count);
  EXPECT_NE(rml.find("{{ai_sessions_count_label}}"), std::string::npos);
  EXPECT_EQ(rml.find("data-event-click", strip), rml.find("data-event-click", count)) << "no event on the strip";
  EXPECT_EQ(rml.find("data-event-click", count), std::string::npos);
  EXPECT_FALSE(Has(rml, "\"you\"")) << "the stale comment about the removed row is gone";
  const std::string css = ReadAsset("themes/components.rcss");
  EXPECT_TRUE(Has(css, ".ai-drawer-strip {\n  position: absolute;"));
  const std::string colors = ReadAsset("themes/colors.rcss.tmpl");
  EXPECT_TRUE(Has(colors,
                  ".shell-drawer--frost .ai-drawer-strip {\n  background-color: {{bg-chrome-blur}};\n  "
                  "backdrop-filter: blur(20px);"))
      << "the same frosted look as the top bar, following the Transparency setting";
  EXPECT_TRUE(Has(colors, ".ai-drawer-strip {\n  background-color: {{bg-chrome}};\n}"))
      << "solid with Transparency off, no line on top";
}

TEST_F(ShellDrawerTest, TheStripAndTheListsEndSpacerAreFortyDpPlusTheHomeIndicator) {
  host_.State().safe_area_bottom_dp = 34;
  host_.SyncLayout();
  host_.OpenAiDrawer();
  Settle();
  ui::Element* strip = ById("ai-drawer-strip");
  ui::Element* end = ById("ai-drawer-list-end");
  ui::Element* count = ById("ai-drawer-count");
  ASSERT_NE(strip, nullptr);
  ASSERT_NE(end, nullptr);
  ASSERT_NE(count, nullptr);
  const float expected_strip = strip->GetBox().GetSize(ui::BoxArea::Border).y;
  EXPECT_FLOAT_EQ(end->GetBox().GetSize(ui::BoxArea::Border).y, expected_strip) << "the last row scrolls clear";
  EXPECT_GE(expected_strip, 40.f);
}

TEST_F(ShellDrawerTest, APickedConversationClosesTheDrawerAndOpensOverTheAiPage) {
  host_.OpenAiDrawer();
  Settle();
  ASSERT_TRUE(host_.AiDrawerRowSwipesAttached());
  Tap(Row("ai2"));
  EXPECT_EQ(selected_, "ai2");
  EXPECT_FALSE(attached_after_pick_) << "the rows' swipes are let go inside the pick";
  EXPECT_FALSE(host_.State().ai_drawer_open);
  EXPECT_EQ(host_.State().nav_tab, NavTab::Home) << "an AI conversation stays on the AI page";
  Settle();
  EXPECT_EQ(ById("ai-list-sessions"), nullptr) << "the drawer is gone";
  EXPECT_NE(ById("shell-chat-overlay"), nullptr) << "the conversation is open";
  EXPECT_FALSE(host_.AiDrawerRowSwipesAttached());
}

// The stack bar holds the shown page's items (projects/nav-stacks § 3, ShellHost::MountStackBarBlocks): Home's menu on
// its first page; a chat opened over it takes the top slot and Home's items wait in the one under it, to fade back in
// on the way back.
TEST_F(ShellDrawerTest, TheStackBarHoldsTheShownPagesItemsAndTheOnesUnderIt) {
  ui::Element* top = ById("shell-stack-block");
  ui::Element* under = ById("shell-stack-block-under");
  ASSERT_NE(top, nullptr);
  ASSERT_NE(under, nullptr);
  const auto holds = [](ui::Element* slot, const char* cls) {
    ui::ElementList found;
    slot->GetElementsByClassName(found, cls);
    return !found.empty();
  };
  EXPECT_EQ(top->GetAttribute<ui::String>("mounted-bar", ""), "home_bar");
  ASSERT_TRUE(holds(top, "home-drawer-btn"));
  EXPECT_EQ(under->GetNumChildren(), 0) << "nothing under a first page";
  ui::ElementList menu;
  top->GetElementsByClassName(menu, "home-drawer-btn");
  // A click (this document's stylesheet gives the button no box; StackBarLayoutTest taps it where it sits).
  menu.front()->DispatchEvent(ui::EventId::Click, {});
  context_->Update();
  EXPECT_TRUE(host_.State().ai_drawer_open) << "the bar's menu opens the drawer";
  host_.CloseAiDrawer();
  Settle();

  host_.OpenChatHere("chat-1");
  Settle();
  top = ById("shell-stack-block");
  under = ById("shell-stack-block-under");
  EXPECT_FALSE(holds(top, "home-drawer-btn")) << "the chat's";
  EXPECT_EQ(under->GetAttribute<ui::String>("mounted-bar", ""), "home_bar");
  EXPECT_TRUE(holds(under, "home-drawer-btn")) << "Home's, under it";

  ASSERT_TRUE(host_.HandleDismiss());
  Settle();
  top = ById("shell-stack-block");
  under = ById("shell-stack-block-under");
  EXPECT_TRUE(holds(top, "home-drawer-btn")) << "back on Home's first page";
  EXPECT_EQ(under->GetNumChildren(), 0);
}

TEST_F(ShellDrawerTest, OpeningLetsGoOfTheKeyboard) {
  ui::Element* probe = ById("probe");
  ASSERT_NE(probe, nullptr);
  probe->Focus();
  host_.State().safe_area_bottom_dp = 300; // the keyboard is up
  ASSERT_EQ(context_->GetFocusElement(), probe);
  host_.OpenAiDrawer();
  EXPECT_NE(context_->GetFocusElement(), probe) << "the field let go";
  EXPECT_EQ(host_.State().safe_area_bottom_dp, 0) << "the keyboard's inset is dropped";
  EXPECT_TRUE(host_.State().ai_drawer_open);
}

TEST_F(ShellDrawerTest, ADragAcrossTheAiPageOpensIt) {
  ui::Element* landing = ById("home-landing");
  ASSERT_NE(landing, nullptr) << "home.rml's minimal block";
  ASSERT_TRUE(landing->IsClassSet("home-landing--minimal"));
  const ui::Vector2f at = landing->GetAbsoluteOffset(ui::BoxArea::Border);
  // Below the composer and the chips, at the bottom of the block. This fixture has no chat model, so the composer's
  // hidden parts (the 50dp voice bar, the second mic) show and their stack runs down over the block's foot: take the
  // composer out of the layout, the press is meant for the page's empty space.
  if (ui::Element* composer = ById("home-composer-mount")) {
    composer->SetProperty("display", "none");
    context_->Update();
  }
  const int y = static_cast<int>(at.y + landing->GetBox().GetSize(ui::BoxArea::Border).y - 10.f);
  Drag(30, y, 130, y);
  EXPECT_TRUE(host_.State().ai_drawer_open);
  Settle();
  EXPECT_NE(ById("ai-list-sessions"), nullptr);
}

// The phone's status-bar strip takes the colour of the page under it: one class per surface (colors.rcss.tmpl), so the
// top inset does not end in a line over the grouped Me page or the full-screen New chat / Add contact pages.
TEST_F(ShellDrawerTest, TheStatusStripNamesThePageUnderIt) {
  ui::Element* strip = ById("shell-statusbar-strip");
  ASSERT_NE(strip, nullptr);
  const auto only = [strip](const char* surface) {
    for (const char* known : {"home", "me", "new_chat", "add_contact"}) {
      if (strip->IsClassSet(std::string("shell-statusbar-strip--") + known) != (std::string(known) == surface)) {
        return false;
      }
    }
    return true;
  };
  EXPECT_TRUE(only("home"));
  host_.SelectNavTab(NavTab::Me);
  host_.SyncLayout();
  EXPECT_TRUE(only("me"));
  host_.SelectNavTab(NavTab::Sessions);
  host_.SyncLayout();
  EXPECT_TRUE(only("")) << "the Chats bar keeps the body colour";
  host_.PushTransient({.key = "new_chat"});
  host_.SyncLayout();
  EXPECT_TRUE(only("new_chat"));
  host_.PushTransient({.key = "add_contact"});
  host_.SyncLayout();
  EXPECT_TRUE(only("add_contact"));
}

// The band over the home indicator: under a page with no bottom bar (a page that hides the tab bar: Contacts) it is the
// inset tall and named like the top strip, so the grouped pages do not end in a white band. On Me (and its detail pages)
// the page ends above the inset under the tab bar's clear band, so the strip covers it there too (Hongwei 2026-12-17:
// it was white). Under the tab bar elsewhere (Home, Chats, the pages pushed where it shows, NV008) it is 0.
TEST_F(ShellDrawerTest, TheHomeIndicatorStripCoversTheInsetUnderGroupedPages) {
  ui::Element* bottom = ById("shell-home-indicator-strip");
  ASSERT_NE(bottom, nullptr);
  host_.SetSafeAreaInsetsFromPrefs(59, 34);
  const auto height = [bottom]() { return bottom->GetProperty<float>("height"); };
  host_.SyncLayout();
  EXPECT_EQ(height(), 0.f) << "Home: the tab bar owns the inset";
  host_.SelectNavTab(NavTab::Me);
  host_.SyncLayout();
  EXPECT_EQ(height(), 34.f) << "Me: the page ends above the inset, the grouped strip covers it";
  EXPECT_TRUE(bottom->IsClassSet("shell-home-indicator-strip--me"));
  // A settings section (安全, 网络…) pushed over the home: still Me's look.
  const int section = host_.ShowPage({.key = "settings_section"});
  host_.SyncLayout();
  EXPECT_TRUE(bottom->IsClassSet("shell-home-indicator-strip--me"));
  EXPECT_EQ(height(), 34.f);
  EXPECT_TRUE(ById("shell-statusbar-strip")->IsClassSet("shell-statusbar-strip--me"));
  host_.CloseTransient(section);
  host_.SelectNavTab(NavTab::Sessions);
  host_.SyncLayout();
  EXPECT_EQ(height(), 0.f) << "Chats: the tab bar";
  host_.PushTransient({.key = "new_chat"});
  host_.SyncLayout();
  EXPECT_EQ(height(), 34.f) << "no tab bar over a pushed page: the band covers the inset";
  EXPECT_TRUE(bottom->IsClassSet("shell-home-indicator-strip--new_chat")) << "in New chat's colour";
  host_.PushTransient({.key = "contacts"});
  host_.SyncLayout();
  EXPECT_EQ(height(), 34.f);
  EXPECT_FALSE(bottom->IsClassSet("shell-home-indicator-strip--new_chat")) << "Contacts' colour, not New chat's";
}

// The keyboard / emoji sheet lifts #shell-root and, once gone, the lift is gone with it (the Home block re-centres in
// the page again): nothing on the way up is left behind on the way down.
TEST_F(ShellDrawerTest, TheShellRootLiftIsGoneWhenTheKeyboardOrEmojiSheetGoes) {
  ui::Element* root = ById("shell-root");
  ASSERT_NE(root, nullptr);
  const auto bottom = [root]() { return root->GetProperty<float>("bottom"); };
  const float rest = bottom();
  host_.State().safe_area_bottom_dp = 300; // the keyboard is up
  host_.RefreshSafeAreaInsets(context_);   // the platform reports it gone
  Settle();
  EXPECT_EQ(host_.State().safe_area_bottom_dp, 0);
  EXPECT_EQ(bottom(), rest) << "keyboard: the lift is dropped";
  // (Not on the AI Home, which the sheet does not lift any more: TODO #204, HomeKeyboardDockTest.)
  host_.SelectNavTab(NavTab::Sessions);
  host_.SyncLayout();
  Settle();
  const float rest_chats = bottom();
  BottomChromeSpec spec;
  spec.key = "emoji_panel";
  host_.SetBottomChrome(spec);
  Settle();
  EXPECT_GT(bottom(), rest_chats) << "emoji sheet: lifted";
  host_.ClearBottomChrome();
  Settle();
  EXPECT_EQ(host_.State().safe_area_bottom_dp, 0);
  EXPECT_EQ(bottom(), rest_chats) << "emoji sheet gone: the lift is dropped";
}

// The emoji keyboard (INPUT.md § Emoji): at the keyboard's height (280dp before any keyboard was up), its keys above the
// home indicator; while it is up the document says so, for the field's emoji key to show a keyboard.
TEST_F(ShellDrawerTest, TheEmojiKeyboardEndsAboveTheHomeIndicatorAndTheDocumentSaysItIsUp) {
  host_.SetSafeAreaInsetsFromPrefs(59, 34);
  host_.RefreshSafeAreaInsets(context_);
  host_.SelectNavTab(NavTab::Sessions);
  host_.SyncLayout();
  Settle();
  ui::ElementDocument* document = context_->GetDocument(0);
  ui::ElementPtr mount = document->CreateElement("div"); // as in the app's shell page, beside #shell-root
  mount->SetId("shell-emoji-keyboard-mount");
  document->AppendChild(std::move(mount));
  EXPECT_FALSE(document->IsClassSet("shell-body--emoji-keyboard"));
  BottomChromeSpec spec;
  spec.key = "emoji_picker";
  host_.SetBottomChrome(spec);
  Settle();
  ui::Element* panel = ById("shell-emoji-keyboard-panel");
  ASSERT_NE(panel, nullptr);
  EXPECT_EQ(panel->GetProperty<float>("height"), 280.f);
  EXPECT_EQ(panel->GetProperty<float>("padding-bottom"), 34.f);
  EXPECT_TRUE(document->IsClassSet("shell-body--emoji-keyboard"));
  host_.ClearBottomChrome();
  Settle();
  EXPECT_EQ(ById("shell-emoji-keyboard-panel"), nullptr);
  EXPECT_FALSE(document->IsClassSet("shell-body--emoji-keyboard"));
}

// iPad: the on-screen keyboard lifts #shell-root by its cover in both layouts — the phone layout in a narrow window and
// the wide one full screen — so a chat's composer sits right above it.
TEST_F(ShellDrawerTest, TheKeyboardLiftsTheShellInBothLayouts) {
  ui::Element* root = ById("shell-root");
  ASSERT_NE(root, nullptr);
  const auto bottom = [root]() { return root->GetProperty<float>("bottom"); };
  host_.SelectNavTab(NavTab::Sessions);
  for (const ColumnLayout mode : {ColumnLayout::Stacked, ColumnLayout::Split}) {
    host_.State().column_layout = mode;
    host_.State().rail = host_.State().column_layout == ColumnLayout::Split;
    ShellLayout::SyncColumnLayoutString(host_.State());
    host_.SetSafeAreaInsetsFromPrefs(0, 0);
    host_.RefreshSafeAreaInsets(context_);
    host_.SyncLayout();
    Settle();
    const float rest = bottom();
    // The rail's status bar (24dp) goes under the keyboard: the shell lifts above the keyboard alone.
    const float bar = host_.State().statusbar_visible ? ShellConfig{}.statusbar_height_dp : 0.f;
    host_.SetSafeAreaInsetsFromPrefs(0, 400); // a landscape iPad keyboard
    Settle();
    EXPECT_EQ(bottom(), rest - bar + 400.f) << ShellLayout::ColumnLayoutString(mode);
  }
}

// TODO #204 (real ShellHost): the AI Home does not follow the keyboard / emoji sheet. Its mascot and card stay where they
// are, the keyboard covers the chips; only when it would cover the card the block moves up by exactly the overlap
// (card bottom = keyboard top - 8). Every other page keeps the full lift.
class HomeKeyboardDockTest : public ShellDrawerTest {
protected:
  void SetUp() override {
    ShellDrawerTest::SetUp();
    ui::ElementList cards;
    ById("home-landing")->GetElementsByClassName(cards, "prompt-composer");
    ASSERT_FALSE(cards.empty()) << "the Home card is mounted";
    card_ = cards.front();
    mascot_ = ById("home-logo");
    ASSERT_NE(mascot_, nullptr);
    root_ = ById("shell-root");
    ASSERT_NE(root_, nullptr);
    rest_ = Snapshot();
  }
  struct Snap {
    float lift, card_bottom, card_top, logo_top, chips_top;
  };
  Snap Snapshot() {
    context_->Update();
    ui::ElementList chips;
    document_->GetElementsByClassName(chips, "chat-suggestion");
    return {root_->GetProperty<float>("bottom"),
            card_->GetAbsoluteOffset(ui::BoxArea::Border).y + card_->GetBox().GetSize(ui::BoxArea::Border).y,
            card_->GetAbsoluteOffset(ui::BoxArea::Border).y, mascot_->GetAbsoluteOffset(ui::BoxArea::Border).y,
            chips.empty() ? 0.f : chips.front()->GetAbsoluteOffset(ui::BoxArea::Border).y};
  }
  void KeyboardUp(int dp) {
    host_.SetSafeAreaInsetsFromPrefs(0, dp);
    Settle();
  }
  void KeyboardDown() {
    host_.SetSafeAreaInsetsFromPrefs(0, 0);
    host_.RefreshSafeAreaInsets(context_);
    Settle();
  }
  ui::Element* card_ = nullptr;
  ui::Element* mascot_ = nullptr;
  ui::Element* root_ = nullptr;
  Snap rest_{};
};

TEST_F(HomeKeyboardDockTest, ATallScreenKeepsTheBlockAndTheKeyboardCoversTheChips) {
  const int keyboard = static_cast<int>(800.f - rest_.card_bottom - 8.f - 20.f); // card clear of it by 28dp
  ASSERT_GE(keyboard, 100);
  KeyboardUp(keyboard);
  const Snap up = Snapshot();
  std::printf(
      "[ShellHost tall] keyboard %d (top %d) lift %.1f card %.1f..%.1f (rest %.1f..%.1f) logo %.1f (rest %.1f) chips "
      "%.1f (rest %.1f)\n",
      keyboard, 800 - keyboard, up.lift, up.card_top, up.card_bottom, rest_.card_top, rest_.card_bottom, up.logo_top,
      rest_.logo_top, up.chips_top, rest_.chips_top);
  EXPECT_EQ(up.lift, rest_.lift) << "the root is not lifted";
  EXPECT_FLOAT_EQ(up.card_top, rest_.card_top);
  EXPECT_FLOAT_EQ(up.logo_top, rest_.logo_top);
  EXPECT_FLOAT_EQ(up.chips_top, rest_.chips_top);
  EXPECT_GE(up.chips_top, up.card_bottom) << "the chips are under the card, where they were (the keyboard covers them)";
  EXPECT_LT(up.card_bottom + 8.f, 800.f - keyboard) << "the card is clear of the keyboard";
  KeyboardDown();
  const Snap down = Snapshot();
  EXPECT_EQ(down.lift, rest_.lift);
  EXPECT_FLOAT_EQ(down.card_top, rest_.card_top);
  EXPECT_FLOAT_EQ(down.logo_top, rest_.logo_top);
  EXPECT_FLOAT_EQ(down.chips_top, rest_.chips_top);
}

TEST_F(HomeKeyboardDockTest, AShortScreenLiftsTheBlockByExactlyTheOverlap) {
  const float overlap = 40.f;
  const int keyboard = static_cast<int>(800.f - rest_.card_bottom - 8.f + overlap);
  KeyboardUp(keyboard);
  const Snap up = Snapshot();
  std::printf("[ShellHost short] keyboard %d (top %d) lift %.1f card bottom %.1f (rest %.1f) logo %.1f (rest %.1f)\n",
              keyboard, 800 - keyboard, up.lift, up.card_bottom, rest_.card_bottom, up.logo_top, rest_.logo_top);
  EXPECT_EQ(up.lift, rest_.lift) << "the root is not lifted: the block is";
  EXPECT_NEAR(up.card_bottom, 800.f - keyboard - 8.f, 1.f);
  EXPECT_NEAR(rest_.logo_top - up.logo_top, overlap, 1.f) << "the mascot moved by the same overlap, not more";
  KeyboardDown();
  const Snap down = Snapshot();
  EXPECT_FLOAT_EQ(down.card_top, rest_.card_top);
  EXPECT_FLOAT_EQ(down.logo_top, rest_.logo_top);
}

// The sheet (280dp by default, taller than the room under this window's card) follows the keyboard's rule with its own
// height: the root is not lifted, the block moves up just enough to keep the card 8dp above the sheet, and it returns.
TEST_F(HomeKeyboardDockTest, TheEmojiSheetFollowsTheSameRule) {
  BottomChromeSpec spec;
  spec.key = "emoji_panel";
  host_.SetBottomChrome(spec);
  Settle();
  const Snap up = Snapshot();
  const float sheet = 280.f; // ShellHost kDefaultEmojiKeyboardPanelDp (no keyboard was up before)
  std::printf("[ShellHost sheet] sheet %.0f (top %.0f) lift %.1f card bottom %.1f (rest %.1f) logo %.1f (rest %.1f)\n",
              sheet, 800.f - sheet, up.lift, up.card_bottom, rest_.card_bottom, up.logo_top, rest_.logo_top);
  EXPECT_EQ(up.lift, rest_.lift) << "the root is not lifted";
  EXPECT_NEAR(up.card_bottom, std::min(rest_.card_bottom, 800.f - sheet - 8.f), 1.f);
  EXPECT_NEAR(rest_.logo_top - up.logo_top, std::max(0.f, rest_.card_bottom + 8.f - (800.f - sheet)), 1.f);
  host_.ClearBottomChrome();
  Settle();
  const Snap down = Snapshot();
  EXPECT_FLOAT_EQ(down.card_top, rest_.card_top);
  EXPECT_FLOAT_EQ(down.logo_top, rest_.logo_top);
  EXPECT_EQ(down.lift, rest_.lift);
}

// A 2x display (an iPhone): layout sizes are pixels, the cache and what is applied from it dp. Keyboard up / down / up must
// leave the landing at its natural height in dp (it once doubled on every round trip) and the root unlifted.
TEST_F(HomeKeyboardDockTest, AtDensityTwoTheLandingKeepsItsNaturalHeightAcrossKeyboardRoundTrips) {
  context_->SetDimensions({800, 1600});
  context_->SetDensityIndependentPixelRatio(2.f);
  host_.SyncLayout();
  Settle();
  ui::Element* landing = ById("home-landing");
  ASSERT_NE(landing, nullptr);
  const auto landing_dp = [&]() {
    context_->Update();
    return landing->GetBox().GetSize(ui::BoxArea::Border).y / 2.f;
  };
  const float natural = landing_dp();
  const float lift_rest = root_->GetProperty<float>("bottom");
  std::printf("[ratio 2] natural landing %.1f dp (window 800 dp), root bottom %.1f\n", natural, lift_rest);
  ASSERT_GT(natural, 100.f);
  ASSERT_LT(natural, 800.f);
  for (int round = 0; round < 3; ++round) {
    KeyboardUp(300);
    std::printf("[ratio 2] round %d up: landing %.1f dp, root bottom %.1f\n", round, landing_dp(),
                root_->GetProperty<float>("bottom"));
    EXPECT_NEAR(landing_dp(), natural, 1.f) << "pinned at the natural height in dp, not doubled";
    EXPECT_EQ(root_->GetProperty<float>("bottom"), lift_rest) << "Home: not lifted";
    KeyboardDown();
    std::printf("[ratio 2] round %d down: landing %.1f dp, root bottom %.1f\n", round, landing_dp(),
                root_->GetProperty<float>("bottom"));
    EXPECT_NEAR(landing_dp(), natural, 1.f) << "back to the natural height";
    EXPECT_EQ(root_->GetProperty<float>("bottom"), lift_rest);
  }
}

TEST_F(HomeKeyboardDockTest, AChatPageKeepsTheFullLift) {
  host_.OpenChatHere("chat-1");
  Settle();
  const float rest = root_->GetProperty<float>("bottom");
  KeyboardUp(300);
  EXPECT_GE(root_->GetProperty<float>("bottom"), rest + 300.f - 0.5f) << "full lift on any other page";
  KeyboardDown();
  EXPECT_EQ(root_->GetProperty<float>("bottom"), rest);
}

TEST_F(ShellDrawerTest, TheLayoutBecomingTheDesktopsClosesIt) {
  host_.OpenAiDrawer();
  Settle();
  context_->SetDimensions({1200, 800});
  host_.Update(context_);
  EXPECT_EQ(host_.State().column_layout, ColumnLayout::Split);
  EXPECT_FALSE(host_.State().ai_drawer_open);
  Settle();
  EXPECT_EQ(ById("shell-ai-drawer-mount"), nullptr) << "the drawer is gone; the split's list column has the AI list";
}

// The pill through the real host (TabPill): a new bar is drawn with the pill where it was, every switch; a tap on the
// chosen segment swells it, and the swell is still on the bar the tap's rebuild mounts.
TEST_F(ShellDrawerTest, ThePillStartsWhereItWasAndATapOnTheChosenSegmentSwellsIt) {
  const auto left = [this]() {
    ui::Element* pill = ById("shell-nav-pill");
    const ui::Property* value = pill ? pill->GetLocalProperty("left") : nullptr;
    return value ? value->Get<float>() : -1.f;
  };
  ASSERT_NEAR(left(), 0.f, 0.01f) << "Home";
  host_.OnNavTabClicked("me");
  Settle();
  EXPECT_LT(left(), 30.f) << "the bar drawn for Me starts near Home, where the pill was";
  for (int i = 0; i < 100 && std::abs(left() - 66.667f) > 0.01f; ++i) { // the slide runs on the real clock
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    host_.Update(context_);
  }
  ASSERT_NEAR(left(), 66.667f, 0.01f) << "settled under Me";
  host_.OnNavTabClicked("sessions");
  Settle();
  EXPECT_GT(left(), 40.f) << "Me → Chats starts at Me (Hongwei 2026-12-17: it slid in from Home)";

  EXPECT_EQ(ById("shell-nav-pill")->GetLocalProperty("transform"), nullptr) << "at rest";
  host_.OnNavTabClicked("sessions"); // the chosen one again
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  Settle(); // the rebuild the tap asks for
  EXPECT_NE(ById("shell-nav-pill")->GetLocalProperty("transform"), nullptr) << "swollen, on the new pill too";
}

// The settings views through the real shell (this file's shell fixture): a section is a page picked in the list, so the
// shell shows it the way it shows every pick (ShellHost::ShowPage), over the settings home stacked and in the detail
// column in a split; either way the section's mount is in the document once, in its page.
TEST_F(ShellDrawerTest, TheSettingsSectionIsAPageOverTheHomeStackedAndInTheDetailColumnInASplit) {
  host_.RegisterPane({.key = "settings", .rml_path = "views/settings.rml", .role = PaneRole::Secondary});
  host_.SelectNavTab(NavTab::Me);
  host_.SyncLayout();
  Settle();
  const auto mounts = [this]() {
    ui::ElementList found;
    document_->QuerySelectorAll(found, "#settings-section-mount");
    return found;
  };
  ASSERT_NE(ById("settings-home-view"), nullptr) << "the settings home";
  EXPECT_TRUE(mounts().empty()) << "no section before one is picked";

  host_.ShowPage({.key = "settings_section"});
  host_.SyncLayout();
  Settle();
  ASSERT_EQ(mounts().size(), 1u);
  EXPECT_NE(mounts()[0]->Closest("#pane-body-settings_section"), nullptr) << "stacked: in its page";
  EXPECT_EQ(ShellLayout::Stack(host_.State()).TopPage()->spec.key, "settings_section");

  context_->SetDimensions({1200, 800});
  host_.Update(context_);
  ASSERT_EQ(host_.State().column_layout, ColumnLayout::Split);
  host_.SyncLayout();
  Settle();
  ASSERT_EQ(mounts().size(), 1u);
  EXPECT_NE(mounts()[0]->Closest("#pane-body-settings_section"), nullptr) << "split: in its page";
  EXPECT_EQ(ShellLayout::ColumnKey(host_.State()), "settings_section") << "the detail column shows it";
}

} // namespace
} // namespace pbr
