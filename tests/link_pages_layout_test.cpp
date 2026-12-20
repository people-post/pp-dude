// The two "link a new device" pages on the real stylesheets, in English and Chinese, on a 390dp phone and a 1100dp
// desktop window: the new device's page (the PIN gate's link step, as ShellLayoutRml writes it) and the main device's
// page (settings_security_transfer.rml). Per state (no camera / a camera / a reply pasted or shown) exactly one primary
// button is on screen, nothing overlaps, the code is centred and as large as its display rule says, and every tap
// target is at least 44dp. The `data-if` / `{{…}}` bindings are evaluated here from a small table, so the page's own
// markup is what is measured.
#include "view/QrDisplay.h"
#include "view/shell/ShellLayoutRml.h"
#include "i18n/LocalizationService.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

// The window's density (a Retina Mac is 2): the context is `scale` times as many pixels and every measure below is read
// back in dp. 1 for the older checks.
float g_scale = 1.f;

// Which screen of the new device's page the vars describe (1: the code, 2: the reply), whether its code ran out, and
// whether "Can't scan? Use text" was opened.
int g_gate_screen = 1;
bool g_gate_expired = false;
bool g_gate_text_open = false;

std::string ReadAll(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

std::string AssetPath(const std::string& relative) {
  return std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative;
}

// --- binding evaluation ---------------------------------------------------------------------------------------------

using Vars = std::map<std::string, std::string>; // "1" / "0" for flags, text otherwise

class Expr {
public:
  Expr(const std::string& text, const Vars& vars) : text_(text), vars_(vars) {}
  bool Eval() {
    const bool value = Or();
    return value;
  }

private:
  struct Value {
    std::string text;
    bool truthy() const { return !text.empty() && text != "0"; }
  };
  void Skip() {
    while (pos_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[pos_]))) {
      ++pos_;
    }
  }
  bool Eat(const char* token) {
    Skip();
    const std::string t(token);
    if (text_.compare(pos_, t.size(), t) == 0) {
      pos_ += t.size();
      return true;
    }
    return false;
  }
  bool Or() {
    bool value = And();
    while (Eat("||")) {
      const bool rhs = And();
      value = value || rhs;
    }
    return value;
  }
  bool And() {
    bool value = Not();
    while (Eat("&&")) {
      const bool rhs = Not();
      value = value && rhs;
    }
    return value;
  }
  bool Not() {
    Skip();
    if (pos_ < text_.size() && text_[pos_] == '!' && !(pos_ + 1 < text_.size() && text_[pos_ + 1] == '=')) {
      ++pos_;
      return !Not();
    }
    return Cmp();
  }
  bool Cmp() {
    const Value lhs = Atom();
    if (Eat("!=")) {
      return lhs.text != Atom().text;
    }
    if (Eat("==")) {
      return lhs.text == Atom().text;
    }
    return lhs.truthy();
  }
  Value Atom() {
    Skip();
    if (Eat("(")) {
      const bool inner = Or();
      Eat(")");
      return {inner ? "1" : "0"};
    }
    if (pos_ < text_.size() && text_[pos_] == '\'') {
      const size_t end = text_.find('\'', pos_ + 1);
      Value value{text_.substr(pos_ + 1, end - pos_ - 1)};
      pos_ = end + 1;
      return value.text.empty() ? Value{""} : Value{"s:" + value.text};
    }
    const size_t start = pos_;
    while (pos_ < text_.size() &&
           (std::isalnum(static_cast<unsigned char>(text_[pos_])) || text_[pos_] == '_' || text_[pos_] == '.')) {
      ++pos_;
    }
    const std::string name = text_.substr(start, pos_ - start);
    const auto it = vars_.find(name);
    EXPECT_NE(it, vars_.end()) << "unbound name in a data-if: " << name;
    return {it == vars_.end() ? "" : it->second};
  }
  std::string text_;
  const Vars& vars_;
  size_t pos_ = 0;
};

