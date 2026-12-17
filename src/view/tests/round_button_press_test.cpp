// A round button's press is seen before its action takes it away (RoundButtonPress, components.rcss Press): a quick
// tap's click waits for the swell, which the button shows in full where it is; a press held past it clicks at once.
// Real stylesheets, real pointer input through the engine and one test clock for the engine and the listener.
#include "view/shell/Motion.h"
#include "view/shell/RoundButtonPress.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>
#include <ui/dom/EventListener.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace pp::dude::view {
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

/** Counts the clicks that reach the button's own handler. */
class Clicks : public ui::EventListener {
public:
  void ProcessEvent(ui::Event&) override { ++count; }
  int count = 0;
};

std::string Asset(const std::string& relative) {
  std::ifstream in((std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string(), std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

constexpr const char* kContext = "round-button-press-test";

class RoundButtonPressTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {400, 844});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // A pushed page's back button as ShellLayoutRml draws it.
    document = context->LoadDocumentFromMemory(
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0;\">"
        "<div class=\"shell-layer-compact\" style=\"position: absolute; top: 0; left: 0; width: 400px; "
        "height: 844px;\">"
        "<button class=\"shell-back-btn shell-circle-btn\" type=\"button\" id=\"back\">"
        "<span class=\"shell-circle-btn-face\" id=\"face\"></span></button></div></body></rml>");
    ASSERT_NE(document, nullptr);
    document->Show();
    press.Attach(document);
    button = document->GetElementById("back");
    face = document->GetElementById("face");
    button->AddEventListener(ui::EventId::Click, &clicks);
    Frames(30);
  }

  void TearDown() override {
    press.Detach();
    if (button) {
      button->RemoveEventListener(ui::EventId::Click, &clicks);
    }
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
  }

  /** One frame as the shell runs it: the listener's tick, then the engine. */
  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock.now += 1.0 / 60.0;
      press.Tick();
      context->Update();
      context->Render();
    }
  }
  void FingerDown() {
    const ui::Vector2f centre =
        face->GetAbsoluteOffset(ui::BoxArea::Border) + face->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    context->ProcessMouseMove(static_cast<int>(centre.x), static_cast<int>(centre.y), 0);
    context->ProcessMouseButtonDown(0, 0);
  }
  void FingerUp() { context->ProcessMouseButtonUp(0, 0); }

  /** How big the engine drew the disc against its size at rest (Element::Project, as press_test). */
  float Scale() const {
    const ui::Vector2f centre =
        face->GetAbsoluteOffset(ui::BoxArea::Border) + face->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    ui::Vector2f point = centre + ui::Vector2f(10.f, 0.f);
    if (!face->Project(point)) {
      return 0.f;
    }
    return 10.f / (point.x - centre.x);
  }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::Element* button = nullptr;
  ui::Element* face = nullptr;
  Clicks clicks;
  RoundButtonPress press{[this]() {
    return RoundButtonPress::Clock::time_point(
        std::chrono::duration_cast<RoundButtonPress::Clock::duration>(std::chrono::duration<double>(clock.now)));
  }};
};

TEST_F(RoundButtonPressTest, AQuickTapShowsTheWholeSwellBeforeItsActionRuns) {
  FingerDown();
  Frames(2);
  FingerUp(); // a tap of two frames: the finger is up long before the swell is done
  Frames(1);
  EXPECT_EQ(clicks.count, 0) << "the action waits for the press";
  EXPECT_TRUE(button->IsClassSet(RoundButtonPress::kPressedClass));
  EXPECT_TRUE(press.SecondsUntilDue().has_value()) << "the shell wakes for it";
  float largest = 0.f;
  while (clicks.count == 0 && clock.now < 1.0) {
    largest = std::max(largest, Scale());
    Frames(1);
  }
  ASSERT_EQ(clicks.count, 1) << "then it acts, once";
  EXPECT_NEAR(largest, 1.12f, 0.01f) << "swollen in full, in place, before it acted";
  EXPECT_FALSE(button->IsClassSet(RoundButtonPress::kPressedClass)) << "and springs back as it acts";
  EXPECT_FALSE(press.SecondsUntilDue().has_value());
  Frames(30);
  EXPECT_EQ(clicks.count, 1);
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
}

TEST_F(RoundButtonPressTest, TheWaitIsTheSwellsTimeFromThePress) {
  const double pressed = clock.now;
  FingerDown();
  Frames(1);
  FingerUp();
  while (clicks.count == 0 && clock.now < 1.0) {
    Frames(1);
  }
  const double waited = clock.now - pressed;
  EXPECT_GE(waited, Motion::kPress.seconds - 1e-6);
  EXPECT_LT(waited, Motion::kPress.seconds + 1.5 / 60.0) << "no longer than the swell, to the frame";
  const std::string css = Asset("themes/components.rcss");
  const size_t rule = css.find(".shell-circle-btn.shell-circle-btn--pressed .shell-circle-btn-face,");
  ASSERT_NE(rule, std::string::npos) << "the mark swells as :active does";
  EXPECT_NE(css.find("transition: transform 0.1s cubic-out;", rule), std::string::npos) << "Motion::kPress";
}

TEST_F(RoundButtonPressTest, APressHeldPastTheSwellActsOnRelease) {
  FingerDown();
  Frames(12); // 0.2 s
  EXPECT_EQ(clicks.count, 0);
  FingerUp();
  EXPECT_EQ(clicks.count, 1) << "at once, as before";
  EXPECT_FALSE(button->IsClassSet(RoundButtonPress::kPressedClass));
}

TEST_F(RoundButtonPressTest, AClickWithNoPressBehindItActsAtOnce) {
  button->Click(); // the keyboard, a program
  EXPECT_EQ(clicks.count, 1);
  EXPECT_FALSE(press.SecondsUntilDue().has_value());
}

TEST_F(RoundButtonPressTest, AButtonGoneWhileItsClickWaitsClicksNothing) {
  FingerDown();
  Frames(1);
  FingerUp();
  Frames(1);
  button->RemoveEventListener(ui::EventId::Click, &clicks);
  button->GetParentNode()->RemoveChild(button); // a full SyncLayout rebuilt the page meanwhile
  button = nullptr;
  Frames(20);
  EXPECT_EQ(clicks.count, 0);
  EXPECT_FALSE(press.SecondsUntilDue().has_value());
}

TEST_F(RoundButtonPressTest, ADisabledButtonIsLeftAlone) {
  button->SetAttribute("disabled", "");
  FingerDown();
  Frames(1);
  EXPECT_FALSE(button->IsClassSet(RoundButtonPress::kPressedClass));
  FingerUp();
  Frames(10);
  EXPECT_FALSE(press.SecondsUntilDue().has_value());
}

} // namespace
} // namespace pp::dude::view
