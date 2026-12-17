// A press (components.rcss, Press), with the real stylesheets and a clock the test moves: under the finger a round
// button's disc, the message box's Send and its microphone each swell at once, and on phones the text fields (the
// message box's pill, the search bars) by less; let go, each springs back a little past its size and settles. One rule
// for the buttons and one for the fields, so each is pressed here the same way. How big the engine drew one is read
// with Element::Project.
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

constexpr const char* kContext = "press-test";

/**
 * What a finger presses, what swells and how much: a round button's disc inside it, Send and the microphone
 * themselves; a field's pill or bar. The engine marks :active every element from the one under the finger up (the
 * round button's rule relies on it too: the finger is on its disc), so a finger on the text presses its pill.
 */
struct Pressable {
  const char* name;
  const char* pressed_id;
  const char* swells_id;
  float swollen;
};

constexpr float kButtonSwell = 1.12f;
constexpr float kFieldSwell = 1.03f;

constexpr Pressable kPressables[] = {
    {"round button", "back", "face", kButtonSwell},
    {"Send", "send", "send", kButtonSwell},
    {"microphone", "mic", "mic", kButtonSwell},
    {"message box", "pill", "pill", kFieldSwell},
    {"search bar", "search", "search", kFieldSwell},
    {"picker search", "picker-search", "picker-search", kFieldSwell},
    {"contacts search", "contacts-search", "contacts-search", kFieldSwell},
};

class PressFixture : public testing::Test {
protected:
  /** The real stylesheets over a round button and the message box's row; `pressed_id` is pressed, `swells_id` swells. */
  void Load(const char* pressed_id, const char* swells_id) {
    ui::SetRenderInterface(&renderer);
    ui::SetSystemInterface(&clock);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {400, 844});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // A chat's back button as ShellLayoutRml draws it, and the phone message box's row (composer.rml).
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
        Asset("themes/colors-light.rcss") +
        "</style></head><body style=\"padding: 0;\">"
        "<div class=\"shell-layer shell-layer-base shell-layer-compact\">"
        "<button class=\"shell-back-btn shell-circle-btn\" type=\"button\" id=\"back\">"
        "<span class=\"shell-circle-btn-face\" id=\"face\"></span></button>"
        "<div class=\"shell-chat-overlay\"><div class=\"prompt-composer\"><div class=\"prompt-composer-row\">"
        "<button class=\"prompt-send-btn\" type=\"button\" id=\"send\"></button>"
        "<button class=\"prompt-send-btn prompt-send-btn--idle\" type=\"button\" disabled=\"disabled\" "
        "id=\"send-idle\"></button>"
        "<button class=\"prompt-voice-toggle-btn prompt-voice-toggle-btn--end prompt-mic-btn\" type=\"button\" "
        "id=\"mic\"></button></div>"
        // The message box's pill (composer.rml), then one that takes nothing (no contact, no AI).
        "<div class=\"prompt-composer-pill\" id=\"pill\">"
        "<textarea class=\"prompt-composer-input\" rows=\"1\" id=\"draft\"></textarea>"
        "</div></div>"
        "<div class=\"prompt-composer prompt-composer--disabled\"><div class=\"prompt-composer-pill\" "
        "id=\"pill-off\"></div></div></div>"
        // The search bars: Chats / Contacts / New chat (a bar holding the icon and the input), the people picker's
        // and the desktop-style contacts field.
        "<div class=\"chat-search\" id=\"search\"><input class=\"chat-search-input\" type=\"text\"/></div>"
        "<input class=\"field people-picker-search-field\" type=\"text\" id=\"picker-search\"/>"
        "<input class=\"field contacts-search-field\" type=\"text\" id=\"contacts-search\"/>"
        "</div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    pressed = document->GetElementById(pressed_id);
    swells = document->GetElementById(swells_id);
    ASSERT_NE(pressed, nullptr);
    ASSERT_NE(swells, nullptr);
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