// The markup with its bindings applied: false `data-if`s become display:none, `{{x}}` and `{{i18n:key}}` their text,
// the bound code size an inline style, and the event / value attributes (no data model here) go.
std::string Bind(std::string rml, const Vars& vars) {
  static const std::regex if_attr(R"re( data-if="([^"]*)")re");
  std::string out;
  std::smatch match;
  while (std::regex_search(rml, match, if_attr)) {
    out += match.prefix();
    const std::string expr = match[1];
    out += Expr(expr, vars).Eval() ? "" : " style=\"display: none;\"";
    rml = match.suffix();
  }
  out += rml;
  static const std::regex size_attrs(R"re( data-style-width="(\w+)" data-style-height="(\w+)")re");
  const auto at = [&vars](const std::string& name) {
    const auto it = vars.find(name);
    return it == vars.end() ? std::string("0dp") : it->second;
  };
  std::string sized;
  while (std::regex_search(out, match, size_attrs)) {
    sized += match.prefix();
    sized += " style=\"width: " + at(match[1]) + "; height: " + at(match[2]) + ";\"";
    out = match.suffix();
  }
  sized += out;
  static const std::regex width_only(R"re( data-style-width="(\w+)")re");
  out = sized;
  sized.clear();
  while (std::regex_search(out, match, width_only)) {
    sized += match.prefix();
    sized += " style=\"width: " + at(match[1]) + ";\"";
    out = match.suffix();
  }
  sized += out;
  static const std::regex drop(R"re( (data-event-[a-z]+|data-value|data-rml|data-model)="[^"]*")re");
  sized = std::regex_replace(sized, drop, "");
  static const std::regex text_var(R"re(\{\{(?!i18n:)(\w+)\}\})re");
  std::string text;
  while (std::regex_search(sized, match, text_var)) {
    text += match.prefix();
    text += at(match[1]) == "0dp" ? "" : at(match[1]);
    sized = match.suffix();
  }
  text += sized;
  return LocalizationService::Instance().LocalizeText(text);
}

// The new device's page as the shell binds it: the code's side, whether a camera is listed, whether a reply was pasted,
// and the error line (empty: none).
Vars GateVars(const std::string& side, const bool can_scan, const bool reply_pasted, const std::string& error) {
  return {{"pin_gate_title", Tr("pin.link_paste_title")},
          {"pin_gate_message", ""},
          {"pin_gate_link_screen2", g_gate_screen == 2 ? "1" : "0"},
          {"pin_gate_link_expired", g_gate_expired ? "1" : "0"},
          {"pin_gate_link_text_open", g_gate_text_open ? "1" : "0"},
          {"pin_gate_error", error},
          {"pin_gate_biometric_hint", ""},
          {"pin_gate_identity_fork_mode", "0"},
          {"pin_gate_chooser_mode", "0"},
          {"pin_gate_link_paste_mode", "1"},
          {"pin_gate_phrase_flow", "0"},
          {"pin_gate_link_offer_qr_rml", "x"},
          {"pin_gate_link_offer_code", "0427"},
          {"pin_gate_link_valid", Tr("settings.security.link_device.copied_valid", {{"minutes", "15"}})},
          {"pin_gate_link_qr_side", side},
          {"pin_gate_link_can_scan", can_scan ? "1" : "0"},
          {"pin_gate_payload_hidden", reply_pasted ? "1" : "0"},
          {"pin_gate_saved_copy_name", ""},
          {"pin_gate_default_note_line", ""},
          {"pin_gate_default_note_open", "0"},
          {"pin_gate_default_note_text", ""},
          {"pin_gate_waiting_device_unlock", "0"},
          {"pin_gate_unlock_mode", "0"},
          {"pin_gate_forgot_open", "0"},
          {"pin_gate_create_mode", "0"},
          {"pin_gate_verify_mode", "0"},
          {"pin_gate_change_mode", "0"},
          {"pin_gate_ask_confirm", "0"},
          {"pin_gate_keypad_offered", "0"},
          {"pin_gate_biometric_key", "0"},
          {"pin_gate_biometric_kind", ""},
          {"pin_gate_link_payload", ""}};
}

// --- the page ---------------------------------------------------------------------------------------------------------

class LinkPagesLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/Inter-Regular.ttf"), /*fallback_face=*/true));
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/LatoLatin-Regular.ttf")));
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/NotoSansSC-Medium.otf"), /*fallback_face=*/true)); // the Chinese text
  }
  void TearDown() override {
    if (context) {
      ui::RemoveContext("link-pages-layout-test");
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  // `app_type`: the page in the app's own type (foundation.rcss: LatoLatin 16dp), not the test's Inter 15dp.
  void Mount(const std::string& body, const int width, const int height, const bool dark = false,
             const bool app_type = false) {
    width_ = width;
    height_ = height;
    if (context) {
      ui::RemoveContext("link-pages-layout-test");
      context = nullptr;
    }
    context = ui::CreateContext("link-pages-layout-test",
                                {static_cast<int>(width * g_scale), static_cast<int>(height * g_scale)});
    context->SetDensityIndependentPixelRatio(g_scale);
    ASSERT_NE(context, nullptr);
    const std::string rml = "<rml><head><style>" + ReadAll(AssetPath("themes/foundation.rcss")) +
                            ReadAll(AssetPath("themes/components.rcss")) + ReadAll(AssetPath("themes/rail.rcss")) +
                            ReadAll(AssetPath(dark ? "themes/colors-dark.rcss" : "themes/colors-light.rcss")) +
                            "</style></head><body style=\"padding: 0;" +
                            std::string(app_type ? "" : " font-family: Inter; font-size: 15dp;") +
                            "\">"
                            "<div style=\"position: absolute; top: 0; left: 0; width: " +
                            std::to_string(width) + "dp; height: " + std::to_string(height) + "dp;\">" + body +
                            "</div></body></rml>";
    context->ActivateTheme(dark ? "dark" : "light", true); // the colours live under @media (theme: ...)
    context->ActivateTheme(dark ? "light" : "dark", false);
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
    context->Update();
  }

  static bool Shown(ui::Element* element) {
    for (ui::Element* e = element; e != nullptr; e = e->GetParentNode()) {
      if (e->GetComputedValues().display() == ui::Style::Display::None) {
        return false;
      }
    }
    return true;
  }
  std::vector<ui::Element*> Visible(const char* cls) {
    ui::ElementList found;
    document->GetElementsByClassName(found, cls);
    std::vector<ui::Element*> shown;
    for (ui::Element* e : found) {
      if (Shown(e)) {
        shown.push_back(e);
      }
    }
    return shown;
  }
  ui::Element* One(const char* cls) {
    const auto shown = Visible(cls);
    EXPECT_EQ(shown.size(), 1U) << cls;
    return shown.empty() ? nullptr : shown.front();
  }
  struct Edges {
    float left, top, right, bottom;
    float MidX() const { return (left + right) / 2; }
  };
  static Edges Box(ui::Element* element) {
    const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Border) / g_scale;
    const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Border) / g_scale;
    return {at.x, at.y, at.x + size.x, at.y + size.y};
  }

  // The middle of the room an element's children have (a scrollbar, when it scrolls, takes its share of the width).
  static float ContentMidX(ui::Element* element) {
    const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Content) / g_scale;
    return at.x + element->GetBox().GetSize(ui::BoxArea::Content).x / g_scale / 2.f;
  }

  // What the person can tap: every visible button.
  std::vector<ui::Element*> Buttons() {
    ui::ElementList found;
    document->GetElementsByTagName(found, "button");
    std::vector<ui::Element*> shown;
    for (ui::Element* e : found) {
      if (Shown(e)) {
        shown.push_back(e);
      }
    }
    return shown;
  }
  // The room inside an element's padding: its content box.
  static Edges ContentBox(ui::Element* element) {
    const ui::Vector2f at = element->GetAbsoluteOffset(ui::BoxArea::Content) / g_scale;
    const ui::Vector2f size = element->GetBox().GetSize(ui::BoxArea::Content) / g_scale;
    return {at.x, at.y, at.x + size.x, at.y + size.y};
  }
  // Every visible button, and the given extra blocks, lies inside the card's content box.
  void ExpectInside(ui::Element* card, const std::vector<ui::Element*>& extra, const std::string& where) {
    const Edges room = ContentBox(card);
    std::vector<ui::Element*> all = Buttons();
    all.insert(all.end(), extra.begin(), extra.end());
    for (ui::Element* e : all) {
      const Edges box = Box(e);
      const std::string who = where + ": " + e->GetClassNames() + " [" + std::string(e->GetInnerRML().c_str()) + "]";
      EXPECT_GE(box.left + 0.5f, room.left) << who << " sticks out on the left";
      EXPECT_LE(box.right, room.right + 0.5f) << who << " sticks out on the right";
    }
  }
  // Two buttons in one row: same top and height, same width, side by side with a gap.
  void ExpectOneRow(ui::Element* first, ui::Element* second, const std::string& where) {
    const Edges a = Box(first);
    const Edges b = Box(second);
    EXPECT_NEAR(a.top, b.top, 0.5f) << where << ": one row";
    EXPECT_NEAR(a.bottom, b.bottom, 0.5f) << where << ": same height";
    EXPECT_NEAR(a.right - a.left, b.right - b.left, 1.f) << where << ": equal widths";
    EXPECT_GE(b.left - a.right, 4.f) << where << ": a gap between them";
  }
  int PrimaryCount() {
    int count = 0;
    for (ui::Element* button : Buttons()) {
      count += button->IsClassSet("btn-primary") ? 1 : 0;
    }
    return count;
  }
  void ExpectTargetsAndNoOverlap(const std::vector<ui::Element*>& stack, const std::string& where) {
    for (ui::Element* button : Buttons()) {
      const std::string label = std::string(button->GetInnerRML().c_str());
      if (button->IsClassSet("settings-q-btn")) {
        continue; // the "?" is a 44dp square by its own rule, checked with the other settings rows
      }
      EXPECT_GE(Box(button).bottom - Box(button).top, 44.f) << where << " target too small: " << label;
    }
    float previous_bottom = -1.f;
    for (ui::Element* block : stack) {
      const Edges box = Box(block);
      EXPECT_GE(box.top + 0.5f, previous_bottom) << where << " overlaps the block above: " << block->GetClassNames();
      previous_bottom = box.bottom;
    }
    // (A desktop card's translate(-50%) is a transform the offsets leave out, so the width is what is compared.)
    EXPECT_LE(Box(stack.back()).right - Box(stack.back()).left, static_cast<float>(width_) + 0.5f) << where;
  }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  int width_ = 0;
  int height_ = 0;
};

// `computer`: a desktop computer (Platform::IsDesktop; ShellState::desktop_computer), whatever the window's layout. A
// phone and an iPad (even expanded, 1024x768) are not; a narrow desktop window (500 wide, the compact layout) is.
struct WindowSize {
  bool compact;
  int width;
  int height;
  bool computer;
};

constexpr WindowSize kWindowSizes[] = {{true, 390, 844, false}, {true, 430, 932, false},   {false, 1100, 900, true},
                                       {false, 900, 640, true}, {false, 1024, 768, false}, {true, 500, 800, true}};

// --- the new device's page ----------------------------------------------------------------------------------------

