// The keyboard follows its page (docs/ui/INPUT.md, The keyboard): the on-screen keyboard or the emoji keyboard belongs
// to the field it types into, and the field to what was in front when it took it; whatever takes that away from the
// front (a back, a page or a layer over it, a tab) takes the keyboard with it, and nothing else does. A back slides the
// emoji keyboard out with its page, and the page under the front one is laid out down to the window's bottom, so what a
// back uncovers is already where it stays.
#include "common/runtime/AppRuntime.h"
#include "platform/IAssetLocator.h"
#include "view/DataEvent.h"
#include "view/ShellLayout.h"
#include "view/ViewCatalog.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellKeyboard.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace pbr {
namespace {

using pp::dude::view::ShellKeyboard;

// RequestSyncLayout queues UI tasks that hold the host: kept to the end of the process (see shell_host_test.cpp).
ShellHost& KeptHost() {
  static std::vector<std::unique_ptr<ShellHost>> hosts;
  return *hosts.emplace_back(std::make_unique<ShellHost>());
}

ShellHost& PhoneHost(const NavTab tab) {
  ShellHost& host = KeptHost();
  host.State().column_layout = ColumnLayout::Stacked;
  host.State().rail = false;
  ShellLayout::SyncColumnLayoutString(host.State());
  host.SelectNavTab(tab);
  return host;
}

std::string Front(ShellHost& host) {
  return ShellKeyboard::FrontOf(host.State());
}

// --- what is in front -------------------------------------------------------------------------------------------

TEST(KeyboardFrontTest, EverythingThatComesToTheFrontChangesItAndGoingBackGivesTheSameAgain) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  std::set<std::string> seen;
  const auto fresh = [&seen](const std::string& front) { return seen.insert(front).second; };
  const std::string chats = Front(host);
  EXPECT_TRUE(fresh(chats)) << chats;
  host.OpenChatHere("chat-1");
  const std::string chat = Front(host);
  EXPECT_TRUE(fresh(chat)) << chat;
  host.PushTransient({.key = "contacts"});
  const std::string over_chat = Front(host);
  EXPECT_TRUE(fresh(over_chat)) << over_chat;
  const int layer = host.PushLayer({.key = "people_picker"});
  EXPECT_TRUE(fresh(Front(host))) << Front(host);
  host.CloseLayer(layer);
  EXPECT_EQ(Front(host), over_chat) << "the page is in front again";
  host.PopTransient();
  EXPECT_EQ(Front(host), chat);
  host.SelectNavTab(NavTab::Me);
  EXPECT_TRUE(fresh(Front(host))) << Front(host);
  host.PushLocalBack("settings_detail", [] {});
  EXPECT_TRUE(fresh(Front(host))) << "a settings section";
  host.SelectNavTab(NavTab::Home);
  host.OpenAiDrawer();
  EXPECT_TRUE(fresh(Front(host))) << "the drawer over Home";
}

TEST(KeyboardFrontTest, ANewChatGettingItsThreadIsTheSameChatInFront) {
  ShellHost& host = PhoneHost(NavTab::Sessions);
  host.OpenChatHere("");
  const std::string before = Front(host);
  host.OpenChatHere("thread-made-by-the-first-message");
  EXPECT_EQ(Front(host), before);
}

// --- the owner --------------------------------------------------------------------------------------------------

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
    context_ = ui::CreateContext(kContextName, {400, 800});
    ASSERT_NE(context_, nullptr);
  }

  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext(kContextName);
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  static constexpr const char* kContextName = "keyboard-follows-page-test";
  NullRender renderer_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
};

class KeyboardOwnerTest : public ContextTest {
protected:
  void SetUp() override {
    ContextTest::SetUp();
    document_ = context_->LoadDocumentFromMemory(R"(<rml><head><style>
body { display: block; width: 400px; height: 800px; }
input, textarea, button { display: block; width: 100px; height: 20px; }
</style></head><body><input id="text" type="text"/><textarea id="area"></textarea>
<input id="box" type="checkbox"/><button id="button">b</button></body></rml>)");
    ASSERT_NE(document_, nullptr);
    document_->Show();
    keyboard_.Attach(document_);
  }

  void TearDown() override {
    keyboard_.Detach();
    ContextTest::TearDown();
  }

