// A page pushed on phones slides in from the right and back out, by the button or a swipe from wherever the finger let
// go, and the page it covers (the Chats list under a chat) moves with it: 30% of the width to the left and dimmed while
// covered (PushMotion). Explicit animations in dp, run here on a clock the test moves.
#include "view/shell/PushMotion.h"
#include "view/shell/ShellSwipeBackGesture.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/Property.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

namespace pp::dude::view {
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

class TestClock : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return now; }
  double now = 0.0;
};

constexpr float kWidth = 400.f;

// The list, its dim, and the chat over it, at 400 x 900.
constexpr const char* kPushedOverList =
    "<rml><body style=\"margin: 0;\">"
    "<div id=\"under\" style=\"position: absolute; left: 0px; top: 0px; width: 400px; height: 900px;\">"
    "<div class=\"shell-under-dim\" style=\"position: absolute; left: 0px; top: 0px; right: 0px; bottom: 0px;\">"
    "</div></div>"
    "<div id=\"chat\" style=\"position: absolute; left: 0px; top: 0px; width: 400px; height: 900px;\">"
    "<p style=\"display: block; width: 400px; height: 40px;\">Message</p>"
    "</div></body></rml>";

class PushMotionTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ui::SetSystemInterface(&clock_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    context_ = ui::CreateContext("push-motion-test", {400, 900});
    ASSERT_NE(context_, nullptr);
    document_ = context_->LoadDocumentFromMemory(kPushedOverList);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    under_ = document_->GetElementById("under");
    chat_ = document_->GetElementById("chat");
    ui::ElementList dims;
    under_->GetElementsByClassName(dims, "shell-under-dim");
    ASSERT_EQ(dims.size(), 1u);
    dim_ = dims.front();
  }

  void TearDown() override {
    back_.Detach();
    if (context_) {
      ui::RemoveContext("push-motion-test");
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock_.now += 1.0 / 60.0;
      context_->Update();
    }
  }

  /** Where `e` is across, in dp, from its transform ("translateX(-90dp)"); 0 with none. */
  static float At(ui::Element* e) {
    const ui::Property* transform = e->GetLocalProperty("transform");
    if (!transform) {
      return 0.f;
    }
    const std::string text = transform->ToString().c_str();
    const size_t open = text.find('(');
    return open == std::string::npos ? 0.f : std::strtof(text.c_str() + open + 1, nullptr);
  }
  float Dim() { return dim_->GetComputedValues().opacity(); }

  void AttachBack() {
    ShellSwipeBackGesture::AttachOptions options;
    options.chrome_classes = {};
    options.axis_lock = nullptr;
    options.under = under_;
    back_.Attach(chat_, context_, std::move(options), [this]() { ++dismissed_; });
  }
  void Press(const int x, const int y) {
    context_->ProcessMouseMove(x, y, 0);
    context_->ProcessMouseButtonDown(0, 0);
  }
  void DragTo(const int from_x, const int to_x, const int y) {
    for (int x = from_x; x <= to_x; x += 10) {
      context_->ProcessMouseMove(x, y, 0);
      Frames(1);
    }
  }
  void Release() {
    context_->ProcessMouseButtonUp(0, 0);
    Frames(1);
  }

  NullRender renderer_;
  TestClock clock_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  ui::Element* under_ = nullptr;
  ui::Element* chat_ = nullptr;
  ui::Element* dim_ = nullptr;
  ShellSwipeBackGesture back_;
  int dismissed_ = 0;
};

TEST(PushMotionMathTest, ThePageUnderSitsThirtyPercentLeftWhileCovered) {
  EXPECT_FLOAT_EQ(PushMotion::UnderOffsetDp(0.f, kWidth), -120.f);
  EXPECT_FLOAT_EQ(PushMotion::UnderOffsetDp(200.f, kWidth), -60.f);
  EXPECT_FLOAT_EQ(PushMotion::UnderOffsetDp(kWidth, kWidth), 0.f);
  EXPECT_FLOAT_EQ(PushMotion::UnderOffsetDp(-50.f, kWidth), -120.f) << "clamped";
  EXPECT_FLOAT_EQ(PushMotion::UnderOffsetDp(900.f, kWidth), 0.f);
  EXPECT_FLOAT_EQ(PushMotion::UnderOffsetDp(10.f, 0.f), 0.f) << "no width yet: nothing to move";
}