// A phone's and a tablet's link page, in both languages: screen 1 is the code (one sentence, one small line, the code as
// large as the page allows, the 4 digits, Next as the one main button, no Scan and no Paste); screen 2 is the reply (one
// sentence, Scan or the paste link); an expired code shows neither the code nor its digits, only "Make a new one".
TEST_F(LinkPagesLayoutTest, TheNewDevicesPhoneScreensEachHaveOneSentenceAndTheRightButtons) {
  struct Screen {
    const char* name;
    int screen;
    bool expired;
    bool text_open;
    bool can_scan;
    bool reply_pasted;
  };
  const Screen screens[] = {
      {"code", 1, false, false, true, false},          {"code, text open", 1, false, true, true, false},
      {"reply, camera", 2, false, false, true, false}, {"reply, no camera", 2, false, false, false, false},
      {"reply, pasted", 2, false, false, true, true},  {"expired on 1", 1, true, false, true, false},
      {"expired on 2", 2, true, false, true, false}};
  for (const char* lang : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(lang);
    for (const WindowSize& size : kWindowSizes) {
      if (size.computer) {
        continue; // a computer's page is its own layout: TheNewDevicesPageOnAComputerFitsTheWindowInEveryState
      }
      const bool compact = size.compact;
      const int width = size.width;
      const int height = size.height;
      for (const Screen& sc : screens) {
        const std::string where = std::string(lang) + (compact ? " phone " : " tablet ") + std::to_string(width) + "x" +
                                  std::to_string(height) + " " + sc.name;
        g_gate_screen = sc.screen;
        g_gate_expired = sc.expired;
        g_gate_text_open = sc.text_open;
        ShellState state;
        state.column_layout = compact ? ColumnLayout::Stacked : ColumnLayout::Split;
        state.rail = state.column_layout == ColumnLayout::Split;
        state.pin_gate.active = true;
        state.pin_gate.link_paste_mode = true;
        const QrDisplay display = LinkQrDisplayFor(compact, static_cast<float>(width), static_cast<float>(height), 1.f);
        const std::string rml = ShellLayoutRml(state, false, "").PinGate();
        const Vars vars = GateVars(display.css, sc.can_scan, sc.reply_pasted, "");
        Mount("<div class=\"shell-layer shell-layer-dialog\" style=\"position: absolute; top: 0; left: 0; width: " +
                  std::to_string(width) + "dp; height: " + std::to_string(height) + "dp;\">" +
                  Bind(rml.substr(rml.find("<div class=\"shell-scrim\">")), vars),
              width, height);
        g_gate_screen = 1;
        g_gate_expired = false;
        g_gate_text_open = false;
        ASSERT_NE(document, nullptr) << where;
        ui::Element* card = One("shell-pin-gate");
        ASSERT_NE(card, nullptr) << where;
        EXPECT_TRUE(Visible("settings-step-num").empty()) << where << ": no numbered steps";
        EXPECT_TRUE(Visible("shell-dialog-message").empty()) << where;
        EXPECT_LE(PrimaryCount(), 1) << where << ": at most one primary button";
        if (compact) {
          EXPECT_NEAR(Box(card).MidX(), width / 2.f, 1.f) << where;
        }
        const bool code_shown = sc.screen == 1 && !sc.expired;
        EXPECT_EQ(Visible("shell-pin-gate-qr").size(), code_shown ? 1U : 0U) << where;
        EXPECT_EQ(Visible("shell-pin-gate-code").size(), sc.expired ? 0U : 1U)
            << where
            << ": the 4 digits stay on both screens (the main device asks for them); an expired code shows none";
        EXPECT_EQ(Visible("shell-pin-gate-valid").size(), code_shown ? 1U : 0U) << where;
        EXPECT_EQ(Visible("shell-pin-gate-expired").size(), sc.expired ? 1U : 0U) << where;
        EXPECT_EQ(Visible("shell-pin-gate-new").size(), sc.expired ? 1U : 0U) << where;
        EXPECT_EQ(Visible("shell-pin-gate-next").size(), code_shown ? 1U : 0U) << where;
        // Screen 1 has no Scan and no Paste; screen 2 has them.
        const bool reply_shown = sc.screen == 2 && !sc.expired && !sc.reply_pasted;
        EXPECT_EQ(Visible("shell-pin-gate-scan").size(), reply_shown && sc.can_scan ? 1U : 0U) << where;
        EXPECT_EQ(Visible("shell-pin-gate-paste").size(), reply_shown ? 1U : 0U) << where;
        // One sentence on every screen.
        EXPECT_EQ(Visible("shell-pin-gate-lead").size(), sc.reply_pasted ? 0U : 1U) << where;
        EXPECT_EQ(Visible("shell-pin-gate-sub").size(), code_shown ? 1U : 0U)
            << where << ": the small line, screen 1 only";
        EXPECT_TRUE(Visible("shell-pin-gate-copy").empty()) << where << ": no \"Copy as text\" button: the link copies";
        EXPECT_EQ(Visible("shell-pin-gate-hint").size(), code_shown && sc.text_open ? 1U : 0U)
            << where << ": the helper line shows once the text option was used";
        if (code_shown) {
          ui::Element* qr = One("shell-pin-gate-qr");
          ASSERT_NE(qr, nullptr) << where;
          EXPECT_FLOAT_EQ(Box(qr).right - Box(qr).left, static_cast<float>(display.side_dp)) << where;
          EXPECT_FLOAT_EQ(Box(qr).bottom - Box(qr).top, static_cast<float>(display.side_dp)) << where;
          EXPECT_NEAR(Box(qr).MidX(), ContentMidX(card), 9.f) << where << ": the code is centred";
          EXPECT_TRUE(One("shell-pin-gate-next")->IsClassSet("btn-primary")) << where;
          EXPECT_LT(Box(One("shell-pin-gate-code")).top - Box(qr).bottom, 60.f)
              << where << ": digits right under the code";
          // With the text option open the helper line makes the phone's page scroll; the scrollbar then takes a few dp of
          // the width the code was sized for, so the code is only held to the card itself there.
          if (sc.text_open) {
            ExpectInside(card, {One("shell-pin-gate-code")}, where);
          } else {
            ExpectInside(card, {qr, One("shell-pin-gate-code")}, where);
          }
        }
        if (sc.expired) {
          EXPECT_TRUE(One("shell-pin-gate-new")->IsClassSet("btn-primary")) << where;
        }
        for (ui::Element* button : Buttons()) {
          EXPECT_GE(Box(button).bottom - Box(button).top, 43.9f) << where << " target too small";
          EXPECT_EQ(button->GetInnerRML().find('\n'), std::string::npos) << where;
        }
      }
    }
  }
}

// Item: the buttons of both phone screens are one column of full-width buttons, the quiet ones carry a visible fill, and
// screen 2 says only its one sentence until a reply was asked for and missing.
TEST_F(LinkPagesLayoutTest, ThePhoneScreensHaveOneColumnOfFullWidthButtonsWithFilledSecondariesAndNoEarlyError) {
  const std::pair<int, int> phones[] = {{390, 844}, {414, 896}};
  for (const char* lang : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(lang);
    for (const bool dark : {false, true}) {
      for (const auto& [width, height] : phones) {
        for (const int screen : {1, 2}) {
          const std::string where = std::string(lang) + (dark ? " dark " : " light ") + std::to_string(width) + "x" +
                                    std::to_string(height) + " screen " + std::to_string(screen);
          g_gate_screen = screen;
          ShellState state;
          state.column_layout = ColumnLayout::Stacked;
          state.rail = false;
          state.pin_gate.active = true;
          state.pin_gate.link_paste_mode = true;
          const QrDisplay display = LinkQrDisplayFor(true, static_cast<float>(width), static_cast<float>(height), 1.f);
          const std::string rml = ShellLayoutRml(state, false, "").PinGate();
          const Vars vars = GateVars(display.css, true, false, "");
          Mount("<div class=\"shell-layer shell-layer-dialog\" style=\"position: absolute; top: 0; left: 0; width: " +
                    std::to_string(width) + "dp; height: " + std::to_string(height) + "dp;\">" +
                    Bind(rml.substr(rml.find("<div class=\"shell-scrim\">")), vars),
                width, height, dark, /*app_type=*/true);
          g_gate_screen = 1;
          ASSERT_NE(document, nullptr) << where;
          ui::Element* card = One("shell-pin-gate");
          ASSERT_NE(card, nullptr) << where;
          const ui::Colourb surface = card->GetComputedValues().background_color();
          EXPECT_TRUE(Visible("shell-pin-gate-error").empty() ||
                      std::string(One("shell-pin-gate-error")->GetInnerRML().c_str()).empty())
              << where << ": no error line text before an attempt";
          EXPECT_EQ(std::string(document->GetInnerRML().c_str()).find(Tr("pin.link_paste_empty")), std::string::npos)
              << where;
          EXPECT_TRUE(Visible("shell-pin-gate-note").empty()) << where << ": no status sentence under the buttons";
          EXPECT_TRUE(Visible("shell-pin-gate-hint").empty())
              << where << ": the helper line shows with the text option";
          std::vector<ui::Element*> column;
          if (screen == 1) {
            column = {One("shell-pin-gate-next"), One("shell-pin-gate-link")};
          } else {
            column = {One("shell-pin-gate-scan"), One("shell-pin-gate-paste")};
          }
          column.push_back(One("shell-pin-gate-back-wide"));
          for (ui::Element* e : column) {
            ASSERT_NE(e, nullptr) << where;
          }
          const Edges first = Box(column[0]);
          for (ui::Element* e : column) {
            const Edges box = Box(e);
            EXPECT_NEAR(box.right - box.left, first.right - first.left, 1.f)
                << where << ": " << e->GetClassNames() << " is as wide as the primary button";
            EXPECT_NEAR(box.left, first.left, 1.f) << where << ": one column";
            EXPECT_GE(box.bottom - box.top, 43.9f) << where;
          }
          EXPECT_GT(first.right - first.left, width * 0.7f) << where << ": the primary button is full width";
          EXPECT_TRUE(column[0]->IsClassSet("btn-primary")) << where;
          EXPECT_TRUE(column[1]->IsClassSet("btn-secondary")) << where << ": the second choice has the filled look";
          const ui::Colourb fill = column[1]->GetComputedValues().background_color();
          EXPECT_GT(fill.alpha, 0) << where << ": the secondary button has a fill";
          EXPECT_FALSE(fill.red == surface.red && fill.green == surface.green && fill.blue == surface.blue &&
                       fill.alpha == surface.alpha)
              << where << ": its fill differs from the page surface";
          EXPECT_EQ(column[1]->GetComputedValues().text_align(), ui::Style::TextAlign::Center) << where;
          for (ui::Element* button : Buttons()) {
            EXPECT_TRUE(button->IsClassSet("btn-primary") || button->IsClassSet("btn-secondary") ||
                        button->IsClassSet("shell-pin-gate-back-wide"))
                << where << ": no plain-text-looking button but Back: " << button->GetClassNames();
          }
        }
      }
    }
  }
}

