// A chat pushed over the Chats list, with the real stylesheets and a clock the test moves, driven as ShellHost drives
// it (PushMotion): the chat, just built, slides in from the right while the list drifts 30% to the left and dims; a
// list drawn again under the open chat rests there; and both go back with the chat's slide out. Where the engine put
// them is read from its transforms: the old percent slide of a page just built did not move at all.
#include "view/shell/PushMotion.h"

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

constexpr const char* kContext = "push-motion-layout-test";
constexpr int kWidth = 400;

class PushMotionLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {kWidth, 844});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // The base layer as ShellLayoutRml draws it with a chat open over Chats.
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0;\">"
                            "<div id=\"shell-root\" class=\"shell-root\" style=\"width: 400dp; height: 844dp;\">"
                            "<div class=\"shell-layer shell-layer-base shell-layer-compact\" id=\"shell-base-layer\">"
                            "</div></div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    Frames(1);
  }

  void TearDown() override {
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  /** ShellHost opening a chat: the shell drawn again with the list under the chat, then PlayPageEnter (`push`). */
  void OpenChat(const bool push = true) {
    document->GetElementById("shell-base-layer")
        ->SetInnerRML(
            "<div class=\"shell-nav-page shell-nav-page--under-overlay\" id=\"shell-nav-page\">"
            "<div class=\"shell-pane-body\" id=\"pane-body-sidebar\"></div>"
            "<div class=\"shell-under-dim\"></div></div>"
            "<div class=\"shell-chat-overlay\" id=\"shell-chat-overlay\"></div>");
    under = document->GetElementById("shell-nav-page");
    chat = document->GetElementById("shell-chat-overlay");
    ui::ElementList dims;
    under->GetElementsByClassName(dims, "shell-under-dim");
    dim = dims.empty() ? nullptr : dims.front();
    if (push) {
      pp::dude::view::PushMotion::SlideIn(chat, under, kWidth);
    }
  }

  /** ShellHost::BeginAnimatedDismiss for the chat: it slides out to the right and the list comes back with it. */
  void SlideChatOut() { pp::dude::view::PushMotion::SlideOut(chat, under, 0.f, kWidth); }

  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock.now += 1.0 / 60.0;
      context->Update();
      context->Render(); // the engine works out transforms as it draws
    }
  }

  /** How far the engine moved `e` sideways, in percent of the window: the window point at its left edge, taken back
      into its own plane, lands that far to the left of it. */
  float ShiftPercent(ui::Element* e) {
    const ui::Vector2f at = e->GetAbsoluteOffset(ui::BoxArea::Border);
    ui::Vector2f point = at;
    if (!e->Project(point)) {
      return 0.f;
    }
    return (at.x - point.x) * 100.f / kWidth;
  }
  float DimOpacity() { return dim->GetComputedValues().opacity(); }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::Element* under = nullptr;
  ui::Element* chat = nullptr;
  ui::Element* dim = nullptr;
};

TEST_F(PushMotionLayoutTest, TheListDriftsLeftAsTheChatSlidesInAndRestsThere) {
  OpenChat();
  ASSERT_NE(dim, nullptr);
  Frames(1);
  // One frame in (1/60 s of the 0.3 s ease out).
  EXPECT_GT(ShiftPercent(under), -6.f) << "starts at home";
  EXPECT_LT(DimOpacity(), 0.2f);
  EXPECT_GT(ShiftPercent(chat), 80.f) << "while the chat starts at the right edge";
  Frames(7);
  EXPECT_LT(ShiftPercent(chat), 95.f) << "the chat slides in";
  EXPECT_GT(ShiftPercent(chat), 5.f);
  EXPECT_LT(ShiftPercent(under), -5.f) << "on its way";
  EXPECT_GT(ShiftPercent(under), -29.f);
  Frames(20);
  EXPECT_NEAR(ShiftPercent(under), -30.f, 0.2f) << "covered";
  EXPECT_NEAR(DimOpacity(), 1.f, 0.01f);
  EXPECT_NEAR(ShiftPercent(chat), 0.f, 0.2f);
  OpenChat(/*push=*/false); // the shell drawn again with the chat still open
  Frames(2);
  EXPECT_NEAR(ShiftPercent(under), -30.f, 0.2f) << "a list drawn again under the chat rests covered";
  EXPECT_NEAR(ShiftPercent(chat), 0.f, 0.2f);
}

TEST_F(PushMotionLayoutTest, TheListComesBackWithTheChatsSlideOut) {
  OpenChat();
  Frames(30);
  SlideChatOut();
  Frames(6);
  EXPECT_GT(ShiftPercent(under), -29.f) << "on its way home";
  EXPECT_LT(ShiftPercent(under), -1.f);
  EXPECT_GT(ShiftPercent(chat), 5.f);
  EXPECT_LT(ShiftPercent(chat), 95.f);
  Frames(20);
  EXPECT_NEAR(ShiftPercent(under), 0.f, 0.2f) << "home with the chat gone";
  EXPECT_NEAR(DimOpacity(), 0.f, 0.01f);
  EXPECT_NEAR(ShiftPercent(chat), 100.f, 0.5f);
}

} // namespace
} // namespace pbr