  ui::ElementDocument* document_ = nullptr;
  std::string front_ = "tab:sessions/chat";
  bool applies_ = true;
  ShellKeyboard keyboard_{[this]() { return front_; }, [this]() { return applies_; }};
};

TEST_F(KeyboardOwnerTest, AFieldThatTypesTextTakesItForWhatIsInFront) {
  document_->GetElementById("text")->Focus();
  ASSERT_TRUE(keyboard_.Owner());
  EXPECT_EQ(*keyboard_.Owner(), "tab:sessions/chat");
  keyboard_.Forget();
  front_ = "layer:3";
  document_->GetElementById("area")->Focus();
  ASSERT_TRUE(keyboard_.Owner());
  EXPECT_EQ(*keyboard_.Owner(), "layer:3");
}

TEST_F(KeyboardOwnerTest, ABoxOrAButtonTakesNothingNorDoesAFieldWithNoOnScreenKeyboard) {
  document_->GetElementById("box")->Focus();
  document_->GetElementById("button")->Focus();
  EXPECT_FALSE(keyboard_.Owner());
  applies_ = false; // a computer: its keyboard is no part of the window
  document_->GetElementById("text")->Focus();
  EXPECT_FALSE(keyboard_.Owner());
}

TEST_F(KeyboardOwnerTest, TheOwnerLeavesOnceAndIsForgotten) {
  keyboard_.Take();
  EXPECT_FALSE(keyboard_.OwnerLeft()) << "still in front";
  front_ = "tab:sessions";
  EXPECT_TRUE(keyboard_.OwnerLeft());
  EXPECT_FALSE(keyboard_.Owner());
  EXPECT_FALSE(keyboard_.OwnerLeft()) << "nothing holds it now";
}

// --- the shell ----------------------------------------------------------------------------------------------------

class AssetsLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
  }
};

