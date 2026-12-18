// The composer's "+" and its card on a phone, after iMessage's (Hongwei 2026-12-17): the plus presses as the round
// buttons do (RoundButtonPress, press-hold); its card is our card colour, frosted glass while Transparency is on, grows
// out of the button's corner a little past its size and settles, and shrinks back into it when it closes.
// Real stylesheets, real pointer input through the engine and one test clock for the engine and the press.
#include "view/ContextMenuHost.h"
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
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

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

/** Counts the clicks that reach the plus's own handler. */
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

std::vector<ContextMenuAction> CardActions() {
  std::vector<ContextMenuAction> actions;
  for (const char* id : {"camera", "photos", "file"}) {
    ContextMenuAction action;
    action.id = id;
    action.label = id;
    action.icon = "../icons/v2/plus-bold.svg";
    action.run = [] {};
    actions.push_back(std::move(action));
  }
  return actions;
}

constexpr const char* kContext = "plus-card-test";

class PlusCardTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {400, 844});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // A chat's composer row on a phone: the plus at its left end, as composer.rml draws it.
    document = context->LoadDocumentFromMemory(
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0;\">"
        "<div class=\"shell-layer-compact\" style=\"position: absolute; top: 0; left: 0; width: 400px; "
        "height: 844px;\"><div class=\"shell-chat-overlay\" style=\"position: absolute; top: 0; left: 0; "
        "width: 400px; height: 844px;\"><div class=\"prompt-composer-row\" style=\"position: absolute; left: 14px; "
        "right: 14px; bottom: 40px; height: 46px; margin: 0; padding: 0;\">"
        "<button class=\"prompt-plus-btn press-hold\" type=\"button\" id=\"plus\">"
        "<svg class=\"prompt-plus-icon\" src=\"../icons/v2/plus-bold.svg\" width=\"24\" height=\"24\"></svg>"
        "</button></div></div></div></body></rml>");
    ASSERT_NE(document, nullptr);
    document->Show();
    press.Attach(document);
    plus = document->GetElementById("plus");
    ASSERT_NE(plus, nullptr);
    plus->AddEventListener(ui::EventId::Click, &clicks);
    ContextMenuHost::Instance().Install(context);
    ContextMenuHost::Instance().SetCompactLayout(true);
    Frames(30);
  }

  void TearDown() override {
    ContextMenuHost::Instance().Dismiss();
    ContextMenuHost::Instance().Update();
    ContextMenuHost::Instance().SetCompactLayout(false);
    ContextMenuHost::Instance().SetFrost(true);
    ContextMenuHost::Instance().Install(nullptr);
    press.Detach();
    if (plus) {
      plus->RemoveEventListener(ui::EventId::Click, &clicks);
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

  /** One frame as the shell runs it: the listeners' ticks, then the engine. */
  void Frames(const int count) {
    for (int i = 0; i < count; ++i) {
      clock.now += 1.0 / 60.0;
      press.Tick();
      ContextMenuHost::Instance().Update();
      context->Update();
      context->Render();
    }
  }

  void Tap(ui::Element* element) {
    const ui::Vector2f centre =
        element->GetAbsoluteOffset(ui::BoxArea::Border) + element->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    context->ProcessMouseMove(static_cast<int>(centre.x), static_cast<int>(centre.y), 0);
    context->ProcessMouseButtonDown(0, 0);
    Frames(1);
    context->ProcessMouseButtonUp(0, 0);
  }

  void OpenCard() {
    ContextMenuHost::Instance().ShowActionsPopoverLeftAligned(plus, CardActions(), {}, /*above=*/true);
    panel = document->GetElementById("context-menu-panel");
    ASSERT_NE(panel, nullptr);
  }

  /** How big the engine draws `element` against its size at rest, measured across its middle (Element::Project). */
  static float Scale(ui::Element* element) {
    const ui::Vector2f centre =
        element->GetAbsoluteOffset(ui::BoxArea::Border) + element->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    ui::Vector2f left = centre;
    ui::Vector2f right = centre + ui::Vector2f(10.f, 0.f);
    if (!element->Project(left) || !element->Project(right)) {
      return 0.f;
    }
    return 10.f / (right.x - left.x);
  }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::Element* plus = nullptr;
  ui::Element* panel = nullptr;
  Clicks clicks;
  RoundButtonPress press{[this]() {
    return RoundButtonPress::Clock::time_point(
        std::chrono::duration_cast<RoundButtonPress::Clock::duration>(std::chrono::duration<double>(clock.now)));
  }};
};

// The plus presses as our round buttons do: a quick tap swells it in full before its card opens, then it springs back.
TEST_F(PlusCardTest, ThePlusSwellsInFullBeforeItsCardOpens) {
  Tap(plus);
  Frames(1);
  EXPECT_EQ(clicks.count, 0) << "the card waits for the press";
  EXPECT_TRUE(plus->IsClassSet(RoundButtonPress::kPressedClass));
  float largest = 0.f;
  while (clicks.count == 0 && clock.now < 1.0) {
    largest = std::max(largest, Scale(plus));
    Frames(1);
  }
  ASSERT_EQ(clicks.count, 1);
  EXPECT_NEAR(largest, 1.12f, 0.01f) << "swollen in full, as a round button";
  Frames(40);
  EXPECT_NEAR(Scale(plus), 1.f, 0.001f) << "and back to its size";
}

// The card starts at the plus's left edge, 8dp over it, and grows out of that corner: small at first, a little past its
// size, then settled.
TEST_F(PlusCardTest, TheCardGrowsOutOfThePlusPastItsSizeAndSettles) {
  OpenCard();
  Frames(1);
  const ui::Vector2f plus_at = plus->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f at = panel->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = panel->GetBox().GetSize(ui::BoxArea::Border);
  EXPECT_NEAR(at.x, plus_at.x, 1.f) << "left edges together";
  EXPECT_NEAR(at.y + size.y, plus_at.y - 8.f, 1.f) << "8dp over the plus";
  const ui::ComputedValues& values = panel->GetComputedValues();
  EXPECT_NEAR(values.transform_origin_x().value, 0.f, 0.5f) << "it grows out of the plus's corner";
  EXPECT_NEAR(values.transform_origin_y().value, size.y, 0.5f) << "its bottom one, over the plus";
  EXPECT_GE(size.x, 180.f);

  const float first = Scale(panel);
  float largest = first;
  const double opened = clock.now;
  while (clock.now - opened < Motion::kMenuPop.seconds + 0.1) {
    Frames(1);
    largest = std::max(largest, Scale(panel));
  }
  EXPECT_LT(first, 0.8f) << "it starts small";
  EXPECT_GT(largest, 1.03f) << "it swells past its size";
  EXPECT_LT(largest, 1.1f);
  EXPECT_NEAR(Scale(panel), 1.f, 0.001f) << "and settles";
  EXPECT_NEAR(panel->GetComputedValues().opacity(), 1.f, 0.001f);
}

// Under a plus near the top of a screen (Home's), it opens 8dp below it and grows out of its top corner.
TEST_F(PlusCardTest, BelowThePlusItGrowsOutOfTheTopCorner) {
  ui::Element* row = plus->GetParentNode();
  row->SetProperty("top", "60px");
  row->SetProperty("bottom", "auto");
  Frames(1);
  ContextMenuHost::Instance().ShowActionsPopoverLeftAligned(plus, CardActions());
  panel = document->GetElementById("context-menu-panel");
  ASSERT_NE(panel, nullptr);
  Frames(1);
  const ui::Vector2f plus_at = plus->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f plus_size = plus->GetBox().GetSize(ui::BoxArea::Border);
  EXPECT_NEAR(panel->GetAbsoluteOffset(ui::BoxArea::Border).y, plus_at.y + plus_size.y + 8.f, 1.f) << "8dp under it";
  EXPECT_NEAR(panel->GetAbsoluteOffset(ui::BoxArea::Border).x, plus_at.x, 1.f);
  EXPECT_NEAR(panel->GetComputedValues().transform_origin_x().value, 0.f, 0.5f);
  EXPECT_NEAR(panel->GetComputedValues().transform_origin_y().value, 0.f, 0.5f) << "its top corner";
}

// Transparency on: see-through glass over a blur, our card colour. Off: the same colour, solid. Both on the card's
// material, an empty layer under the rows (the engine blurs no backdrop behind an element with children).
TEST_F(PlusCardTest, TheCardIsFrostedGlassOnlyWhileTransparencyIsOn) {
  const auto material_of = [](ui::Element* card) -> ui::Element* {
    ui::ElementList found;
    card->GetElementsByClassName(found, "context-menu-material");
    return found.size() == 1 && found[0]->GetNumChildren() == 0 ? found[0] : nullptr;
  };
  ContextMenuHost::Instance().SetFrost(true);
  OpenCard();
  Frames(30);
  ui::Element* layer = panel->GetParentNode();
  ASSERT_NE(layer, nullptr);
  EXPECT_TRUE(layer->IsClassSet("context-menu-layer--frost"));
  ui::Element* material = material_of(panel);
  ASSERT_NE(material, nullptr);
  EXPECT_EQ(panel->GetComputedValues().background_color().alpha, 0) << "the card itself is clear";
  EXPECT_FALSE(panel->GetComputedValues().has_backdrop_filter());
  const ui::Colourb glass = material->GetComputedValues().background_color();
  EXPECT_LT(glass.alpha, 255) << "see-through";
  EXPECT_GT(glass.alpha, 128);
  EXPECT_EQ(glass.red, 255) << "the card's white";
  EXPECT_TRUE(material->GetComputedValues().has_backdrop_filter());
  EXPECT_NEAR(material->GetComputedValues().border_top_left_radius(), 22.f, 0.5f);
  EXPECT_NEAR(material->GetBox().GetSize(ui::BoxArea::Border).x, panel->GetBox().GetSize(ui::BoxArea::Border).x, 0.5f);
  EXPECT_NEAR(material->GetBox().GetSize(ui::BoxArea::Border).y, panel->GetBox().GetSize(ui::BoxArea::Border).y, 0.5f);
  ContextMenuHost::Instance().Dismiss();
  Frames(30);

  ContextMenuHost::Instance().SetFrost(false);
  OpenCard();
  Frames(30);
  layer = panel->GetParentNode();
  ASSERT_NE(layer, nullptr);
  EXPECT_FALSE(layer->IsClassSet("context-menu-layer--frost"));
  material = material_of(panel);
  ASSERT_NE(material, nullptr);
  const ui::Colourb solid = material->GetComputedValues().background_color();
  EXPECT_EQ(solid.alpha, 255);
  EXPECT_EQ(solid.red, 255);
  EXPECT_FALSE(material->GetComputedValues().has_backdrop_filter());
}

// Bigger than the old card: 18dp labels on 52dp rows, 32dp icon discs.
TEST_F(PlusCardTest, TheRowsAreBigEnoughToReadAtAGlance) {
  OpenCard();
  Frames(30);
  ui::ElementList labels;
  panel->GetElementsByClassName(labels, "context-menu-item-label");
  ASSERT_EQ(labels.size(), 3u);
  EXPECT_NEAR(labels[0]->GetComputedValues().font_size(), 18.f, 0.01f);
  ui::ElementList rows;
  panel->GetElementsByClassName(rows, "context-menu-item");
  ASSERT_EQ(rows.size(), 3u);
  EXPECT_NEAR(rows[0]->GetBox().GetSize(ui::BoxArea::Border).y, 52.f, 0.5f);
  ui::ElementList icons;
  panel->GetElementsByClassName(icons, "context-menu-item-icon");
  ASSERT_EQ(icons.size(), 3u);
  EXPECT_NEAR(icons[0]->GetBox().GetSize(ui::BoxArea::Border).x, 32.f, 0.5f);
}

// Closing: the menu is closed at once (no ids, no taps), the card shrinks back into the plus, then its layer goes.
TEST_F(PlusCardTest, TheCardShrinksBackIntoThePlusWhenItCloses) {
  OpenCard();
  Frames(40);
  ContextMenuHost::Instance().Dismiss();
  EXPECT_FALSE(ContextMenuHost::Instance().IsOpen());
  EXPECT_EQ(document->GetElementById("context-menu-panel"), nullptr) << "its ids go with the menu";
  ui::ElementList closing;
  document->GetElementsByClassName(closing, "context-menu-layer--closing");
  ASSERT_EQ(closing.size(), 1u) << "it stays a moment to shrink";
  ui::ElementList cards;
  closing[0]->GetElementsByClassName(cards, "context-menu-panel");
  ASSERT_EQ(cards.size(), 1u);
  ui::Element* leaving = cards[0];
  Frames(1);
  const float start = Scale(leaving);
  Frames(static_cast<int>(Motion::kMenuClose.seconds * 60.f * 0.75f));
  EXPECT_LT(Scale(leaving), start) << "smaller";
  EXPECT_LT(leaving->GetComputedValues().opacity(), 0.8f) << "and fading";

  std::this_thread::sleep_for(std::chrono::milliseconds(Motion::kMenuClose.CommitDelayMs() + 30));
  Frames(1);
  closing.clear();
  document->GetElementsByClassName(closing, "context-menu-layer--closing");
  EXPECT_TRUE(closing.empty()) << "then the layer goes";
}

// The stylesheet runs the card's moves as long as Motion says (the host waits for the close that long).
TEST(PlusCardStylesheetTest, TheCardsMotionsTakeMotionsTimes) {
  const std::string css = Asset("themes/components.rcss");
  EXPECT_NE(css.find("animation: 0.4s cubic-out context-menu-pop;"), std::string::npos) << "Motion::kMenuPop";
  EXPECT_NE(css.find("animation: 0.16s cubic-in context-menu-pop-out;"), std::string::npos) << "Motion::kMenuClose";
  EXPECT_FLOAT_EQ(Motion::kMenuPop.seconds, 0.4f);
  EXPECT_FLOAT_EQ(Motion::kMenuClose.seconds, 0.16f);
}

} // namespace
} // namespace pp::dude::view
