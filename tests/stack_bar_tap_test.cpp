// A tap in the phone's stack bar that opens a page (the chat's title → the person's page) outlives its own tap: the bar's
// items are remounted where no event is being dispatched (the frame's end, the layout sync), never inside the push. A
// remount inside it destroyed the tapped element while its data event still ran (an iOS crash in the UI engine's
// interpreter, which read the freed expression).
#include "common/runtime/AppRuntime.h"
#include "platform/IAssetLocator.h"
#include "view/ShellLayout.h"
#include "view/ViewCatalog.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellHost.h"

#include <ui/base/ObserverPtr.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace pbr {
namespace {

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

class AssetsLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
  }
};

constexpr const char* kContextName = "stack-bar-tap-test";

// The window document around #shell-root, as the app loads it.
constexpr const char* kShellRml = R"(<rml><head><style>
body { display: block; width: 400px; height: 800px; margin: 0; }
div, p, button, span { display: block; }
#shell-root { position: absolute; top: 0; left: 0; right: 0; bottom: 0; }
</style></head><body><div id="shell-root"></div><div id="shell-statusbar-strip"></div>
<div id="shell-home-indicator-strip"></div><div id="shell-emoji-keyboard-mount"></div></body></rml>)";

class StackBarTapTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    context_ = ui::CreateContext(kContextName, {400, 800});
    ASSERT_NE(context_, nullptr);
    // A fresh UI queue: tasks other tests left behind hold objects that are gone.
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(&locator_);
    ViewCatalog::ClearCache();
    host_.Initialize(context_);
    ASSERT_TRUE(host_.RegisterWindowModel(context_));
    ASSERT_TRUE(DataModelHost::Instance().Register(
        context_, "shell", [this](ui::DataModelConstructor& ctor) { BindChatShellState(ctor, shell_); }));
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
    Frames();
  }

  void TearDown() override {
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(nullptr);
    ViewCatalog::ClearCache();
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext(kContextName);
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  /** The next frames as the app runs them: the posted UI tasks, the layout pass, then the frame's end. */
  void Frames() {
    for (int i = 0; i < 3; ++i) {
      AppRuntime::RunUITasks();
      context_->Update();
      host_.NotifyFrameEnd(context_);
    }
  }

  ui::Element* Slot() const { return document_->GetElementById("shell-stack-block"); }

  NullRender renderer_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  AssetsLocator locator_;
  ShellHost host_;
  ChatShellState shell_;
  ui::ElementDocument* document_ = nullptr;
};

TEST_F(StackBarTapTest, ABarItemThatOpensAPageOutlivesItsOwnTap) {
  ui::Element* slot = Slot();
  ASSERT_NE(slot, nullptr);
  const ui::String chat_bar = slot->GetAttribute<ui::String>("mounted-bar", "");
  ASSERT_FALSE(chat_bar.empty()) << "the chat's bar items are in the bar";
  ASSERT_GT(slot->GetNumChildren(), 0);
  ui::ObserverPtr<ui::Element> tapped = slot->GetChild(0)->GetObserverPtr();

  // What the chat title's tap does on a phone: the person's page is pushed (ContactsController::ShowDetailPage).
  (void)host_.ShowPage({.key = "contact_detail"});
  EXPECT_TRUE(tapped) << "the tapped item is still there while its tap is being handled";
  EXPECT_EQ(Slot()->GetAttribute<ui::String>("mounted-bar", ""), chat_bar);

  Frames();
  EXPECT_FALSE(tapped) << "the bar shows the page's items from the next frame";
  ASSERT_NE(Slot(), nullptr);
  EXPECT_NE(Slot()->GetAttribute<ui::String>("mounted-bar", ""), chat_bar);
}

TEST_F(StackBarTapTest, ABackFromThePageGivesTheChatsItemsAgainAfterTheTap) {
  (void)host_.ShowPage({.key = "contact_detail"});
  Frames();
  ui::Element* slot = Slot();
  ASSERT_NE(slot, nullptr);
  const ui::String page_bar = slot->GetAttribute<ui::String>("mounted-bar", "");

  host_.PopTransient();
  EXPECT_EQ(Slot(), slot) << "nothing remounted inside the back";
  EXPECT_EQ(slot->GetAttribute<ui::String>("mounted-bar", ""), page_bar);

  Frames();
  EXPECT_NE(Slot()->GetAttribute<ui::String>("mounted-bar", ""), page_bar);
  EXPECT_GT(Slot()->GetNumChildren(), 0) << "the chat's items again";
}

} // namespace
} // namespace pbr