// Stacked full-width buttons on the gate pages are 12dp apart, and every Back on them is one neutral filled button.
TEST_F(LinkPagesLayoutTest, GateButtonColumnsAreTwelveApartAndEveryBackIsTheNeutralFill) {
  const auto expect_gaps = [](const std::vector<ui::Element*>& column, const std::string& where) {
    for (size_t i = 0; i < column.size(); ++i) {
      ASSERT_NE(column[i], nullptr) << where << " #" << i;
    }
    for (size_t i = 1; i < column.size(); ++i) {
      EXPECT_NEAR(Box(column[i]).top - Box(column[i - 1]).bottom, 12.f, 1.f) << where << ": gap " << i;
    }
  };
  const auto expect_neutral_back = [](ui::Element* back, ui::Element* card, const std::string& where) {
    ASSERT_NE(back, nullptr) << where;
    ASSERT_NE(card, nullptr) << where;
    EXPECT_TRUE(back->IsClassSet("btn-neutral")) << where;
    EXPECT_FALSE(back->IsClassSet("btn-ghost")) << where;
    EXPECT_GE(Box(back).bottom - Box(back).top, 43.9f) << where;
    const ui::Colourb surface = card->GetComputedValues().background_color();
    const ui::Colourb fill = back->GetComputedValues().background_color();
    EXPECT_GT(fill.alpha, 0) << where << ": Back has a fill";
    EXPECT_FALSE(fill.red == surface.red && fill.green == surface.green && fill.blue == surface.blue &&
                 fill.alpha == surface.alpha)
        << where << ": its fill differs from the page surface";
  };
  for (const bool dark : {false, true}) {
    const std::string theme = dark ? " dark " : " light ";
    const int width = 390;
    const int height = 844;
    const std::string layer =
        "<div class=\"shell-layer shell-layer-dialog\" style=\"position: absolute; top: 0; left: 0; "
        "width: 390dp; height: 844dp;\">";
    const QrDisplay display = LinkQrDisplayFor(true, 390.f, 844.f, 1.f);
    // The new device's two link screens (Back below the column).
    for (const int screen : {1, 2}) {
      const std::string where = "link screen " + std::to_string(screen) + theme;
      g_gate_screen = screen;
      ShellState state;
      state.column_layout = ColumnLayout::Stacked;
      state.rail = false;
      state.pin_gate.active = true;
      state.pin_gate.link_paste_mode = true;
      const std::string rml = ShellLayoutRml(state, false, "").PinGate();
      Mount(layer + Bind(rml.substr(rml.find("<div class=\"shell-scrim\">")), GateVars(display.css, true, false, "")),
            width, height, dark, /*app_type=*/true);
      g_gate_screen = 1;
      ASSERT_NE(document, nullptr) << where;
      if (screen == 1) {
        expect_gaps({One("shell-pin-gate-next"), One("shell-pin-gate-link"), One("shell-pin-gate-back-wide")}, where);
      } else {
        expect_gaps({One("shell-pin-gate-scan"), One("shell-pin-gate-paste"), One("shell-pin-gate-back-wide")}, where);
      }
      expect_neutral_back(One("shell-pin-gate-back-wide"), One("shell-pin-gate"), where);
    }
    // The start pages: the restore-only fork (Back last) and the PIN chooser (Back last).
    for (const char* page : {"fork", "chooser"}) {
      const std::string where = std::string(page) + theme;
      ShellState state;
      state.column_layout = ColumnLayout::Stacked;
      state.rail = false;
      state.pin_gate.active = true;
      Vars vars = GateVars(display.css, true, false, "");
      vars["pin_gate_link_paste_mode"] = "0";
      if (std::string(page) == "fork") {
        state.pin_gate.identity_fork_mode = true;
        state.pin_gate.fork_restore_only = true;
        vars["pin_gate_identity_fork_mode"] = "1";
      } else {
        state.pin_gate.chooser_mode = true;
        vars["pin_gate_chooser_mode"] = "1";
      }
      const std::string rml = ShellLayoutRml(state, false, "").PinGate();
      Mount(layer + Bind(rml.substr(rml.find("<div class=\"shell-scrim\">")), vars), width, height, dark, true);
      ASSERT_NE(document, nullptr) << where;
      std::vector<ui::Element*> column;
      for (ui::Element* button : Visible("btn")) {
        if (button->GetParentNode() && button->GetParentNode()->IsClassSet("shell-pin-gate-chooser")) {
          column.push_back(button);
        }
      }
      ASSERT_GE(column.size(), 2U) << where;
      expect_gaps(column, where);
      expect_neutral_back(column.back(), One("shell-pin-gate"), where);
    }
    // The name page: Back beside "Set up account".
    {
      const std::string where = std::string("name page") + theme;
      const Vars vars{{"step", "s:name"}, {"nickname", ""}, {"busy", "0"}, {"name_blank", "0"}, {"error", ""}};
      Mount(layer + Bind(ReadAll(AssetPath("views/onboarding.rml")), vars), width, height, dark, true);
      ASSERT_NE(document, nullptr) << where;
      ui::Element* back = nullptr;
      for (ui::Element* button : Buttons()) {
        if (button->GetInnerRML() == Tr("common.back").c_str()) {
          back = button;
        }
      }
      expect_neutral_back(back, One("shell-pin-gate"), where);
    }
    // The account sheet: three stacked buttons (Cancel last).
    {
      const std::string where = std::string("account sheet") + theme;
      const Vars vars{{"busy", "0"}};
      Mount(layer + Bind(ReadAll(AssetPath("views/account_sheet.rml")), vars), width, height, dark, true);
      ASSERT_NE(document, nullptr) << where;
      std::vector<ui::Element*> column;
      for (ui::Element* button : Buttons()) {
        column.push_back(button);
      }
      ASSERT_EQ(column.size(), 3U) << where;
      expect_gaps(column, where);
      expect_neutral_back(column.back(), One("shell-pin-gate"), where + " Cancel");
    }
  }
}