TEST_F(PushMotionTest, AChatSlidesInFromTheRightAndTheListDriftsLeftUnderIt) {
  PushMotion::SlideIn(chat_, under_, kWidth);
  Frames(1); // 1/60 s of the 0.3 s ease out: about a sixth of the way
  EXPECT_GT(At(chat_), 320.f) << "starts at the right edge";
  EXPECT_GT(At(under_), -25.f) << "the list starts at home";
  EXPECT_LT(Dim(), 0.2f);
  Frames(6);
  EXPECT_LT(At(chat_), 300.f) << "on its way";
  EXPECT_GT(At(chat_), 20.f);
  EXPECT_LT(At(under_), -30.f);
  EXPECT_GT(At(under_), -110.f);
  Frames(20);
  EXPECT_FLOAT_EQ(At(chat_), 0.f);
  EXPECT_FLOAT_EQ(At(under_), -120.f);
  EXPECT_NEAR(Dim(), 1.f, 0.001f);
}

TEST_F(PushMotionTest, BackSlidesTheChatOutAndBringsTheListHome) {
  PushMotion::SlideIn(chat_, under_, kWidth);
  Frames(30);
  PushMotion::SlideOut(chat_, under_, 0.f, kWidth);
  Frames(6);
  EXPECT_GT(At(chat_), 80.f) << "on its way out";
  EXPECT_LT(At(chat_), 380.f);
  EXPECT_GT(At(under_), -110.f);
  Frames(20);
  EXPECT_FLOAT_EQ(At(chat_), kWidth);
  EXPECT_FLOAT_EQ(At(under_), 0.f);
  EXPECT_NEAR(Dim(), 0.f, 0.001f);
}

TEST_F(PushMotionTest, TheListFollowsTheFingerAndTheReleaseSlidesOnFromThere) {
  PushMotion::SlideIn(chat_, under_, kWidth);
  Frames(30);
  AttachBack();
  Press(4, 300);
  DragTo(4, 104, 300);
  EXPECT_NEAR(At(chat_), 100.f, 0.5f) << "under the finger";
  EXPECT_NEAR(At(under_), -90.f, 0.5f) << "a quarter uncovered";
  EXPECT_NEAR(Dim(), 0.75f, 0.01f);
  DragTo(114, 204, 300);
  EXPECT_NEAR(At(chat_), 200.f, 0.5f);
  EXPECT_NEAR(At(under_), -60.f, 0.5f);
  Release();
  EXPECT_EQ(dismissed_, 1);
  EXPECT_GT(At(chat_), 200.f) << "slides on from where the finger let go, no jump";
  EXPECT_LT(At(chat_), 390.f);
  Frames(30);
  EXPECT_FLOAT_EQ(At(chat_), kWidth);
  EXPECT_FLOAT_EQ(At(under_), 0.f);
  EXPECT_NEAR(Dim(), 0.f, 0.001f);
}

TEST_F(PushMotionTest, ASwipeLetGoShortSlidesBackFromWhereItWas) {
  PushMotion::SlideIn(chat_, under_, kWidth);
  Frames(30);
  AttachBack();
  Press(4, 300);
  DragTo(4, 64, 300);
  Release();
  EXPECT_EQ(dismissed_, 0) << "short of the threshold";
  EXPECT_GT(At(chat_), 1.f) << "slides back, no jump";
  Frames(30);
  EXPECT_FLOAT_EQ(At(chat_), 0.f);
  EXPECT_FLOAT_EQ(At(under_), -120.f);
  EXPECT_NEAR(Dim(), 1.f, 0.001f);
}

TEST_F(PushMotionTest, AttachingTheSwipeLeavesASlideInRunning) {
  PushMotion::SlideIn(chat_, under_, kWidth);
  Frames(2);
  AttachBack(); // the shell attaches its gestures after a rebuild, while the chat is still sliding in
  Frames(4);
  EXPECT_LT(At(chat_), 350.f) << "still sliding";
  EXPECT_GT(At(chat_), 20.f);
  Frames(20);
  EXPECT_FLOAT_EQ(At(chat_), 0.f);
}

TEST_F(PushMotionTest, NothingUnderMovesOnlyThePage) {
  PushMotion::SlideIn(chat_, nullptr, kWidth);
  Frames(30);
  EXPECT_FLOAT_EQ(At(chat_), 0.f);
  EXPECT_EQ(under_->GetLocalProperty("transform"), nullptr);
  PushMotion::SlideIn(nullptr, nullptr, kWidth); // nothing built: nothing to do
}

} // namespace
} // namespace pp::dude::view
