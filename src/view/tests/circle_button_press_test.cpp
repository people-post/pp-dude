// The phone's round button (back, menu, close …) pressed and let go, with the real stylesheets and a clock the test
// moves: under the finger its glass disc swells at once; let go, it springs back a little past its size and settles.
// How big the engine drew the disc is read from its transform.
#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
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

constexpr const char* kContext = "circle-button-press-test";

class CircleButtonPressTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {400, 844});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // A chat's back button as ShellLayoutRml draws it.
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0;\">"
                            "<div class=\"shell-layer shell-layer-base shell-layer-compact\">"
                            "<button class=\"shell-back-btn shell-circle-btn\" type=\"button\" id=\"back\">"
                            "<span class=\"shell-circle-btn-face\" id=\"face\"></span></button></div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    button = document->GetElementById("back");
    face = document->GetElementById("face");
    ASSERT_NE(button, nullptr);
    ASSERT_NE(face, nullptr);
    Frames(30);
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

  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock.now += 1.0 / 60.0;
      context->Update();
      context->Render(); // the engine works out transforms as it draws
    }
  }

  /** How big the engine drew the disc, against its 44dp at rest: a window point 10px right of the disc's centre,
      taken back into the disc's own plane, lands 10/scale px from it. */
  float Scale() {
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
};

TEST_F(CircleButtonPressTest, TheDiscSwellsAtOnceUnderTheFinger) {
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
  button->SetPseudoClass("active", true);
  Frames(2); // a transition draws its start on its first frame
  EXPECT_GT(Scale(), 1.04f) << "visibly bigger on the next frame";
  Frames(5); // 0.1s
  EXPECT_NEAR(Scale(), 1.12f, 0.002f) << "swollen in a tenth of a second";
  EXPECT_LE(44.f * Scale(), 52.f) << "and still inside its 52dp target";
}

TEST_F(CircleButtonPressTest, LetGoItSpringsBackPastItsSizeAndSettles) {
  button->SetPseudoClass("active", true);
  Frames(10);
  button->SetPseudoClass("active", false);
  float smallest = 2.f;
  for (int i = 0; i < 24; ++i) { // 0.4s
    Frames(1);
    smallest = std::min(smallest, Scale());
  }
  EXPECT_LT(smallest, 0.995f) << "a spring: a little smaller than at rest on the way back";
  EXPECT_GT(smallest, 0.97f) << "only a little";
  EXPECT_NEAR(Scale(), 1.f, 0.001f) << "then at rest";
}

TEST_F(CircleButtonPressTest, AQuickTapStillShowsAndReleasesFromWhereItGot) {
  button->SetPseudoClass("active", true);
  Frames(2);
  EXPECT_GT(Scale(), 1.04f) << "a tap of two frames is seen";
  button->SetPseudoClass("active", false);
  Frames(1); // the press's last frame: the release starts from it
  const float let_go = Scale();
  EXPECT_LT(let_go, 1.1f) << "no jump to full size";
  Frames(1);
  EXPECT_LT(Scale(), let_go) << "and from there it goes back";
  EXPECT_GT(Scale(), 1.f);
  Frames(30);
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
}

} // namespace
} // namespace pbr