// One busy flag, one busy card: with the sheet up the sheet says "Getting ready…" and the card behind stays as it was; with
// no sheet the card says it.
TEST_F(LinkPagesLayoutTest, OnlyTheSurfaceTheUserActedOnShowsTheBusyCard) {
  struct Case {
    const char* name;
    bool busy;
    bool sheet_open;
    size_t card_busy;
    size_t card_idle;
  };
  for (const Case& c :
       {Case{"idle", false, false, 0, 1}, Case{"sheet busy", true, true, 0, 1}, Case{"card busy", true, false, 1, 0}}) {
    const Vars vars{{"view", "s:card"}, {"busy", c.busy ? "1" : "0"}, {"sheet_open", c.sheet_open ? "1" : "0"}};
    Mount("<div style=\"width: 390dp;\">" + Bind(ReadAll(AssetPath("views/account_choice.rml")), vars) + "</div>", 390,
          844);
    ASSERT_NE(document, nullptr) << c.name;
    EXPECT_EQ(Visible("account-choice-busy").size(), c.card_busy) << c.name << ": the card's busy state";
    EXPECT_EQ(Visible("account-choice-card").size(), c.card_idle) << c.name << ": the card's own buttons";
    EXPECT_TRUE(Visible("account-choice-spinner").empty()) << c.name << ": a frozen spinner looks broken";
    if (c.card_busy > 0) {
      EXPECT_EQ(Visible("account-choice-busy-text").size(), 1U) << c.name << ": the one line";
    }
  }
  // The sheet's busy state: the line only, no spinner, no buttons.
  const std::string layer =
      "<div class=\"shell-layer shell-layer-dialog\" style=\"position: absolute; top: 0; left: 0; "
      "width: 390dp; height: 844dp;\">";
  Mount(layer + Bind(ReadAll(AssetPath("views/account_sheet.rml")), Vars{{"busy", "1"}}) + "</div>", 390, 844, false,
        true);
  ASSERT_NE(document, nullptr);
  EXPECT_TRUE(Visible("account-choice-spinner").empty()) << "sheet busy: no spinner";
  EXPECT_EQ(Visible("account-choice-busy-text").size(), 1U) << "sheet busy: the line";
  EXPECT_TRUE(Buttons().empty()) << "sheet busy: no buttons";
}

TEST(LinkPagesDisplayTest, TheCodeIsDrawnAsLargeAsThePageAllows) {
  // Before: 260dp on the new device's page and 280dp on the main device's, on every form factor (1.8 to 2.0 dp per
  // module of the 141 a version-29 code spans with its quiet zone).
  constexpr float kModules = 141.f;
  // A 1100 x 900 desktop window: 3 dp per module (423dp).
  const QrDisplay desktop = LinkQrDisplayFor(false, 1100.f, 900.f, 1.f);
  EXPECT_EQ(desktop.side_dp, kLinkQrDesktopMaxDp);
  EXPECT_GE(desktop.side_dp / kModules, 3.f);
  // A short window keeps what room it has, never under the old 280dp.
  EXPECT_EQ(LinkQrDisplayFor(false, 1100.f, 800.f, 1.f).side_dp, 330);
  EXPECT_EQ(LinkQrDisplayFor(false, 1100.f, 500.f, 1.f).side_dp, kLinkQrDesktopMinDp);
  EXPECT_EQ(LinkQrDisplayFor(false, 360.f, 900.f, 1.f).side_dp, kLinkQrDesktopMinDp);
  // The settings page's column is what is left of the window beside the rail and the list.
  EXPECT_EQ(LinkQrDisplayFor(false, 1100.f, 900.f, 1.f, kLinkQrDesktopSettingsReservedWidthDp).side_dp,
            kLinkQrDesktopMaxDp);
  EXPECT_EQ(LinkQrDisplayFor(false, 900.f, 900.f, 1.f, kLinkQrDesktopSettingsReservedWidthDp).side_dp, 400);
  // Phones: the page's width less 20dp a side, at most 340dp (2.4 dp per module, about 7 physical pixels at 3x).
  // A phone: the whole picture (quiet zone included) is the page's width less 24dp, no 340dp cap; a short page takes the
  // smaller of that and the height rule (page height - 400dp, never under 200dp).
  EXPECT_EQ(LinkQrDisplayFor(true, 390.f, 844.f, 1.f).side_dp, 366);
  EXPECT_EQ(LinkQrDisplayFor(true, 430.f, 932.f, 1.f).side_dp, 406) << "no 340dp cap";
  EXPECT_EQ(LinkQrDisplayFor(true, 360.f, 640.f, 1.f).side_dp, 240) << "height rule: 640 - 400";
  EXPECT_EQ(LinkQrDisplayFor(true, 320.f, 568.f, 1.f).side_dp, 200) << "height rule: 568 - 400 = 168, never under 200";
  EXPECT_EQ(QrPhoneLinkDisplayDp(320.f, 568.f), 200);
  EXPECT_EQ(LinkQrDisplayFor(true, 390.f, 844.f, 3.f).side_px, 366 * 3);
  EXPECT_GT(LinkQrDisplayFor(true, 390.f, 844.f, 1.f).side_dp, 340) << "bigger than the old cap";
}

// --- the new device's page on a desktop computer ------------------------------------------------------------------------
//
// The first version of this page was checked only against its card, and the card scrolled: on a 1024x640 window the
// caption and Back sat below the window and no assertion saw it. Here every element is checked against the WINDOW.

struct DesktopWindow {
  int width;
  int height;
};
constexpr DesktopWindow kDesktopWindows[] = {{1280, 800}, {1100, 700}, {1024, 640}, {900, 600}, {800, 560}, {500, 800}};

const char* const kGateErrorKeys[] = {
    "pin.link_offer_failed",   "pin.link_err_expired", "pin.link_err_not_for_this_device",
    "pin.link_err_unreadable", "pin.link_err_newer",   "pin.link_paste_empty"};

// Every shown element under `root` (text nodes have no box of their own and are left out).
void CollectShown(ui::Element* root, std::vector<ui::Element*>& out) {
  for (int i = 0; i < root->GetNumChildren(); ++i) {
    ui::Element* child = root->GetChild(i);
    if (child->GetTagName().empty() || child->GetTagName()[0] == '#') {
      continue;
    }
    if (child->GetComputedValues().display() == ui::Style::Display::None) {
      continue;
    }
    out.push_back(child);
    CollectShown(child, out);
  }
}

