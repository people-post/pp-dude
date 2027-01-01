// A person's page opened from their 1:1 chat on a phone: the stack bar shows the page's own title, centred, and none of
// the chat's header (its avatar, name and link line) is left showing under it.
#include "common/runtime/AppRuntime.h"
#include "platform/IAssetLocator.h"
#include "view/ShellLayout.h"
#include "view/ViewCatalog.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellHost.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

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

class AssetsLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
  }
};

std::string Asset(const std::string& relative) {
  std::ifstream in((std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string(), std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

constexpr const char* kContext = "person-page-bar-test";

class PersonPageBarTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ui::SetSystemInterface(&clock_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    for (const char* face : {"fonts/LatoLatin-Regular.ttf", "fonts/Inter-Regular.ttf"}) {
      ASSERT_TRUE(ui::LoadFontFace((std::filesystem::path(PP_BROWSER_ASSETS_DIR) / face).string(), true)) << face;
    }
    context_ = ui::CreateContext(kContext, {390, 844});
    ASSERT_NE(context_, nullptr);
    context_->ActivateTheme("light", true);
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(&locator_);
    ViewCatalog::ClearCache();
    host_.Initialize(context_);
    ASSERT_TRUE(host_.RegisterWindowModel(context_));
    // The chat's model as the app binds it, its name's tap opening the person's page as ChatController does.
    chat_.thread_title = "Ada";
    chat_.show_peer_sheet = true;
    chat_.show_peer_link = true;
    chat_.peer_link_direct = true;
    chat_.peer_link_status = "Direct";
    ASSERT_TRUE(DataModelHost::Instance().Register(context_, "chat", [this](ui::DataModelConstructor& ctor) {
      BindChatScreenState(ctor, chat_);
      ctor.BindEventCallback("open_peer_sheet", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
        host_.PushTransient({.key = "contact_detail"});
      });
    }));
    host_.SetEntryTitles([](const NavEntry& entry) -> std::string {
      return entry.kind == NavEntryKind::Page && entry.page.spec.key == "contact_detail" ? "Ada" : "";
    });
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body class=\"shell-body shell-body--capsule\"><div id=\"shell-root\">"
                            "</div><div id=\"shell-statusbar-strip\"></div><div id=\"shell-home-indicator-strip\">"
                            "</div><div id=\"shell-emoji-keyboard-mount\"></div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    host_.RegisterPane({.key = "chat", .rml_path = "views/chat.rml", .provides_composer = true});
    host_.State().column_layout = ColumnLayout::Stacked;
    host_.State().rail = false;
    ShellLayout::SyncColumnLayoutString(host_.State());
    host_.SelectNavTab(NavTab::Sessions);
    host_.SyncLayout();
    Settle();
    host_.OpenChatHere("chat-1");
    Settle();
  }

  void TearDown() override {
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(nullptr);
    ViewCatalog::ClearCache();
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

  /** The next UI turns (the deferred syncs and remounts) and a second of frames: every slide has ended. */
  void Settle() {
    for (int i = 0; i < 70; ++i) {
      AppRuntime::RunUITasks();
      clock_.now += 1.0 / 60.0;
      host_.Update(context_);
      context_->Update();
      host_.NotifyFrameEnd(context_);
    }
  }

  /** How opaque `e` is drawn: the engine inherits opacity rather than multiplying it, so an element's own computed
   *  value is what it is drawn with, whatever its ancestors have; 0 when it or one of them is not displayed. */
  static float DrawnOpacity(ui::Element* e) {
    for (ui::Element* up = e; up; up = up->GetParentNode()) {
      if (up->GetComputedValues().display() == ui::Style::Display::None ||
          up->GetComputedValues().visibility() == ui::Style::Visibility::Hidden) {
        return 0.f;
      }
    }
    return e->GetComputedValues().opacity();
  }

  /** The most opaque element in `root`'s tree, by its id or classes, and how opaque it is. */
  static std::pair<std::string, float> MostOpaque(ui::Element* root) {
    std::pair<std::string, float> most{root->GetAddress(false, false).c_str(), DrawnOpacity(root)};
    for (int i = 0; i < root->GetNumChildren(); ++i) {
      const auto child = MostOpaque(root->GetChild(i));
      if (child.second > most.second) {
        most = child;
      }
    }
    return most;
  }

  NullRender renderer_;
  TestClock clock_;
  AssetsLocator locator_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  ShellHost host_;
  ChatScreenState chat_;
};

TEST_F(PersonPageBarTest, OverTheChatTheBarShowsThePagesTitleAndNoneOfTheChatsHeader) {
  ui::ElementList headers;
  document_->GetElementsByClassName(headers, "chat-header-main");
  ASSERT_FALSE(headers.empty()) << "the chat's header is in the bar";
  EXPECT_GT(DrawnOpacity(headers.front()), 0.9f) << "shown over the chat";

  // A tap on the name, as a finger does: the page is pushed from inside the bar's own event.
  ui::ElementList names;
  document_->GetElementsByClassName(names, "chat-header-title-btn");
  ASSERT_FALSE(names.empty());
  const ui::Vector2f at = names.front()->GetAbsoluteOffset(ui::BoxArea::Border) +
                          names.front()->GetBox().GetSize(ui::BoxArea::Border) / 2.f;
  context_->ProcessMouseMove(static_cast<int>(at.x), static_cast<int>(at.y), 0);
  context_->ProcessMouseButtonDown(0, 0);
  context_->ProcessMouseButtonUp(0, 0);
  Settle();
  ASSERT_EQ(host_.State().stack_title, "Ada") << "the person's page is on top";
  // Every part of the chat's header, its link line too, goes with the block it is in.
  headers.clear();
  document_->GetElementsByClassName(headers, "chat-bar");
  for (ui::Element* header : headers) {
    const auto [part, opacity] = MostOpaque(header);
    EXPECT_LT(opacity, 0.01f) << part << " of the chat's header is left showing over the person's page";
  }
  ui::Element* title = document_->GetElementById("shell-stack-title");
  ASSERT_NE(title, nullptr);
  EXPECT_EQ(title->GetInnerRML(), "Ada");
  EXPECT_GT(DrawnOpacity(title), 0.9f);
}

// The same for every page's bar items (`<key>_bar` views): mounted in the block under the top page's, where the bar
// fades them out, no part of any stays drawn. Nothing there may set an opacity of its own.
TEST_F(PersonPageBarTest, NoPartOfAnyBarViewStaysDrawnInTheBlockUnderTheTopOne) {
  for (const char* key : {"home_bar", "chat_bar", "sidebar_bar", "contacts_bar", "settings_page_bar",
                          "storage_items_bar", "document_bar"}) {
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body class=\"shell-body shell-body--capsule\"><div "
                            "class=\"shell-stack-bar-host shell-layer-compact\"><div class=\"shell-stack-bar\">"
                            "<div class=\"shell-stack-block shell-stack-block--under\" id=\"under\">" +
                            ViewCatalog::LoadBody(key) + "</div></div></div></body></rml>";
    ui::ElementDocument* bar = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(bar, nullptr) << key;
    bar->Show();
    context_->Update();
    ui::Element* under = bar->GetElementById("under");
    ASSERT_NE(under, nullptr) << key;
    ASSERT_GT(under->GetNumChildren(), 0) << key;
    const auto [part, opacity] = MostOpaque(under);
    EXPECT_LT(opacity, 0.01f) << key << ": " << part << " stays drawn under the top page's items";
    bar->Close();
    context_->Update();
  }
}

} // namespace
} // namespace pbr
