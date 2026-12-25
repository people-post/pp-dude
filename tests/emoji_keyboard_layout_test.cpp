// The phone's emoji keyboard as the engine lays it out (INPUT.md § Emoji): the real picker opened for a field, in the
// shell's bottom-chrome markup (ShellLayoutRml) with the real emoji_picker.rml, stylesheets and catalog. No title, no
// grabber, no side rail; as on the iPhone, four rows of emoji scrolling sideways under the name of the category in view,
// drawn by one element (no element per emoji); along the bottom, above the home indicator, the categories (recently
// used first) and the delete key. A pick goes to the field and the keyboard stays up; the emoji key again closes it and
// focuses the field. A reaction has the same keyboard without the delete key, and its pick closes it.
#include "FontEngineInterfaceHarfBuzz.h"
#include "common/runtime/AppRuntime.h"
#include "i18n/LocalizationService.h"
#include "view/ElementEmojiGrid.h"
#include "view/EmojiCatalog.h"
#include "view/EmojiKeyboardGrid.h"
#include "view/EmojiPicker.h"
#include "view/ShellTypes.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellLayoutRml.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/EventListener.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace pbr {
namespace {

using pp::dude::view::BottomChromeSpec;
using pp::dude::view::ElementEmojiGrid;
using pp::dude::view::EmojiCatalog;
using pp::dude::view::EmojiKeyboardGrid;
using pp::dude::view::EmojiPicker;
using pp::dude::view::ShellLayoutRml;
using pp::dude::view::ShellState;

/** Draws nothing; counts the meshes made and drawn, and draws with a texture already let go. */
class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override {
    ++compiled;
    return 1;
  }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle texture) override {
    ++drawn;
    if (texture != 0) {
      ++textured;
      stale += live.count(texture) == 0 ? 1 : 0;
    }
  }
  int compiled = 0;
  int drawn = 0;
  int textured = 0;
  int stale = 0;
  std::set<ui::TextureHandle> live;
  ui::TextureHandle next = 100;
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i& dimensions, const ui::String&) override {
    dimensions = {24, 24};
    return 2;
  }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override {
    live.insert(next);
    return next++;
  }
  void ReleaseTexture(ui::TextureHandle texture) override { live.erase(texture); }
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
const std::string kRecent = "\xF0\x9F\x98\x80";         // 😀
constexpr float kColumn = EmojiKeyboardGrid::kColumnDp; // dp = px here

class EmojiKeyboardLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    // A fresh UI queue: tasks other tests left behind hold objects that are gone.
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    ui::SetRenderInterface(&renderer);
    // The app's font engine and emoji font: the emoji's glyphs are real, in the font's textures.
    static FontEngineInterfaceHarfBuzz fonts;
    ui::SetFontEngineInterface(&fonts);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    pp::dude::view::RegisterEmojiGridElement();
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/LatoLatin-Regular.ttf")));
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/NotoColorEmoji.ttf"), /*fallback_face=*/true));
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
                            "<button id=\"emoji-key\" style=\"display: block; width: 44dp; height: 44dp;\"></button>"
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
      chrome = spec;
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
    picker.BindRecents({[] { return std::vector<std::string>{kRecent}; },
                        [this](const std::string& glyph) {
                          ++remembered;
                          return glyph;
                        },
                        [this] { ++flushed; }});
  }

  void TearDown() override {
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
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

  /** "More..." on a message: the same keyboard, for a reaction. */
  void OpenReact() {
    picker.OpenReact("message-1", [this](std::string emoji) { reacted.push_back(std::move(emoji)); });
    Step();
  }

  /** A frame as the app runs one: the posted tasks, then the bindings and the layout. */
  void Step() {
    for (int i = 0; i < 2; ++i) {
      AppRuntime::RunUITasks();
      context->Update();
      picker.AfterLayout();
    }
  }

  /** The category name over the grid, as the engine holds it (markup-escaped). */
  std::string Head() {
    std::string text = One("emoji-keyboard-head-text")->GetInnerRML().c_str();
    for (size_t at = text.find("&amp;"); at != std::string::npos; at = text.find("&amp;", at + 1)) {
      text.replace(at, 5, "&");
    }
    return text;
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
  ui::Element* Body() { return document->GetElementById("emoji-keyboard-body"); }
  ElementEmojiGrid* Grid() {
    return ui_dynamic_cast<ElementEmojiGrid*>(document->GetElementById("emoji-keyboard-grid"));
  }
  /** The grid's numbers as the picker has them: the catalog with the one recent emoji first. */
  static EmojiKeyboardGrid Numbers() { return EmojiKeyboardGrid(EmojiCatalog::BuildWithRecent({kRecent})); }
  static size_t CategoryIndex(const std::string& id) {
    const std::vector<pp::dude::view::EmojiCategory> categories = EmojiCatalog::BuildWithRecent({kRecent});
    for (size_t i = 0; i < categories.size(); ++i) {
      if (categories[i].id == id) {
        return i;
      }
    }
    return categories.size();
  }
  /** A finger's tap at a point. */
  void Tap(const ui::Vector2f point) {
    context->ProcessMouseMove(static_cast<int>(point.x), static_cast<int>(point.y), 0);
    context->ProcessMouseButtonDown(0, 0);
    context->ProcessMouseButtonUp(0, 0);
  }
  static ui::Vector2f At(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border); }
  static ui::Vector2f SizeOf(ui::Element* e) { return e->GetBox().GetSize(ui::BoxArea::Border); }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  EmojiPicker picker;
  bool chrome_open = false;
  BottomChromeSpec chrome;
  std::vector<std::string> reacted;
  /** The composer's emoji key, as its click handler. */
  struct OpenInsertOnClick : ui::EventListener {
    explicit OpenInsertOnClick(EmojiKeyboardLayoutTest& test) : test(test) {}
    void ProcessEvent(ui::Event&) override {
      test.picker.OpenInsert(
          {"draft-input", [&inserted = test.inserted](const std::string& emoji, bool) { inserted.push_back(emoji); }});
    }
    EmojiKeyboardLayoutTest& test;
  } open_insert_on_click{*this};
  std::vector<std::string> inserted;
  bool focus_asked = false;
  int erased = 0;
  int remembered = 0;
  int flushed = 0;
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
  ui::Element* head = One("emoji-keyboard-head");
  ASSERT_NE(head, nullptr);
  EXPECT_TRUE(head->IsVisible());
  EXPECT_FLOAT_EQ(At(head).y, kHeight - kKeyboard) << "the category's name at the panel's top";
  EXPECT_EQ(Head(), Tr("emoji.category.recently_used"));
  ui::Element* body = Body();
  ASSERT_NE(body, nullptr);
  EXPECT_FALSE(document->GetElementById("emoji-picker-body")->IsVisible()) << "the list is the desktop's";
  EXPECT_FLOAT_EQ(At(body).y, At(head).y + SizeOf(head).y) << "the emoji under it";
  EXPECT_FLOAT_EQ(At(body).y + SizeOf(body).y, At(bar).y) << "down to the bar";

  const ui::ElementList tabs = All("emoji-keyboard-tab");
  ASSERT_EQ(tabs.size(), EmojiCatalog::StaticCategories().size() + 1) << "every category, recently used first";
  EXPECT_TRUE(tabs.front()->IsClassSet("emoji-keyboard-tab--active"));
  // Plain icons, not the categories' colour emoji: the recently used one a clock.
  for (ui::Element* tab : tabs) {
    ui::ElementList icon;
    tab->GetElementsByClassName(icon, "emoji-keyboard-tab-icon");
    ASSERT_EQ(icon.size(), 1u);
    const std::string src = icon[0]->GetAttribute<ui::String>("src", "").c_str();
    EXPECT_EQ(src.rfind("../icons/v2/", 0), 0u) << src;
  }
  {
    ui::ElementList icon;
    tabs.front()->GetElementsByClassName(icon, "emoji-keyboard-tab-icon");
    EXPECT_EQ(icon[0]->GetAttribute<ui::String>("src", ""), "../icons/v2/clock.svg");
  }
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

TEST_F(EmojiKeyboardLayoutTest, OneElementDrawsFourRowsScrollingSideways) {
  Open();
  ui::Element* body = Body();
  ElementEmojiGrid* grid = Grid();
  ASSERT_NE(grid, nullptr);
  ASSERT_NE(grid->Grid(), nullptr) << "it has the emoji";
  const EmojiKeyboardGrid numbers = Numbers();
  ASSERT_EQ(grid->Grid()->ColumnCount(), numbers.ColumnCount());
  EXPECT_EQ(grid->GetNumChildren(), 0) << "no element per emoji";
  EXPECT_TRUE(All("emoji-picker-cell").empty());

  EXPECT_FLOAT_EQ(At(grid).x, At(body).x + 4.f) << "inside the body's inset";
  EXPECT_FLOAT_EQ(SizeOf(grid).x, kColumn * static_cast<float>(numbers.ColumnCount())) << "every column, 52dp each";
  const float shown = (body->GetClientWidth() - 8.f) / kColumn;
  EXPECT_GT(shown, 7.f) << "a little over seven columns in view, as the iPhone's";
  EXPECT_LT(shown, 7.5f);
  EXPECT_FLOAT_EQ(SizeOf(grid).y, SizeOf(body).y) << "the rows share the body's height";
  EXPECT_GT(body->GetScrollWidth(), body->GetClientWidth() * 3.f) << "it scrolls sideways";
  EXPECT_FLOAT_EQ(body->GetScrollHeight(), body->GetClientHeight()) << "and not down";

  // Down the first column, then down the second: the one recent emoji alone in the first (a column of one keeps the
  // rows), the smileys straight after it.
  const float row = SizeOf(grid).y / 4.f;
  const auto glyph_at = [&](const float column, const float in_row) -> std::string {
    const std::string* glyph =
        grid->GlyphAt(At(grid) + ui::Vector2f(kColumn * column + kColumn / 2.f, row * in_row + row / 2.f));
    return glyph ? *glyph : "";
  };
  const std::vector<std::string> smileys = EmojiCatalog::BuildWithRecent({kRecent})[CategoryIndex("smileys")].glyphs;
  EXPECT_EQ(glyph_at(0, 0), kRecent);
  EXPECT_EQ(glyph_at(0, 1), "") << "nothing under it";
  for (size_t i = 0; i < 8; ++i) {
    EXPECT_EQ(glyph_at(1.f + static_cast<float>(i / 4), static_cast<float>(i % 4)), smileys[i]) << "emoji " << i;
  }

  // Drawn: only what the view shows (about nine columns of four), each emoji shaped once.
  context->Render();
  const int shaped = renderer.compiled;
  const int drawn = renderer.drawn;
  EXPECT_GT(drawn, 0);
  EXPECT_LT(drawn, 400) << "not the ~1,000 emoji";
  context->Render();
  EXPECT_EQ(renderer.compiled, shaped) << "a second frame shapes nothing again";
  EXPECT_LT(shaped, 400);
}

TEST_F(EmojiKeyboardLayoutTest, TheCategoriesFollowTheScrollAndATapScrollsToOne) {
  Open();
  ui::Element* body = Body();
  const ui::ElementList tabs = All("emoji-keyboard-tab");
  const auto active = [&tabs]() {
    for (size_t i = 0; i < tabs.size(); ++i) {
      if (tabs[i]->IsClassSet("emoji-keyboard-tab--active")) {
        return static_cast<int>(i);
      }
    }
    return -1;
  };
  const EmojiKeyboardGrid numbers = Numbers();

  // Scrolled by hand past the recently used one and into the smileys.
  body->SetScrollLeft(kColumn + 100.f);
  Step();
  EXPECT_EQ(active(), 1);
  EXPECT_EQ(Head(), Tr("emoji.category.smileys"));

  // A tap on a category: its first column at the body's left edge, its name over it, at once.
  const size_t animals = CategoryIndex("animals");
  ASSERT_LT(animals, tabs.size());
  tabs[animals]->Click();
  EXPECT_FLOAT_EQ(body->GetScrollLeft(), kColumn * static_cast<float>(numbers.FirstColumn(animals)));
  Step();
  EXPECT_EQ(active(), static_cast<int>(animals));
  EXPECT_EQ(Head(), Tr("emoji.category.animals"));
  const std::string* first = Grid()->GlyphAt(At(body) + ui::Vector2f(4.f + kColumn / 2.f, 10.f));
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(*first, EmojiCatalog::BuildWithRecent({kRecent})[animals].glyphs.front());

  // The last one: there too (or as far as the scroll goes), and it is the one shown as tapped.
  tabs.back()->Click();
  Step();
  EXPECT_FLOAT_EQ(body->GetScrollLeft(), std::min(kColumn * static_cast<float>(numbers.FirstColumn(tabs.size() - 1)),
                                                  body->GetScrollWidth() - body->GetClientWidth()));
  EXPECT_EQ(active(), static_cast<int>(tabs.size()) - 1);
  EXPECT_EQ(Head(), Tr("emoji.category.flags"));

  // Back to the start by hand.
  body->SetScrollLeft(0.f);
  Step();
  EXPECT_EQ(active(), 0);
  EXPECT_EQ(Head(), Tr("emoji.category.recently_used"));
}

TEST_F(EmojiKeyboardLayoutTest, EveryFrameDrawsTheEmojiInViewTheOpenAndAJumpIncluded) {
  // An emoji seen for the first time goes into the font's textures, which the font makes again at its next string:
  // a frame must not draw emoji with the textures that let go (a jump showed a blank page till the next frame).
  const auto frame = [this]() {
    renderer.textured = 0;
    renderer.stale = 0;
    context->Render();
  };
  Open();
  frame();
  EXPECT_GE(renderer.textured, 4 * 6) << "the first view's emoji, at once";
  EXPECT_EQ(renderer.stale, 0);

  const ui::ElementList tabs = All("emoji-keyboard-tab");
  for (size_t i = 1; i < tabs.size(); ++i) {
    tabs[i]->Click();
    Step();
    frame();
    EXPECT_GE(renderer.textured, 4 * 6) << "tab " << i << ": its emoji, in the first frame";
    EXPECT_EQ(renderer.stale, 0) << "tab " << i;
  }
}

TEST_F(EmojiKeyboardLayoutTest, PicksAndDeletesGoToTheFieldAndTheEmojiKeyTakesTheKeyboardBack) {
  Open();
  ElementEmojiGrid* grid = Grid();
  ASSERT_NE(grid, nullptr);
  const float row = SizeOf(grid).y / 4.f;
  const std::vector<std::string> smileys = EmojiCatalog::BuildWithRecent({kRecent})[CategoryIndex("smileys")].glyphs;
  Tap(At(grid) + ui::Vector2f(kColumn * 1.5f, row / 2.f));
  Tap(At(grid) + ui::Vector2f(kColumn * 1.5f, row + row / 2.f));
  Tap(At(grid) + ui::Vector2f(23.f, row + row / 2.f)); // under the one recent emoji: nothing
  Step();
  ASSERT_EQ(inserted, (std::vector<std::string>{smileys[0], smileys[1]}));
  EXPECT_FALSE(focus_asked) << "the field takes no focus: the on-screen keyboard stays down";
  EXPECT_TRUE(picker.IsOpen()) << "the keyboard stays up for the next one";
  EXPECT_EQ(remembered, 2);
  EXPECT_EQ(flushed, 0) << "the recent ones are kept once, when it closes";

  One("emoji-keyboard-delete")->Click();
  Step();
  EXPECT_EQ(erased, 1);
  EXPECT_TRUE(picker.IsOpen());

  // The emoji key again (it shows a keyboard now): the panel goes and the field has the focus, so the keyboard comes up.
  Open();
  EXPECT_FALSE(picker.IsOpen());
  EXPECT_FALSE(chrome_open);
  EXPECT_EQ(context->GetFocusElement(), document->GetElementById("draft-input"));
  EXPECT_EQ(flushed, 1);
}

TEST_F(EmojiKeyboardLayoutTest, AReactionHasTheSameKeyboardWithNoDeleteKeyAndAPickClosesIt) {
  OpenReact();
  ASSERT_TRUE(picker.IsOpen());
  ASSERT_TRUE(chrome_open) << "the keyboard's place, not a sheet";
  EXPECT_EQ(chrome.key, "emoji_react") << "its own key: the emoji key keeps its emoji";
  EXPECT_TRUE(chrome.rml_path.ends_with("emoji_picker.rml")) << chrome.rml_path;
  ui::Element* panel = document->GetElementById("shell-emoji-keyboard-panel");
  ASSERT_NE(panel, nullptr);
  EXPECT_FLOAT_EQ(At(panel).y, kHeight - kKeyboard);
  for (const char* cls : {"emoji-sheet-top", "emoji-picker-header", "emoji-picker-rail"}) {
    ui::Element* part = One(cls);
    ASSERT_NE(part, nullptr) << cls;
    EXPECT_FALSE(part->IsVisible()) << cls << ": no title, grabber, X or side rail";
  }
  EXPECT_FALSE(document->GetElementById("emoji-picker-body")->IsVisible()) << "no list";
  ElementEmojiGrid* grid = Grid();
  ASSERT_NE(grid, nullptr);
  ASSERT_NE(grid->Grid(), nullptr) << "the four rows, as for a field";
  EXPECT_EQ(Head(), Tr("emoji.category.recently_used"));
  const ui::ElementList tabs = All("emoji-keyboard-tab");
  ASSERT_EQ(tabs.size(), EmojiCatalog::StaticCategories().size() + 1);
  EXPECT_TRUE(All("emoji-keyboard-delete").empty()) << "nothing to delete";
  EXPECT_NEAR(At(tabs.back()).x + SizeOf(tabs.back()).x, kWidth - 4.f - 1.f, 0.5f) << "the categories fill the bar";

  const float row = SizeOf(grid).y / 4.f;
  const std::vector<std::string> smileys = EmojiCatalog::BuildWithRecent({kRecent})[CategoryIndex("smileys")].glyphs;
  Tap(At(grid) + ui::Vector2f(kColumn * 1.5f, row / 2.f));
  Step();
  EXPECT_EQ(reacted, (std::vector<std::string>{smileys[0]}));
  EXPECT_TRUE(inserted.empty());
  EXPECT_EQ(remembered, 1);
  EXPECT_FALSE(picker.IsOpen()) << "one reaction: it closes";
  EXPECT_FALSE(chrome_open);
  EXPECT_EQ(flushed, 1);
}

TEST_F(EmojiKeyboardLayoutTest, AReactionsKeyboardClosesOnAPressElsewhereAndTheEmojiKeyOpensTheFields) {
  // A press in the field: the keyboard goes and the press goes on (the field takes it, so its keyboard comes up).
  OpenReact();
  ui::Element* field = document->GetElementById("draft-input");
  Tap(At(field) + ui::Vector2f(4.f, 4.f));
  Step();
  EXPECT_FALSE(picker.IsOpen());
  EXPECT_FALSE(chrome_open);
  EXPECT_EQ(context->GetFocusElement(), field);
  EXPECT_TRUE(reacted.empty());

  // The emoji key: its press (outside the keyboard) comes before its click, which opens the field's keyboard (the
  // composer's handler: OpenInsert); the close the press asked for, run after that, leaves that one up.
  OpenReact();
  ASSERT_TRUE(picker.IsOpen());
  ui::Element* emoji_key = document->GetElementById("emoji-key");
  emoji_key->AddEventListener(ui::EventId::Click, &open_insert_on_click);
  Tap(At(emoji_key) + ui::Vector2f(4.f, 4.f));
  Step();
  emoji_key->RemoveEventListener(ui::EventId::Click, &open_insert_on_click);
  EXPECT_TRUE(picker.IsOpen());
  EXPECT_EQ(chrome.key, "emoji_picker");
  EXPECT_EQ(All("emoji-keyboard-delete").size(), 1u) << "the field's, with its delete key";
  EXPECT_TRUE(reacted.empty());
}

TEST_F(EmojiKeyboardLayoutTest, APressShowsTheEmojiBiggerOverItsPlaceTillTheFingerLifts) {
  Open();
  ElementEmojiGrid* grid = Grid();
  ASSERT_NE(grid, nullptr);
  ui::Element* popup = document->GetElementById("emoji-key-popup");
  ASSERT_NE(popup, nullptr);
  EXPECT_FALSE(popup->IsVisible());

  // The finger down on the smileys' second emoji (first column, second row).
  const float row = SizeOf(grid).y / 4.f;
  const ui::Vector2f place = At(grid) + ui::Vector2f(kColumn, row);
  context->ProcessMouseMove(static_cast<int>(place.x + kColumn / 2.f), static_cast<int>(place.y + row / 2.f), 0);
  const auto pressed = std::chrono::steady_clock::now();
  context->ProcessMouseButtonDown(0, 0);
  Step();
  ASSERT_TRUE(popup->IsVisible());
  const std::vector<std::string> smileys = EmojiCatalog::BuildWithRecent({kRecent})[CategoryIndex("smileys")].glyphs;
  ui::ElementList glyph;
  popup->GetElementsByClassName(glyph, "emoji-key-popup-glyph");
  ASSERT_EQ(glyph.size(), 1u);
  EXPECT_EQ(glyph[0]->GetInnerRML(), smileys[1]);
  EXPECT_NEAR(At(popup).x + SizeOf(popup).x / 2.f, place.x + kColumn / 2.f, 1.f) << "centred over the place";
  EXPECT_NEAR(At(popup).y + SizeOf(popup).y, place.y + row, 1.f) << "its bottom on the place's";
  EXPECT_GT(SizeOf(popup).y, row + 20.f) << "rising over it";
  EXPECT_GT(SizeOf(popup).x, kColumn);

  // Lifted at once (a quick tap): still up a moment, then gone; the emoji went in.
  context->ProcessMouseButtonUp(0, 0);
  Step();
  if (std::chrono::steady_clock::now() - pressed < std::chrono::milliseconds(90)) {
    EXPECT_TRUE(popup->IsVisible()); // (a loaded machine may take longer than the moment itself)
  }
  EXPECT_EQ(inserted, (std::vector<std::string>{smileys[1]}));
  std::this_thread::sleep_for(std::chrono::milliseconds(150));
  Step();
  EXPECT_FALSE(popup->IsVisible());

  // A press that turns into a drag: gone as the grid scrolls.
  context->ProcessMouseButtonDown(0, 0);
  Step();
  ASSERT_TRUE(popup->IsVisible());
  Body()->SetScrollLeft(100.f);
  Step();
  EXPECT_FALSE(popup->IsVisible());
}

} // namespace
} // namespace pbr