TEST_F(LinkPagesLayoutTest, TheNewDevicesPageOnAComputerFitsTheWindowInEveryState) {
  struct Case {
    const char* name;
    bool can_scan;
    bool reply_pasted;
    const char* error_key; // nullptr: no error line
  };
  std::vector<Case> cases{
      {"no camera", false, false, nullptr}, {"camera", true, false, nullptr}, {"reply pasted", true, true, nullptr}};
  for (const char* key : kGateErrorKeys) {
    cases.push_back({key, true, false, key});
  }
  for (const char* lang : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(lang);
    for (const DesktopWindow& window : kDesktopWindows) {
      const LinkComputerLayout layout =
          LinkComputerLayoutFor(static_cast<float>(window.width), static_cast<float>(window.height));
      for (const Case& state_case : cases) {
        if (state_case.reply_pasted) {
          continue; // the reply screen has no code: TheNewDevicesReplyScreenOnAComputerPastesFirst
        }
        const std::string where = std::string(lang) + " computer " + std::to_string(window.width) + "x" +
                                  std::to_string(window.height) + " " + state_case.name +
                                  (layout.two_columns ? " (two columns)" : " (one column)");
        ShellState state;
        state.desktop_computer = true;
        state.link_two_columns = layout.two_columns;
        state.column_layout = window.width < 600 ? ColumnLayout::Stacked : ColumnLayout::Split;
        state.rail = state.column_layout == ColumnLayout::Split;
        state.pin_gate.active = true;
        state.pin_gate.link_paste_mode = true;
        const std::string rml = ShellLayoutRml(state, false, "").PinGate();
        const Vars vars = GateVars(std::to_string(layout.side_dp) + "dp", state_case.can_scan, state_case.reply_pasted,
                                   state_case.error_key ? Tr(state_case.error_key) : "");
        Mount(Bind(rml, vars), window.width, window.height);
        ASSERT_NE(document, nullptr) << where;
        ui::Element* card = One("shell-pin-gate");
        ASSERT_NE(card, nullptr) << where;
        ui::Element* body = One("shell-pin-gate-body");
        ASSERT_NE(body, nullptr) << where;
        EXPECT_EQ(PrimaryCount(), 1) << where << ": one primary button";

        // EVERY shown element lies inside the window: this is the assertion the card-only checks lacked.
        std::vector<ui::Element*> shown;
        CollectShown(card, shown);
        const float w = static_cast<float>(window.width);
        const float h = static_cast<float>(window.height);
        for (ui::Element* e : shown) {
          const Edges box = Box(e);
          const std::string who =
              where + ": " + std::string(e->GetTagName().c_str()) + "." + std::string(e->GetClassNames().c_str());
          EXPECT_GE(box.left, -0.5f) << who << " is left of the window";
          EXPECT_GE(box.top, -0.5f) << who << " is above the window";
          EXPECT_LE(box.right, w + 0.5f) << who << " is right of the window";
          EXPECT_LE(box.bottom, h + 0.5f) << who << " is below the window";
        }
        EXPECT_LE(Box(card).bottom, h + 0.5f) << where;
        EXPECT_LE(Box(card).right, w + 0.5f) << where;
        // No scrolling anywhere on a window the layout calls normal (1024x640 and larger) -- and on the smaller ones
        // here too, which fit.
        EXPECT_LE(body->GetScrollHeight(), body->GetClientHeight() + 1.f) << where << ": the body needs scrolling";
        EXPECT_LE(card->GetScrollHeight(), card->GetClientHeight() + 1.f) << where << ": the card needs scrolling";

        // The footer: Back always, Continue only once a reply was pasted; both below everything else.
        ui::Element* actions = One("shell-dialog-actions");
        ASSERT_NE(actions, nullptr) << where;
        EXPECT_GE(Box(actions).top + 0.5f, Box(body).bottom) << where << ": the footer is under the body";
        int back = 0;
        for (ui::Element* button : Buttons()) {
          if (button->IsClassSet("btn-neutral") && Box(button).top >= Box(actions).top - 0.5f) {
            ++back;
          }
        }
        EXPECT_EQ(back, 1) << where << ": Back is in the footer";
        // Targets of at least 44dp, and the code is the size the layout computed.
        for (ui::Element* button : Buttons()) {
          EXPECT_GE(Box(button).bottom - Box(button).top, 43.9f) << where << " target too small";
        }
        ui::Element* qr = One("shell-pin-gate-qr");
        ASSERT_NE(qr, nullptr) << where;
        EXPECT_FLOAT_EQ(Box(qr).right - Box(qr).left, static_cast<float>(layout.side_dp)) << where;
        EXPECT_GE(layout.side_dp, kLinkQrDesktopMinDp) << where;
        EXPECT_LE(layout.side_dp, kLinkComputerQrMaxDp) << where << ": never larger than the computer page's cap";
        ui::Element* digits = One("shell-pin-gate-code");
        ASSERT_NE(digits, nullptr) << where;
        EXPECT_EQ(Visible("shell-pin-gate-computer-note").size(), 0U) << where << ": the note is on the reply screen";
        if (layout.two_columns) {
          // Code on the left, everything of the steps on the right of it, the footer under both.
          EXPECT_EQ(Visible("shell-pin-gate-cols").size(), 1U) << where;
          for (ui::Element* e : Visible("shell-pin-gate-col-steps")) {
            EXPECT_GE(Box(e).left + 0.5f, Box(qr).right) << where << ": the steps are right of the code";
          }
          EXPECT_GE(Box(digits).left + 0.5f, Box(qr).right) << where << ": the digits are right of the code";
          EXPECT_LE(Box(One("shell-pin-gate-copy")).bottom, Box(body).bottom + 0.5f) << where;
          EXPECT_NEAR(Box(One("shell-pin-gate-copy")).MidX(), Box(qr).MidX(), 1.f)
              << where << ": Copy is under the code";
        } else {
          EXPECT_TRUE(Visible("shell-pin-gate-cols").empty()) << where;
          EXPECT_NEAR(Box(qr).MidX(), ContentMidX(body), 1.f) << where << ": the code is centred";
          EXPECT_GE(Box(digits).top, Box(qr).bottom) << where << ": the digits are under the code";
        }
      }
    }
  }
}

// --- containment on the owner's real window ---------------------------------------------------------------------------
//
// 2026-11-26: on the owner's Mac (1280x720 dp at scale 2) Back, Copy and Continue stuck out of the card and the second
// step overflowed it, while the checks above passed: they used Inter 15dp instead of the app's LatoLatin 16dp, had no
// window of 720dp, and measured buttons against the window, not against the card. Here EVERY shown box, and every
// box's own content, must lie inside the card's content box, and the card inside the window with air around it.

constexpr DesktopWindow kRealWindows[] = {{1280, 720}, {1440, 900}, {1512, 982}, {1280, 800}, {1100, 700},
                                          {1024, 640}, {900, 600},  {800, 560},  {500, 800}};

TEST_F(LinkPagesLayoutTest, TheNewDevicesPageOnAComputerKeepsEveryBoxInsideTheCard) {
  struct Case {
    const char* name;
    bool can_scan;
    bool reply_pasted;
    std::string error; // empty: none
  };
  std::vector<Case> cases{{"no camera", false, false, ""},
                          {"camera", true, false, ""},
                          {"reply pasted", true, true, ""},
                          {"long error", true, false,
                           "That code is not for this device. Scan the one your main device shows now, and check the 4 "
                           "digits match before you go on."}};
  for (const char* key : kGateErrorKeys) {
    cases.push_back({key, true, false, Tr(key)});
  }
  constexpr float kAir = 12.f;
  for (const float scale : {2.f, 1.f}) {
    g_scale = scale;
    for (const char* lang : {"en", "zh-Hans"}) {
      LocalizationService::Instance().SetPreferredLanguage(lang);
      for (const DesktopWindow& window : kRealWindows) {
        const LinkComputerLayout layout =
            LinkComputerLayoutFor(static_cast<float>(window.width), static_cast<float>(window.height));
        for (const Case& state_case : cases) {
          const std::string where = std::string(lang) + " " + std::to_string(window.width) + "x" +
                                    std::to_string(window.height) + "@" + std::to_string(static_cast<int>(scale)) +
                                    "x " + state_case.name + (layout.two_columns ? " (two columns)" : " (one column)");
          ShellState state;
          state.desktop_computer = true;
          state.link_two_columns = layout.two_columns;
          state.column_layout = window.width < 600 ? ColumnLayout::Stacked : ColumnLayout::Split;
          state.pin_gate.active = true;
          state.pin_gate.link_paste_mode = true;
          const Vars vars = GateVars(std::to_string(layout.side_dp) + "dp", state_case.can_scan,
                                     state_case.reply_pasted, state_case.error);
          Mount(Bind(ShellLayoutRml(state, false, "").PinGate(), vars), window.width, window.height, false, true);
          ASSERT_NE(document, nullptr) << where;
          ui::Element* card = One("shell-pin-gate");
          ASSERT_NE(card, nullptr) << where;
          ui::Element* body = One("shell-pin-gate-body");
          ASSERT_NE(body, nullptr) << where;
          const float w = static_cast<float>(window.width);
          const float h = static_cast<float>(window.height);
          const Edges outer = Box(card);
          const bool short_window = window.height < 640; // such a window may scroll its body
          // The owner: "shrink everything a bit so it sits inside the card with air around it". The card takes at most 90%
          // of the window's height and of its width (up to 720dp), the code at most 320dp.
          EXPECT_LE(outer.right - outer.left, std::min(720.f, 0.9f * w) + 0.5f) << where << ": the card is too wide";
          if (window.height >= 640) {
            EXPECT_LE(outer.bottom - outer.top, 0.9f * h + 0.5f) << where << ": the card is too tall";
          }
          EXPECT_LE(layout.side_dp, 320) << where << ": the code is too large";
          // Nothing inside the card comes within 12dp of its edge.
          for (ui::Element* button : Buttons()) {
            const Edges box = Box(button);
            EXPECT_GE(box.left, outer.left + kAir - 0.5f) << where << ": a button is too close to the card's left edge";
            EXPECT_LE(box.right, outer.right - kAir + 0.5f)
                << where << ": a button is too close to the card's right edge";
            if (!short_window) {
              EXPECT_LE(box.bottom, outer.bottom - kAir + 0.5f)
                  << where << ": a button is too close to the card's bottom";
            }
          }
          EXPECT_GE(outer.left, kAir - 0.5f) << where << ": air left of the card";
          EXPECT_LE(outer.right, w - kAir + 0.5f) << where << ": air right of the card";
          if (!short_window) {
            EXPECT_GE(outer.top, kAir - 0.5f) << where << ": air above the card";
            EXPECT_LE(outer.bottom, h - kAir + 0.5f) << where << ": air under the card";
          }
          const Edges room = ContentBox(card);
          std::vector<ui::Element*> shown;
          CollectShown(card, shown);
          for (ui::Element* e : shown) {
            if (e->IsClassSet("shell-pin-gate-material")) {
              continue; // the frosted backdrop fills the card by design
            }
            const Edges box = Box(e);
            const std::string who =
                where + ": " + std::string(e->GetTagName().c_str()) + "." + std::string(e->GetClassNames().c_str());
            EXPECT_GE(box.left, room.left - 0.5f) << who << " sticks out on the left";
            EXPECT_LE(box.right, room.right + 0.5f) << who << " sticks out on the right";
            if (!short_window) {
              EXPECT_GE(box.top, room.top - 0.5f) << who << " sticks out on the top";
              EXPECT_LE(box.bottom, room.bottom + 0.5f) << who << " sticks out at the bottom";
              EXPECT_LE(e->GetScrollWidth(), e->GetClientWidth() + g_scale)
                  << who << ": its own content is wider than it";
            }
          }
          if (!short_window) {
            EXPECT_LE(body->GetScrollHeight(), body->GetClientHeight() + g_scale)
                << where << ": the body needs scrolling";
            EXPECT_LE(card->GetScrollHeight(), card->GetClientHeight() + g_scale)
                << where << ": the card needs scrolling";
          }
          for (ui::Element* button : Buttons()) {
            EXPECT_GE(Box(button).bottom - Box(button).top, 43.9f) << where << " target too small";
          }
        }
      }
    }
  }
  g_scale = 1.f;
}