// The shell's geometry, as components.rcss lays it out where it matters here: the tab's page fills the base layer, the
// chat is a layer over it, the emoji keyboard's mount beside #shell-root.
constexpr const char* kShellRml = R"(<rml><head><style>
body { display: block; width: 400px; height: 800px; margin: 0; }
div, p, button, span { display: block; }
#shell-root { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
.shell-layer { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
.shell-layer-compact { display: flex; flex-direction: column; }
.shell-nav-page { flex: 1; min-height: 0; position: relative; }
.shell-chat-overlay { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
#shell-emoji-keyboard-mount { position: absolute; top: 0; left: 0; right: 0; bottom: 0; pointer-events: none; }
.shell-emoji-keyboard-panel { position: absolute; left: 0; right: 0; bottom: 0; }
</style></head><body><div id="shell-root"></div><div id="shell-statusbar-strip"></div>
<div id="shell-home-indicator-strip"></div><div id="shell-emoji-keyboard-mount"></div></body></rml>)";

class KeyboardFollowsPageTest : public ContextTest {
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
    ASSERT_TRUE(DataModelHost::Instance().Register(
        context_, "shell", [this](ui::DataModelConstructor& ctor) { BindChatShellState(ctor, shell_); }));
    // As the app: the emoji keyboard's owner closes it (the picker, which keeps its recents), and it is gone.
    host_.SetOnBottomChromeDismissed([this]() {
      ++emoji_closed_;
      host_.ClearBottomChrome();
    });
    document_ = context_->LoadDocumentFromMemory(kShellRml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    host_.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
    host_.State().column_layout = ColumnLayout::Stacked;
    host_.State().rail = false;
    ShellLayout::SyncColumnLayoutString(host_.State());
    host_.SelectNavTab(NavTab::Sessions);
    host_.OpenChatHere("chat-1");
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

  /** The next UI turns (the deferred syncs and remounts), then a layout pass. */
  void Settle() {
    for (int i = 0; i < 3; ++i) {
      AppRuntime::RunUITasks();
      context_->Update();
    }
  }

  void EmojiKeyboardUp() {
    host_.SetBottomChrome({.key = "emoji_picker"});
    Settle();
    ASSERT_TRUE(host_.BottomChromeOpen());
    ASSERT_NE(ById("shell-emoji-keyboard-panel"), nullptr);
  }

  ui::Element* ById(const char* id) const { return document_->GetElementById(id); }

  AssetsLocator locator_;
  ShellHost host_;
  ChatShellState shell_;
  ui::ElementDocument* document_ = nullptr;
  int emoji_closed_ = 0;
};

TEST_F(KeyboardFollowsPageTest, TheChatsBackTakesTheEmojiKeyboardWithIt) {
  EmojiKeyboardUp();
  host_.CloseChat();
  Settle();
  EXPECT_FALSE(host_.BottomChromeOpen());
  EXPECT_EQ(emoji_closed_, 1) << "through its owner's close";
  EXPECT_EQ(ById("shell-emoji-keyboard-panel"), nullptr);
}

TEST_F(KeyboardFollowsPageTest, APageOrALayerOverTheChatTakesItAndSoDoesATab) {
  EmojiKeyboardUp();
  host_.PushTransient({.key = "contacts"});
  Settle();
  EXPECT_FALSE(host_.BottomChromeOpen()) << "a page pushed over the chat";
  host_.PopTransient();
  Settle();
  EmojiKeyboardUp();
  const int layer = host_.PushLayer({.key = "people_picker"});
  Settle();
  EXPECT_FALSE(host_.BottomChromeOpen()) << "a layer over the chat";
  host_.CloseLayer(layer);
  Settle();
  EmojiKeyboardUp();
  host_.SelectNavTab(NavTab::Me);
  Settle();
  EXPECT_FALSE(host_.BottomChromeOpen()) << "another tab";
}

TEST_F(KeyboardFollowsPageTest, NothingElseTakesIt) {
  EmojiKeyboardUp();
  host_.RequestSyncLayout();
  Settle();
  host_.SyncLayout();
  Settle();
  EXPECT_TRUE(host_.BottomChromeOpen()) << "the chat is still in front";
  EXPECT_EQ(emoji_closed_, 0);
}

TEST_F(KeyboardFollowsPageTest, TheChatsListUnderTheChatReachesTheWindowsBottom) {
  ui::Element* list = ById("shell-nav-page");
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(list->IsClassSet("shell-nav-page--under"));
  const auto bottom = [](ui::Element* page) {
    return page->GetAbsoluteOffset(ui::BoxArea::Border).y + page->GetBox().GetSize(ui::BoxArea::Border).y;
  };
  const float rest = bottom(list); // the window's bottom, over the desktop's status bar here
  EmojiKeyboardUp();
  list = ById("shell-nav-page");
  ui::Element* chat = ById("shell-chat-overlay");
  ASSERT_NE(chat, nullptr);
  EXPECT_NEAR(bottom(chat), rest - 280.f, 1.f) << "the chat in front sits on the keyboard";
  EXPECT_NEAR(bottom(list), rest, 1.f) << "the list under it is laid out as if no keyboard were up";
  host_.ClearBottomChrome();
  Settle();
  list = ById("shell-nav-page");
  EXPECT_NEAR(bottom(list), rest, 1.f);
  EXPECT_EQ(list->GetLocalProperty("margin-bottom"), nullptr) << "nothing left behind";
}

TEST_F(KeyboardFollowsPageTest, ASwipeBackCarriesTheEmojiKeyboardAlongAndALetGoShortOfItBringsItBack) {
  EmojiKeyboardUp();
  ui::Element* panel = ById("shell-emoji-keyboard-panel");
  const auto shift = [panel]() {
    const ui::Property* transform = panel->GetLocalProperty("transform");
    return transform ? transform->ToString() : std::string();
  };
  EXPECT_EQ(shift(), "");
  // A drag from the chat's left edge, held halfway across.
  context_->ProcessMouseMove(4, 400, 0);
  context_->ProcessMouseButtonDown(0, 0);
  for (int x = 24; x <= 204; x += 20) {
    context_->ProcessMouseMove(x, 400, 0);
    context_->Update();
  }
  EXPECT_NE(shift().find("translateX(200"), std::string::npos) << shift();
  // Back to the edge and let go: the chat stays, and so does the keyboard, where it was.
  for (int x = 184; x >= 4; x -= 20) {
    context_->ProcessMouseMove(x, 400, 0);
    context_->Update();
  }
  context_->ProcessMouseButtonUp(0, 0);
  Settle();
  EXPECT_TRUE(host_.BottomChromeOpen());
  EXPECT_TRUE(ShellLayout::ChatOpen(host_.State()));
}

} // namespace
} // namespace pbr
