// The phone's emoji keyboard as the engine lays it out (INPUT.md § Emoji): the real picker opened for a field, in the
// shell's bottom-chrome markup (ShellLayoutRml) with the real emoji_picker.rml, stylesheets and catalog. No title, no
// grabber, no side rail; eight emoji to a row; along the bottom, above the home indicator, the categories (recently used
// first) and the delete key. A pick goes to the field and the keyboard stays up; the emoji key again closes it and
// focuses the field.
#include "i18n/LocalizationService.h"
#include "view/EmojiCatalog.h"
#include "view/EmojiPicker.h"
#include "view/ShellTypes.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellLayoutRml.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {
namespace {

using pp::dude::view::BottomChromeSpec;
using pp::dude::view::EmojiCatalog;
using pp::dude::view::EmojiPicker;
using pp::dude::view::ShellLayoutRml;
using pp::dude::view::ShellState;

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

std::string AssetPath(const std::string& relative) {
  return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
}

std::string Asset(const std::string& relative) {
  std::ifstream in(AssetPath(relative), std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string Translated(std::string rml) {
  const std::regex key(R"(\{\{i18n:([^}]*)\}\})");
  std::smatch match;
  std::string out;
  while (std::regex_search(rml, match, key)) {
    out += match.prefix().str() + Tr(match[1].str());
    rml = match.suffix().str();
  }
  return out + rml;
}

constexpr const char* kContext = "emoji-keyboard-layout-test";
constexpr float kWidth = 390.f;
constexpr float kHeight = 844.f;
constexpr float kKeyboard = 336.f;     // the keyboard's height on this phone, the home indicator's inset included
constexpr float kHomeIndicator = 34.f; // what ShellHost pads the panel by
const std::string kRecent = "\xF0\x9F\x98\x80"; // 😀

class EmojiKeyboardLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/LatoLatin-Regular.ttf")));
    context = ui::CreateContext(kContext, {static_cast<int>(kWidth), static_cast<int>(kHeight)});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    // The bottom chrome's layer carries the shell's window model.
    ASSERT_TRUE(DataModelHost::Instance().Register(context, "window", [](ui::DataModelConstructor&) {}));
    EmojiPicker::InstallInstance(picker);
    ASSERT_TRUE(picker.RegisterModel(context));

    const std::string rml = "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/components.rcss") +
                            Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0; width: 390dp; height: 844dp;\">"
                            "<textarea id=\"draft-input\"></textarea>"
                            "<div class=\"shell-emoji-keyboard-mount\" id=\"shell-emoji-keyboard-mount\"></div>"
                            "</body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();

    pp::dude::view::ShellNavigationPorts navigation;
    navigation.uses_bottom_chrome = [] { return true; };
    navigation.bottom_chrome_open = [this] { return chrome_open; };
    navigation.set_bottom_chrome = [this](const BottomChromeSpec& spec) {
      // ShellHost::SetBottomChrome: the layer's markup, the picker's body in it, the keyboard's height and the home
      // indicator's padding (ApplySafeAreaLayout).
      chrome_open = true;
      ui::Element* mount = document->GetElementById("shell-emoji-keyboard-mount");
      const ShellState state;
      mount->SetInnerRML(ShellLayoutRml(state, true, spec.key).BottomChrome());
      document->GetElementById("shell-bottom-chrome-body")->SetInnerRML(Translated(Asset("views/emoji_picker.rml")));
      ui::Element* panel = document->GetElementById("shell-emoji-keyboard-panel");
      panel->SetProperty("height", std::to_string(kKeyboard) + "dp");
      panel->SetProperty("padding-bottom", std::to_string(kHomeIndicator) + "dp");
      return true;
    };
    navigation.clear_bottom_chrome = [this] {
      chrome_open = false;
      document->GetElementById("shell-emoji-keyboard-mount")->SetInnerRML("");
    };
    picker.BindShellNavigation(std::move(navigation));
    picker.BindRecents(
        {[] { return std::vector<std::string>{kRecent}; }, [](const std::string& glyph) { return glyph; }});
  }

  void TearDown() override {
    EmojiPicker::ClearInstance();
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  void Open() {
    picker.OpenInsert({"draft-input",
                       [this](const std::string& emoji, const bool restore_focus) {
                         inserted.push_back(emoji);
                         focus_asked = focus_asked || restore_focus;
                       },
                       [this] { ++erased; }});
    Step();
  }

  void Step() {
    context->Update();
    context->Update();
  }

  /** The shown ones (a `data-for` keeps its template element, hidden). */
  ui::ElementList All(const char* cls, ui::Element* in = nullptr) {
    ui::ElementList found;
    (in ? in : document)->GetElementsByClassName(found, cls);
    std::erase_if(found, [](ui::Element* e) { return !e->IsVisible(); });
    return found;
  }
  ui::Element* One(const char* cls) {
    ui::ElementList found;
    document->GetElementsByClassName(found, cls);
    return found.empty() ? nullptr : found.front();
  }
  static ui::Vector2f At(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border); }
  static ui::Vector2f SizeOf(ui::Element* e) { return e->GetBox().GetSize(ui::BoxArea::Border); }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  EmojiPicker picker;
  bool chrome_open = false;
  std::vector<std::string> inserted;
  bool focus_asked = false;
  int erased = 0;
};