// A window too small for the 280dp code: the body scrolls, the footer does not move.
TEST_F(LinkPagesLayoutTest, TheNewDevicesPageOnAVeryShortWindowScrollsItsBodyAndKeepsBack) {
  LocalizationService::Instance().SetPreferredLanguage("en");
  for (const DesktopWindow& window : {DesktopWindow{900, 380}, DesktopWindow{600, 420}}) {
    const LinkComputerLayout layout =
        LinkComputerLayoutFor(static_cast<float>(window.width), static_cast<float>(window.height));
    ShellState state;
    state.desktop_computer = true;
    state.link_two_columns = layout.two_columns;
    state.pin_gate.active = true;
    state.pin_gate.link_paste_mode = true;
    const std::string where = std::to_string(window.width) + "x" + std::to_string(window.height);
    Mount(Bind(ShellLayoutRml(state, false, "").PinGate(),
               GateVars(std::to_string(layout.side_dp) + "dp", true, false, "")),
          window.width, window.height);
    ASSERT_NE(document, nullptr) << where;
    ui::Element* card = One("shell-pin-gate");
    ui::Element* body = One("shell-pin-gate-body");
    ASSERT_NE(card, nullptr) << where;
    ASSERT_NE(body, nullptr) << where;
    EXPECT_LE(Box(card).bottom, window.height + 0.5f) << where << ": the card is inside the window";
    EXPECT_GT(body->GetScrollHeight(), body->GetClientHeight()) << where << ": the body scrolls";
    ui::Element* actions = One("shell-dialog-actions");
    ASSERT_NE(actions, nullptr) << where;
    EXPECT_LE(Box(actions).bottom, window.height + 0.5f) << where << ": Back stays on screen";
    EXPECT_GE(Box(actions).top, Box(body).bottom - 0.5f) << where;
    EXPECT_GE(Box(One("shell-dialog-title")).top, -0.5f) << where;
  }
}

TEST(LinkPagesDisplayTest, TheComputerPageFollowsTheWindow) {
  // Wide and tall enough: the code beside the steps, at most the cap the page always had.
  const LinkComputerLayout big = LinkComputerLayoutFor(1280.f, 800.f);
  EXPECT_TRUE(big.two_columns);
  EXPECT_EQ(big.side_dp, kLinkComputerQrMaxDp);
  // Never taller than the window and never under the minimum.
  for (const DesktopWindow& window : kDesktopWindows) {
    const LinkComputerLayout layout =
        LinkComputerLayoutFor(static_cast<float>(window.width), static_cast<float>(window.height));
    EXPECT_GE(layout.side_dp, kLinkQrDesktopMinDp);
    EXPECT_LE(layout.side_dp, kLinkComputerQrMaxDp);
  }
  // A narrow window stacks the page; a short one shrinks the code to 280dp.
  EXPECT_FALSE(LinkComputerLayoutFor(500.f, 800.f).two_columns);
  EXPECT_TRUE(LinkComputerLayoutFor(800.f, 560.f).two_columns);
  EXPECT_EQ(LinkComputerLayoutFor(1100.f, 300.f).side_dp, kLinkQrDesktopMinDp);
}

// --- the main device's page ---------------------------------------------------------------------------------------

struct MainCase {
  const char* name;
  bool can_scan;
  bool reply_shown;
  bool can_share;
  bool more; // "Can't scan?" opened under the reply code
};

constexpr MainCase kMainCases[] = {
    {"no camera", false, false, false, false},
    {"camera", true, false, false, false},
    {"reply shown", true, true, false, false},
    {"reply shown, more, no share sheet", true, true, false, true},
    {"reply shown, more, share sheet", true, true, true, true},
};

TEST_F(LinkPagesLayoutTest, TheMainDevicesPageHasOnePrimaryButtonAndACentredReplyCodeInEveryState) {
  for (const char* lang : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(lang);
    for (const WindowSize& size : kWindowSizes) {
      const bool compact = size.compact;
      const int window_width = size.width;
      const int width = compact ? window_width : window_width - 340; // the desktop's detail pane beside the list
      const int height = size.height;
      for (const MainCase& state_case : kMainCases) {
        const std::string where = std::string(lang) + (compact ? " phone " : " desktop ") +
                                  std::to_string(window_width) + "x" + std::to_string(height) + " " + state_case.name;
        const QrDisplay display =
            LinkQrDisplayFor(compact, static_cast<float>(window_width), static_cast<float>(height), 1.f,
                             kLinkQrDesktopSettingsReservedWidthDp);
        const std::string minutes = "15";
        Vars vars{{"security_can_export_link", "1"},
                  {"own_devices_not_main", "0"},
                  {"link_reply_shown", state_case.reply_shown ? "1" : "0"},
                  {"link_can_scan", state_case.can_scan ? "1" : "0"},
                  {"link_can_share", state_case.can_share ? "1" : "0"},
                  {"link_reply_more", state_case.more ? "1" : "0"},
                  {"link_reply_code", "0427"},
                  {"move_valid_label", Tr("settings.security.link_device.copied_valid", {{"minutes", minutes}})},
                  {"link_qr_side", display.css},
                  {"link_reply_qr_rml", "x"}};
        const std::string page = Bind(ReadAll(AssetPath("views/settings_security_transfer.rml")), vars);
        const std::string wrapper =
            compact ? "<div class=\"shell-layer shell-layer-compact\">"
                      "<div class=\"settings-subpage-view\" style=\"position: absolute; top: 0; "
                      "left: 0; width: " +
                          std::to_string(width) + "dp; height: " + std::to_string(height) + "dp; overflow-y: auto;\">"
                    : "<div class=\"settings-detail-view\" style=\"position: absolute; top: 0; "
                      "left: 0; width: " +
                          std::to_string(width) + "dp; height: " + std::to_string(height) + "dp; overflow-y: auto;\">";
        Mount(wrapper + page + (compact ? "</div></div>" : "</div>"), width, height);
        ASSERT_NE(document, nullptr) << where;
        EXPECT_EQ(PrimaryCount(), 1) << where << ": one primary button";
        if (state_case.reply_shown) {
          ui::Element* qr = One("settings-link-qr");
          ASSERT_NE(qr, nullptr) << where;
          EXPECT_FLOAT_EQ(Box(qr).right - Box(qr).left, static_cast<float>(display.side_dp)) << where;
          ui::Element* box = One("settings-link-reply");
          ASSERT_NE(box, nullptr) << where;
          EXPECT_NEAR(Box(qr).MidX(), Box(box).MidX(), 1.f) << where << ": the code is centred";
          // One sentence, the code, its 4 digits, Done as the one main button, "Can't scan?" quiet under it (one tap copies); Send
          // and the notes only after it was opened.
          ui::Element* done = nullptr;
          std::vector<ui::Element*> quiet;
          for (ui::Element* button : Visible("settings-link-btn")) {
            if (button->IsClassSet("btn-primary")) {
              done = button;
            } else if (!button->IsClassSet("settings-link-more")) {
              quiet.push_back(button);
            }
          }
          std::sort(quiet.begin(), quiet.end(),
                    [](ui::Element* a, ui::Element* b) { return Box(a).left < Box(b).left; });
          ASSERT_NE(done, nullptr) << where;
          EXPECT_EQ(Visible("settings-link-more").size(), 1U) << where;
          EXPECT_EQ(quiet.size(), state_case.more && state_case.can_share ? 1U : 0U)
              << where << ": Send only, no Copy button";
          EXPECT_EQ(Visible("settings-link-note").size(), state_case.more ? 3U : 0U)
              << where << ": the helper line, the reply note and the handover line";
          EXPECT_TRUE(Visible("settings-transfer-btn").empty()) << where;
          EXPECT_TRUE(Visible("settings-transfer-steps").empty()) << where << ": no step list over the reply";
          EXPECT_TRUE(Visible("settings-step-num").empty()) << where << ": one sentence, no numbered step";
          ui::Element* digits = One("settings-link-digits");
          ASSERT_NE(digits, nullptr) << where;
          EXPECT_NEAR(Box(digits).MidX(), Box(box).MidX(), 1.f) << where;
          EXPECT_GE(Box(digits).top, Box(qr).bottom) << where << ": the digits are under the code";
          ExpectTargetsAndNoOverlap({One("settings-copied-title"), qr, digits}, where);
          ExpectInside(box, {qr, digits, One("settings-copied-title")}, where);
          EXPECT_GE(Box(One("settings-link-more")).top, Box(done).bottom) << where << ": the link is under Done";
        } else {
          const auto buttons = Visible("settings-transfer-btn");
          ASSERT_EQ(buttons.size(), state_case.can_scan ? 2U : 1U) << where << ": scan and paste, or paste alone";
          EXPECT_EQ(Visible("settings-step-num").size(), 3U) << where << ": the three steps are listed";
          EXPECT_TRUE(Visible("settings-link-qr").empty()) << where;
          ExpectTargetsAndNoOverlap({One("settings-transfer-steps")}, where);
          ExpectInside(One("settings-transfer-copy"), Visible("link-step"), where);
          if (buttons.size() == 2) {
            ExpectOneRow(buttons[0], buttons[1], where);
          } else {
            EXPECT_GE(Box(buttons[0]).bottom - Box(buttons[0]).top, 44.f) << where;
          }
          ExpectInside(One("settings-transfer-copy"), {}, where);
          for (ui::Element* button : buttons) {
            EXPECT_LE(Box(button).bottom - Box(button).top, 56.f) << where << ": one line";
          }
          EXPECT_TRUE(buttons[0]->IsClassSet("btn-primary")) << where << ": the first button is the main one";
        }
      }
    }
  }
}

