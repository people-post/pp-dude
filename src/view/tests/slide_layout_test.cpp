// The shell's slides with the real stylesheets and a clock the test moves, driven as ShellHost drives them (Slide):
// a chat pushed over the Chats list, which drifts 30% to the left and dims under it; the AI drawer in from the left
// over its scrim; a sheet up from the bottom over its scrim. Each comes to rest where the stylesheet has it, and goes
// back out the same way. Where the engine put them is read with Element::Project: the old percent slides and the
// sheet's inline moves did not move these pages at all.
#include "view/shell/Slide.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <ui/base/ID.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace pbr {
namespace {

using pp::dude::view::Slide;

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

/** `e` has a value of its own for `id` (set inline, as a slide sets it), not one from the stylesheet. */
bool Inline(ui::Element* e, const ui::PropertyId id) {
  return e->GetLocalStyleProperties().count(id) > 0;
}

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

constexpr const char* kContext = "slide-layout-test";
constexpr int kWidth = 400;
constexpr int kHeight = 844;

class SlideLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {kWidth, kHeight});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // The shell root as ShellLayoutRml draws it: the base layer, the AI drawer's host, a mount for a sheet's layer.
    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0;\">"
                            "<div id=\"shell-root\" class=\"shell-root\" style=\"width: 400dp; height: 844dp;\">"
                            "<div class=\"shell-layer shell-layer-base shell-layer-compact\" id=\"shell-base-layer\">"
                            "</div><div id=\"shell-ai-drawer-host\" class=\"shell-drawer-host\"></div>"
                            "<div id=\"overlays\"></div></div></body></rml>";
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
            "<div class=\"shell-nav-page shell-nav-page--under\" id=\"shell-nav-page\">"
            "<div class=\"shell-pane-body\" id=\"pane-body-sidebar\"></div>"
            "<div class=\"shell-under-dim\"></div></div>"
            "<div class=\"shell-chat-overlay\" id=\"shell-chat-overlay\"></div>");
    under = document->GetElementById("shell-nav-page");
    chat = document->GetElementById("shell-chat-overlay");
    dim = FirstWithClass(under, "shell-under-dim");
    if (push) {
      Slide::Push(chat, under, kWidth).Play(1.f, 0.f);
    }
  }

  /** ShellHost::OpenAiDrawer: the drawer's layer drawn into its host (ShellLayoutRml::AiDrawer), then it slides in. */
  void OpenDrawer() {
    document->GetElementById("shell-ai-drawer-host")
        ->SetInnerRML(
            "<div class=\"shell-layer shell-layer-compact shell-drawer-layer\">"
            "<div class=\"shell-scrim shell-drawer-scrim\"></div>"
            "<div class=\"shell-drawer\"><div class=\"shell-drawer-edge\"></div>"
            "<div class=\"shell-drawer-body\" id=\"shell-ai-drawer-mount\"></div></div></div>");
    drawer = FirstWithClass(document, "shell-drawer");
    scrim = FirstWithClass(document, "shell-drawer-scrim");
    Slide::Drawer(drawer, scrim, kWidth).Play(1.f, 0.f);
  }

  /** ShellHost pushing a sheet: its layer drawn (ShellLayoutRml), then it rises (Slide::Sheet, the window's height). */
  void OpenSheet() {
    document->GetElementById("overlays")
        ->SetInnerRML(
            "<div class=\"shell-layer shell-layer-overlay shell-layer-sheet\">"
            "<div class=\"shell-scrim\"></div>"
            "<div class=\"shell-page-sheet shell-page-sheet--large\" id=\"sheet\">"
            "<div class=\"shell-overlay-body shell-layer-compact\"></div></div></div>");
    sheet = document->GetElementById("sheet");
    scrim = FirstWithClass(document, "shell-scrim");
    Slide::Sheet(sheet, kHeight).Play(1.f, 0.f);
  }

  static ui::Element* FirstWithClass(ui::Element* root, const char* name) {
    ui::ElementList found;
    root->GetElementsByClassName(found, name);
    return found.empty() ? nullptr : found.front();
  }

  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock.now += 1.0 / 60.0;
      context->Update();
      context->Render(); // the engine works out transforms as it draws
    }
  }

  /** How far the engine moved `e` from where it is laid out, in percent of the window: the window point at its
      corner, taken back into its own plane, lands that far the other way. */
  static ui::Vector2f Moved(ui::Element* e) {
    const ui::Vector2f at = e->GetAbsoluteOffset(ui::BoxArea::Border);
    ui::Vector2f point = at;
    if (!e->Project(point)) {
      return {0.f, 0.f};
    }
    return {(at.x - point.x) * 100.f / kWidth, (at.y - point.y) * 100.f / kHeight};
  }
  static float ShiftPercent(ui::Element* e) { return Moved(e).x; }
  static float DropPercent(ui::Element* e) { return Moved(e).y; }
  static float Opacity(ui::Element* e) { return e->GetComputedValues().opacity(); }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::Element* under = nullptr;
  ui::Element* chat = nullptr;
  ui::Element* dim = nullptr;
  ui::Element* drawer = nullptr;
  ui::Element* sheet = nullptr;
  ui::Element* scrim = nullptr;
};