TEST_F(EmojiKeyboardLayoutTest, ItIsAKeyboardWithTheCategoriesAndTheDeleteKeyAlongTheBottom) {
  Open();
  ASSERT_TRUE(picker.IsOpen());
  ui::Element* panel = document->GetElementById("shell-emoji-keyboard-panel");
  ASSERT_NE(panel, nullptr);
  EXPECT_FLOAT_EQ(At(panel).y, kHeight - kKeyboard) << "the keyboard's place";
  EXPECT_FLOAT_EQ(SizeOf(panel).y, kKeyboard);

  for (const char* cls : {"emoji-sheet-top", "emoji-picker-header", "emoji-picker-rail"}) {
    ui::Element* part = One(cls);
    ASSERT_NE(part, nullptr) << cls;
    EXPECT_FALSE(part->IsVisible()) << cls << ": no title, grabber, X or side rail";
  }

  ui::Element* bar = One("emoji-keyboard-bar");
  ASSERT_NE(bar, nullptr);
  EXPECT_TRUE(bar->IsVisible());
  EXPECT_FLOAT_EQ(At(bar).y + SizeOf(bar).y, kHeight - kHomeIndicator) << "the bar ends above the home indicator";
  ui::Element* body = document->GetElementById("emoji-picker-body");
  ASSERT_NE(body, nullptr);
  EXPECT_FLOAT_EQ(At(body).y, kHeight - kKeyboard) << "the emoji start at the panel's top";
  EXPECT_FLOAT_EQ(At(body).y + SizeOf(body).y, At(bar).y) << "and scroll down to the bar";

  const ui::ElementList tabs = All("emoji-keyboard-tab");
  ASSERT_EQ(tabs.size(), EmojiCatalog::StaticCategories().size() + 1) << "every category, recently used first";
  EXPECT_TRUE(tabs.front()->IsClassSet("emoji-keyboard-tab--active"));
  for (size_t i = 1; i < tabs.size(); ++i) {
    EXPECT_FALSE(tabs[i]->IsClassSet("emoji-keyboard-tab--active"));
    EXPECT_GT(At(tabs[i]).x, At(tabs[i - 1]).x) << "in a row";
    EXPECT_FLOAT_EQ(At(tabs[i]).y, At(tabs.front()).y);
  }
  ui::Element* erase = One("emoji-keyboard-delete");
  ASSERT_NE(erase, nullptr);
  EXPECT_GT(At(erase).x, At(tabs.back()).x + SizeOf(tabs.back()).x - 1.f) << "the delete key after the categories";
  EXPECT_NEAR(At(erase).x + SizeOf(erase).x, kWidth - 4.f, 0.5f) << "at the bar's right end";
  EXPECT_GE(SizeOf(erase).y, 44.f) << "a full touch target";
}

TEST_F(EmojiKeyboardLayoutTest, EightEmojiToARow) {
  Open();
  ui::Element* section = document->GetElementById("emoji-section-smileys");
  ASSERT_NE(section, nullptr);
  const ui::ElementList cells = All("emoji-picker-cell", section);
  ASSERT_GT(cells.size(), 9u);
  const float width = (kWidth - 12.f) / 8.f; // the body's 6dp sides
  for (size_t i = 0; i < 8; ++i) {
    EXPECT_FLOAT_EQ(At(cells[i]).y, At(cells[0]).y) << "cell " << i << " on the first row";
    EXPECT_NEAR(SizeOf(cells[i]).x, width, 0.01f);
    EXPECT_NEAR(At(cells[i]).x, 6.f + width * static_cast<float>(i), 0.01f);
  }
  EXPECT_FLOAT_EQ(At(cells[8]).y, At(cells[0]).y + 44.f) << "the ninth starts the second row";
  EXPECT_FLOAT_EQ(At(cells[8]).x, At(cells[0]).x);
}

TEST_F(EmojiKeyboardLayoutTest, PicksAndDeletesGoToTheFieldAndTheEmojiKeyTakesTheKeyboardBack) {
  Open();
  const ui::ElementList cells = All("emoji-picker-cell", document->GetElementById("emoji-section-smileys"));
  ASSERT_GT(cells.size(), 2u);
  cells[1]->Click();
  cells[2]->Click();
  Step();
  ASSERT_EQ(inserted.size(), 2u);
  EXPECT_FALSE(focus_asked) << "the field takes no focus: the on-screen keyboard stays down";
  EXPECT_TRUE(picker.IsOpen()) << "the keyboard stays up for the next one";

  One("emoji-keyboard-delete")->Click();
  Step();
  EXPECT_EQ(erased, 1);
  EXPECT_TRUE(picker.IsOpen());

  // The emoji key again (it shows a keyboard now): the panel goes and the field has the focus, so the keyboard comes up.
  Open();
  EXPECT_FALSE(picker.IsOpen());
  EXPECT_FALSE(chrome_open);
  EXPECT_EQ(context->GetFocusElement(), document->GetElementById("draft-input"));
}

} // namespace
} // namespace pbr