  /** How big the engine drew `e` against its size at rest: a window point 10px right of its centre, taken back into
      its own plane, lands 10/scale px from it. */
  static float Scale(ui::Element* e) {
    const ui::Vector2f centre =
        e->GetAbsoluteOffset(ui::BoxArea::Border) + e->GetBox().GetSize(ui::BoxArea::Border) * 0.5f;
    ui::Vector2f point = centre + ui::Vector2f(10.f, 0.f);
    if (!e->Project(point)) {
      return 0.f;
    }
    return 10.f / (point.x - centre.x);
  }
  float Scale() const { return Scale(swells); }
  /** On the way to `swollen`: a third of the way there. */
  static float Visibly(const float swollen) { return 1.f + (swollen - 1.f) / 3.f; }

  NullRender renderer;
  TestClock clock;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::Element* pressed = nullptr;
  ui::Element* swells = nullptr;
};

class PressTest : public PressFixture, public testing::WithParamInterface<Pressable> {
protected:
  void SetUp() override { Load(GetParam().pressed_id, GetParam().swells_id); }
};

INSTANTIATE_TEST_SUITE_P(EveryPressable, PressTest, testing::ValuesIn(kPressables),
                         [](const testing::TestParamInfo<Pressable>& info) {
                           std::string name = info.param.name;
                           std::replace(name.begin(), name.end(), ' ', '_');
                           return name;
                         });

TEST_P(PressTest, ItSwellsAtOnceUnderTheFinger) {
  const float swollen = GetParam().swollen;
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
  pressed->SetPseudoClass("active", true);
  Frames(2); // a transition draws its start on its first frame
  EXPECT_GT(Scale(), Visibly(swollen)) << "visibly bigger on the next frame";
  Frames(5); // 0.1s
  EXPECT_NEAR(Scale(), swollen, 0.002f) << "swollen in a tenth of a second";
}

TEST_P(PressTest, LetGoItSpringsBackPastItsSizeAndSettles) {
  pressed->SetPseudoClass("active", true);
  Frames(10);
  pressed->SetPseudoClass("active", false);
  float smallest = 2.f;
  for (int i = 0; i < 24; ++i) { // 0.4s
    Frames(1);
    smallest = std::min(smallest, Scale());
  }
  const float travel = GetParam().swollen - 1.f;
  EXPECT_LT(smallest, 1.f - 0.04f * travel) << "a spring: a little smaller than at rest on the way back";
  EXPECT_GT(smallest, 1.f - 0.25f * travel) << "only a little";
  EXPECT_NEAR(Scale(), 1.f, 0.001f) << "then at rest";
}

TEST_P(PressTest, AQuickTapStillShowsAndReleasesFromWhereItGot) {
  pressed->SetPseudoClass("active", true);
  Frames(2);
  const float swollen = GetParam().swollen;
  EXPECT_GT(Scale(), Visibly(swollen)) << "a tap of two frames is seen";
  pressed->SetPseudoClass("active", false);
  Frames(1); // the press's last frame: the release starts from it
  const float let_go = Scale();
  EXPECT_LT(let_go, swollen - 0.002f) << "no jump to full size";
  Frames(1);
  EXPECT_LT(Scale(), let_go) << "and from there it goes back";
  EXPECT_GT(Scale(), 1.f);
  Frames(30);
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
}

TEST_F(PressFixture, TheRoundButtonsSwollenDiscStillFitsItsTarget) {
  ASSERT_NO_FATAL_FAILURE(Load("back", "face"));
  pressed->SetPseudoClass("active", true);
  Frames(10);
  EXPECT_LE(44.f * Scale(), 52.f) << "a 44dp disc in its 52dp target";
}

TEST_F(PressFixture, AMessageBoxThatTakesNothingDoesNotAnswer) {
  ASSERT_NO_FATAL_FAILURE(Load("pill-off", "pill-off"));
  pressed->SetPseudoClass("active", true);
  Frames(10);
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
}

TEST_F(PressFixture, ADisabledSendDoesNotAnswer) {
  ASSERT_NO_FATAL_FAILURE(Load("send-idle", "send-idle")); // the idle Send: nothing to send yet
  pressed->SetPseudoClass("active", true);
  Frames(10);
  EXPECT_NEAR(Scale(), 1.f, 0.001f);
}

} // namespace
} // namespace pbr