TEST_F(SlideLayoutTest, AChatSlidesInFromTheRightAndTheListDriftsLeftAndDimsUnderIt) {
  OpenChat();
  ASSERT_NE(dim, nullptr);
  Frames(2); // a slide draws its start on its first frame
  EXPECT_GT(ShiftPercent(under), -10.f) << "starts at home";
  EXPECT_LT(Opacity(dim), 0.5f);
  EXPECT_GT(ShiftPercent(chat), 60.f) << "while the chat starts at the right edge";
  Frames(6);
  EXPECT_LT(ShiftPercent(chat), 95.f) << "the chat slides in";
  EXPECT_GT(ShiftPercent(chat), 5.f);
  EXPECT_LT(ShiftPercent(under), -5.f) << "on its way";
  EXPECT_GT(ShiftPercent(under), -29.f);
  Frames(20);
  EXPECT_NEAR(ShiftPercent(under), -30.f, 0.2f) << "covered: the stylesheet's -30%";
  EXPECT_NEAR(Opacity(dim), 1.f, 0.01f);
  EXPECT_NEAR(ShiftPercent(chat), 0.f, 0.2f);
  EXPECT_FALSE(Inline(under, ui::PropertyId::Transform)) << "at rest on the stylesheet";
  OpenChat(/*push=*/false); // the shell drawn again with the chat still open
  Frames(2);
  EXPECT_NEAR(ShiftPercent(under), -30.f, 0.2f) << "a list drawn again under the chat rests covered";
  EXPECT_NEAR(ShiftPercent(chat), 0.f, 0.2f);
}

TEST_F(SlideLayoutTest, TheListComesBackWithTheChatsSlideOut) {
  OpenChat();
  Frames(30);
  Slide::Push(chat, under, kWidth).Play(0.f, 1.f); // ShellHost::BeginAnimatedDismiss
  Frames(6);
  EXPECT_GT(ShiftPercent(under), -29.f) << "on its way home";
  EXPECT_LT(ShiftPercent(under), -1.f);
  EXPECT_GT(ShiftPercent(chat), 5.f);
  EXPECT_LT(ShiftPercent(chat), 95.f);
  Frames(20);
  EXPECT_NEAR(ShiftPercent(under), 0.f, 0.2f) << "home with the chat gone";
  EXPECT_NEAR(Opacity(dim), 0.f, 0.01f);
  EXPECT_NEAR(ShiftPercent(chat), 100.f, 0.5f);
}

TEST_F(SlideLayoutTest, TheDrawerSlidesInFromTheLeftOverItsScrimAndOutAgain) {
  OpenDrawer();
  ASSERT_NE(drawer, nullptr);
  ASSERT_NE(scrim, nullptr);
  Frames(2);
  EXPECT_LT(ShiftPercent(drawer), -40.f) << "starts out of sight on the left (it never moved before)";
  EXPECT_LT(Opacity(scrim), 0.6f);
  Frames(4);
  EXPECT_GT(ShiftPercent(drawer), -40.f) << "on its way";
  EXPECT_LT(ShiftPercent(drawer), -1.f);
  Frames(15); // 0.25s
  EXPECT_NEAR(ShiftPercent(drawer), 0.f, 0.2f);
  EXPECT_NEAR(Opacity(scrim), 1.f, 0.01f);
  EXPECT_FALSE(Inline(drawer, ui::PropertyId::Transform)) << "at rest on the stylesheet";

  Slide::Drawer(drawer, scrim, kWidth).Play(0.f, 1.f); // its scrim or its close: ShellHost::BeginAnimatedDismiss
  Frames(4);
  EXPECT_LT(ShiftPercent(drawer), -5.f) << "on its way out";
  EXPECT_GT(ShiftPercent(drawer), -80.f);
  Frames(15);
  EXPECT_NEAR(ShiftPercent(drawer), -100.f, 0.5f) << "out of sight, its edge shadow too";
  EXPECT_NEAR(Opacity(scrim), 0.f, 0.01f);
}

TEST_F(SlideLayoutTest, ASheetRisesFromTheBottomOverItsScrimAndGoesDownAgain) {
  OpenSheet();
  ASSERT_NE(scrim, nullptr);
  Frames(2);
  EXPECT_GT(DropPercent(sheet), 50.f) << "starts below the window (it never moved before)";
  Frames(6);
  EXPECT_LT(DropPercent(sheet), 50.f) << "on its way up";
  EXPECT_GT(DropPercent(sheet), 1.f);
  Frames(20);
  EXPECT_NEAR(DropPercent(sheet), 0.f, 0.2f);
  EXPECT_NEAR(Opacity(scrim), 1.f, 0.01f);
  EXPECT_FALSE(Inline(sheet, ui::PropertyId::Transform)) << "at rest on the stylesheet";

  Slide::Sheet(sheet, kHeight).Play(0.f, 1.f); // its scrim or its close: ShellHost::BeginAnimatedDismiss
  Frames(4);
  EXPECT_GT(DropPercent(sheet), 5.f) << "slides down, no jump";
  EXPECT_LT(DropPercent(sheet), 90.f);
  Frames(20);
  EXPECT_NEAR(DropPercent(sheet), 100.f, 0.5f) << "out of sight";
  EXPECT_NEAR(Opacity(scrim), 0.f, 0.01f);
}