// A desktop computer's reply screen keeps today's order: Paste first and the main button, Scan second, one caption; the
// code and its digits are not on it.
TEST_F(LinkPagesLayoutTest, TheNewDevicesReplyScreenOnAComputerPastesFirst) {
  for (const char* lang : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(lang);
    for (const DesktopWindow& window : kDesktopWindows) {
      const LinkComputerLayout layout =
          LinkComputerLayoutFor(static_cast<float>(window.width), static_cast<float>(window.height));
      const std::string where = std::string(lang) + " computer " + std::to_string(window.width) + "x" +
                                std::to_string(window.height) + " reply screen";
      ShellState state;
      state.desktop_computer = true;
      state.link_two_columns = layout.two_columns;
      state.column_layout = window.width < 600 ? ColumnLayout::Stacked : ColumnLayout::Split;
      state.pin_gate.active = true;
      state.pin_gate.link_paste_mode = true;
      g_gate_screen = 2;
      const Vars vars = GateVars(std::to_string(layout.side_dp) + "dp", true, false, "");
      g_gate_screen = 1;
      Mount(Bind(ShellLayoutRml(state, false, "").PinGate(), vars), window.width, window.height);
      ASSERT_NE(document, nullptr) << where;
      EXPECT_TRUE(Visible("shell-pin-gate-qr").empty()) << where;
      EXPECT_EQ(Visible("shell-pin-gate-code").size(), 1U) << where << ": the 4 digits stay on the reply screen";
      EXPECT_EQ(Visible("shell-pin-gate-computer-note").size(), 1U) << where;
      ui::Element* paste = One("shell-pin-gate-paste");
      ui::Element* scan = One("shell-pin-gate-scan");
      ASSERT_NE(paste, nullptr) << where;
      ASSERT_NE(scan, nullptr) << where;
      ExpectOneRow(paste, scan, where);
      EXPECT_TRUE(paste->IsClassSet("btn-primary")) << where;
      EXPECT_FALSE(scan->IsClassSet("btn-primary")) << where;
    }
  }
}

// The main device's page in the settings pane of a desktop window: the pane is the window less the title bar (36dp) and
// the status bar (24dp) and the section list (340dp). Every shown element of the page lies inside that pane (the
// pane may scroll; what is asked is that a normal window does not need it).
TEST_F(LinkPagesLayoutTest, TheMainDevicesPageOnAComputerFitsTheSettingsPane) {
  for (const char* lang : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(lang);
    for (const DesktopWindow& window : kDesktopWindows) {
      if (window.width < 600) {
        continue; // a narrow window is the phone's layout (the test above)
      }
      const int pane_width = window.width - 340;
      const int pane_height = window.height - 60;
      for (const MainCase& state_case : kMainCases) {
        const std::string where = std::string(lang) + " desktop pane " + std::to_string(pane_width) + "x" +
                                  std::to_string(pane_height) + " " + state_case.name;
        const QrDisplay display =
            LinkQrDisplayFor(false, static_cast<float>(window.width), static_cast<float>(pane_height + 60), 1.f,
                             kLinkQrDesktopSettingsReservedWidthDp);
        Vars vars{{"security_can_export_link", "1"},
                  {"own_devices_not_main", "0"},
                  {"link_reply_shown", state_case.reply_shown ? "1" : "0"},
                  {"link_can_scan", state_case.can_scan ? "1" : "0"},
                  {"link_can_share", state_case.can_share ? "1" : "0"},
                  {"link_reply_more", state_case.more ? "1" : "0"},
                  {"link_reply_code", "0427"},
                  {"move_valid_label", Tr("settings.security.link_device.copied_valid", {{"minutes", "15"}})},
                  {"link_qr_side", display.css},
                  {"link_reply_qr_rml", "x"}};
        const std::string page = Bind(ReadAll(AssetPath("views/settings_security_transfer.rml")), vars);
        Mount("<div class=\"settings-detail-view\" style=\"position: absolute; top: 0; left: 0; width: " +
                  std::to_string(pane_width) + "dp; height: " + std::to_string(pane_height) +
                  "dp; overflow-y: auto;\">" + page + "</div>",
              pane_width, pane_height);
        ASSERT_NE(document, nullptr) << where;
        ui::Element* pane = One("settings-detail-view");
        ASSERT_NE(pane, nullptr) << where;
        const bool fits = !state_case.reply_shown || (window.height >= 700 && !state_case.more); // "more" may scroll
        std::vector<ui::Element*> shown;
        CollectShown(pane, shown);
        for (ui::Element* e : shown) {
          const Edges box = Box(e);
          const std::string who =
              where + ": " + std::string(e->GetTagName().c_str()) + "." + std::string(e->GetClassNames().c_str());
          EXPECT_LE(box.right, static_cast<float>(pane_width) + 0.5f) << who << " is right of the pane";
          if (fits) {
            EXPECT_LE(box.bottom, static_cast<float>(pane_height) + 0.5f) << who << " is below the pane";
          } else {
            // A short window: the reply (a 280dp code and three 50dp buttons) is taller than the pane even at the
            // smallest code, so the settings pane scrolls, as every settings page does; all of it is reachable.
            EXPECT_LE(box.bottom, pane->GetScrollHeight() + 0.5f) << who << " is outside the scrollable pane";
          }
        }
        if (fits) {
          EXPECT_LE(pane->GetScrollHeight(), pane->GetClientHeight() + 1.f) << where << ": the pane needs scrolling";
        }
      }
    }
  }
}

} // namespace
} // namespace pbr
