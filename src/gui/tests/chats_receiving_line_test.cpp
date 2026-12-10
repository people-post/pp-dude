// The Chats header's status line with "Receiving messages…" (ShellHost::SetChatsReceiving,
// DEV/PLAN-ios-background-fetch-and-receiving.md B): one decision with SetChatsLink — the receiving line shows only
// while the link is Online; connecting / offline words win; the window model carries the line's state, its text and
// whether the spinner shows. The line is the same in both layouts (sidebar.rml is shared): run at a phone's width and
// a desktop's.
#include "foundation/i18n/LocalizationService.h"
#include "gui/shell/DataModelHost.h"
#include "gui/shell/ShellHost.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <memory>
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

constexpr const char* kContext = "chats-receiving-line-test";

class ChatsReceivingLineTest : public testing::TestWithParam<int> {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {GetParam(), 800});
    ASSERT_NE(context, nullptr);
    host_ = std::make_unique<ShellHost>();
    ASSERT_TRUE(host_->RegisterWindowModel(context));
    document = context->LoadDocumentFromMemory(
        "<rml><body><div id=\"page\" data-model=\"window\">"
        "<p id=\"line\" data-if=\"chats_link_state != ''\">{{chats_link_text}}</p>"
        "<span id=\"spin\" style=\"width: 5px; height: 5px;\" data-if=\"chats_receiving\"></span>"
        "<span id=\"ok\" style=\"width: 5px; height: 5px;\" data-if=\"chats_link_state == 'ok'\"></span>"
        "</div></body></rml>");
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
  }
  void TearDown() override {
    host_.reset(); // before the engine goes, as a test-scoped host would
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  bool Visible(const char* id) {
    context->Update();
    return document->GetElementById(id)->IsVisible();
  }
  std::string Text() const { return std::string(host_->State().chats_link_text.c_str()); }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  std::unique_ptr<ShellHost> host_;
};

TEST_P(ChatsReceivingLineTest, OnlineAndReceivingShowsTheReceivingLine) {
  host_->SetChatsLink(ChatsLink::Online);
  host_->SetChatsReceiving(true);
  EXPECT_EQ(host_->State().chats_link_state, "receiving");
  EXPECT_TRUE(host_->State().chats_receiving);
  EXPECT_EQ(Text(), Tr("shell.chats.link_online")); // the pill says "receiving"; the line keeps its word
  EXPECT_TRUE(Visible("line"));
  EXPECT_TRUE(Visible("spin"));
  EXPECT_FALSE(Visible("ok"));
}

TEST_P(ChatsReceivingLineTest, ConnectingOrOfflineWordsWin) {
  host_->SetChatsReceiving(true);
  host_->SetChatsLink(ChatsLink::Connecting);
  EXPECT_EQ(host_->State().chats_link_state, "connecting");
  EXPECT_FALSE(host_->State().chats_receiving);
  EXPECT_EQ(Text(), Tr("shell.chats.link_connecting"));
  EXPECT_FALSE(Visible("spin"));

  host_->SetChatsLink(ChatsLink::Offline);
  EXPECT_EQ(host_->State().chats_link_state, "offline");
  EXPECT_FALSE(host_->State().chats_receiving);
  EXPECT_EQ(Text(), Tr("shell.chats.link_offline"));
  EXPECT_FALSE(Visible("spin"));

  host_->SetChatsLink(ChatsLink::Unknown);
  EXPECT_FALSE(host_->State().chats_receiving);
  EXPECT_FALSE(Visible("line")) << "unknown: nothing, receiving or not";

  // Online again while still receiving: the receiving line comes back.
  host_->SetChatsLink(ChatsLink::Online);
  EXPECT_TRUE(host_->State().chats_receiving);
  EXPECT_EQ(Text(), Tr("shell.chats.link_online")); // the pill says "receiving"; the line keeps its word
  EXPECT_TRUE(Visible("spin"));
}

TEST_P(ChatsReceivingLineTest, ReceivingOffRestoresTheOnlineLine) {
  host_->SetChatsLink(ChatsLink::Online);
  host_->SetChatsReceiving(true);
  ASSERT_TRUE(Visible("spin"));
  host_->SetChatsReceiving(false);
  EXPECT_EQ(host_->State().chats_link_state, "ok");
  EXPECT_FALSE(host_->State().chats_receiving);
  EXPECT_EQ(Text(), Tr("shell.chats.link_online"));
  EXPECT_FALSE(Visible("spin"));
  EXPECT_TRUE(Visible("ok"));

  host_->SetChatsReceiving(false); // the same value: nothing changes
  EXPECT_EQ(Text(), Tr("shell.chats.link_online"));
}

INSTANTIATE_TEST_SUITE_P(PhoneAndDesktopWidths, ChatsReceivingLineTest, testing::Values(390, 1280));

} // namespace
} // namespace pbr