TEST_F(SlideLayoutTest, ASheetLetGoAfterADragSlidesBackFromWhereTheFingerLeftIt) {
  OpenSheet();
  Frames(30);
  const Slide slide = Slide::Sheet(sheet, kHeight);
  slide.Hold(200.f / kHeight); // ShellPageSheetGesture under a finger
  Frames(2);
  EXPECT_NEAR(DropPercent(sheet), 200.f * 100.f / kHeight, 0.2f) << "under the finger";
  EXPECT_LT(Opacity(scrim), 0.9f) << "the page behind brightens as the sheet goes";
  EXPECT_GT(Opacity(scrim), 0.6f);
  Slide::Sheet(sheet, kHeight).Hold(300.f / kHeight); // a later move: built again, from the stylesheet's scrim
  Frames(1);
  EXPECT_NEAR(Opacity(scrim), 1.f - 300.f / kHeight, 0.01f) << "the scrim follows the sheet, not its own last value";
  Slide::Sheet(sheet, kHeight).Play(300.f / kHeight, 0.f); // let go short of closing
  Frames(3);
  EXPECT_GT(DropPercent(sheet), 5.f) << "slides back, no snap";
  Frames(30);
  EXPECT_NEAR(DropPercent(sheet), 0.f, 0.2f);
  EXPECT_FALSE(Inline(scrim, ui::PropertyId::Opacity)) << "at rest on the stylesheet";
}

TEST_F(SlideLayoutTest, AtAHalfStopTheScrimComesBackAsDimAsTheStopHasIt) {
  OpenSheet();
  Frames(30);
  sheet->GetParentNode()->SetClass("shell-layer-sheet--half", true); // a stop the gesture let go at
  sheet->SetClass("shell-page-sheet--half", true);
  Frames(2);
  ASSERT_NEAR(Opacity(scrim), 0.5f, 0.01f);
  Slide::Sheet(sheet, kHeight).Hold(100.f / kHeight);
  Frames(1);
  EXPECT_LT(Opacity(scrim), 0.5f);
  Slide::Sheet(sheet, kHeight).Play(100.f / kHeight, 0.f);
  Frames(30);
  EXPECT_NEAR(Opacity(scrim), 0.5f, 0.01f) << "the stop's own dimness, not full";
}

// A sheet with steps (the people picker on phones, projects/nav-stacks § 4): the step change is a class on the built
// picker, so the stylesheet's transition moves both steps, as a push does: the name step in from the right over the pick,
// which drifts 30% to the left; back the other way. The steps were laid out long before, so their percent moves work.
TEST_F(SlideLayoutTest, ASheetsStepsSlideLikeAPushAndBack) {
  OpenSheet();
  Frames(40);
  FirstWithClass(sheet, "shell-overlay-body")
      ->SetInnerRML(
          "<div class=\"people-picker people-picker--steps\" id=\"picker\">"
          "<div class=\"people-picker-bar row\"><p class=\"people-picker-bar-title\">New group</p></div>"
          "<div class=\"people-picker-steps\">"
          "<div class=\"people-picker-select\" id=\"select\"></div>"
          "<div class=\"people-picker-name\" id=\"name\"></div></div></div>");
  ui::Element* picker = document->GetElementById("picker");
  ui::Element* select = document->GetElementById("select");
  ui::Element* name = document->GetElementById("name");
  Frames(2);
  const float step_width = name->GetBox().GetSize().x * 100.f / kWidth; // the sheet less its sides
  ASSERT_GT(step_width, 80.f);
  EXPECT_NEAR(ShiftPercent(name), step_width, 0.5f) << "the name step waits off to the right";
  EXPECT_NEAR(ShiftPercent(select), 0.f, 0.2f);
  EXPECT_EQ(name->GetComputedValues().pointer_events(), ui::Style::PointerEvents::None) << "out of reach";

  picker->SetClass("people-picker--at-name", true); // Next
  Frames(6);
  EXPECT_LT(ShiftPercent(name), step_width - 5.f) << "on its way in";
  EXPECT_GT(ShiftPercent(name), 5.f);
  EXPECT_LT(ShiftPercent(select), -3.f) << "the pick drifts left under it";
  Frames(20);
  EXPECT_NEAR(ShiftPercent(name), 0.f, 0.2f);
  EXPECT_NEAR(ShiftPercent(select), -0.3f * step_width, 0.5f);
  EXPECT_EQ(select->GetComputedValues().pointer_events(), ui::Style::PointerEvents::None);

  picker->SetClass("people-picker--at-name", false); // the back
  Frames(6);
  EXPECT_GT(ShiftPercent(name), 5.f) << "on its way out";
  Frames(20);
  EXPECT_NEAR(ShiftPercent(name), step_width, 0.5f);
  EXPECT_NEAR(ShiftPercent(select), 0.f, 0.2f);
}

} // namespace
} // namespace pbr
