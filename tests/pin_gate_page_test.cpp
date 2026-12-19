// The PIN gate's restore and link pages through the real ShellHost on the real window document and stylesheets (a
// 390 x 844 phone): the recovery-phrase entry page (a full page, 24 cells in three columns, typing through the real text
// fields and key events into the real PinGateController) and the new device's link page. The words are test data from the
// public list, never an account's.
#include "common/runtime/AppRuntime.h"
#include "i18n/LocalizationService.h"
#include "platform/IAssetLocator.h"
#include "present/PinGateController.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/DocumentLoader.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellHostPorts.h"
#include "view/ShellLayout.h"
#include "view/ViewCatalog.h"

#include <ui/base/Input.h>
#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <filesystem>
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

/** A system whose clipboard the test sets (what Cmd/Ctrl+V reads). */
class ClipSystem : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return 0.0; }
  void GetClipboardText(ui::String& text) override { text = clipboard.c_str(); }
  void SetClipboardText(const ui::String& text) override { clipboard = text.c_str(); }
  std::string clipboard;
};

class AssetsLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).string();
  }
};

/** Words of the public list (checksum aside: the core's, not the page's, decides that). */
constexpr const char* kWords[] = {"abandon", "ability",  "able",    "about",   "above",    "absent",
                                  "absorb",  "abstract", "absurd",  "abuse",   "access",   "accident",
                                  "account", "accuse",   "achieve", "acid",    "acoustic", "acquire",
                                  "across",  "act",      "action",  "actress", "actual",   "adapt"};

class PinGatePageTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    ui::SetSystemInterface(&system_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    ASSERT_TRUE(ui::LoadFontFace(Path("fonts/LatoLatin-Regular.ttf")));
    ASSERT_TRUE(ui::LoadFontFace(Path("fonts/Inter-Regular.ttf"), /*fallback_face=*/true));
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    context_ = ui::CreateContext("pin-gate-page-test", {Width(), Height()});
    ASSERT_NE(context_, nullptr);
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(&locator_);
    ViewCatalog::ClearCache();
    host_.Initialize(context_);
    ASSERT_TRUE(host_.RegisterWindowModel(context_));
    ASSERT_TRUE(DataModelHost::Instance().Register(
        context_, "chat", [this](ui::DataModelConstructor& ctor) { BindChatScreenState(ctor, chat_); }));
    ASSERT_TRUE(DataModelHost::Instance().Register(
        context_, "shell", [this](ui::DataModelConstructor& ctor) { BindChatShellState(ctor, shell_); }));
    document_ = DocumentLoader::LoadFile(context_, Path("samples/window_shell.rml"));
    ASSERT_NE(document_, nullptr);
    host_.State().column_layout = ColumnLayout::Stacked;
    host_.State().rail = false;
    host_.State().desktop_computer = false; // a phone's pages
    ShellLayout::SyncColumnLayoutString(host_.State());
    host_.State().titlebar_visible = false;
    // Each reading of the clock a second later: a choice is never "the same tap again".
    controller_.SetClockForTest([this]() { return clock_ += std::chrono::seconds(1); });
    host_.BindPinGateActions(MakePinGateActionPorts(controller_));
    controller_.BindShellPinGate(MakeShellPinGatePorts(host_));
    UnlockGateCompletePorts complete;
    complete.complete_phrase_restore = [this](const SecretText&, const SecretText& phrase, bool,
                                              const std::vector<std::string>&) {
      submitted_ = phrase.Reveal();
      ++submits_;
    };
    complete.cancel = [this]() { ++cancels_; };
    complete.pick_saved_copy = [](std::function<void(std::string, std::optional<std::string>)> picked) {
      picked("pp-account-2026-10-30.json", std::string("{}"));
    };
    controller_.BindGateComplete(std::move(complete));
    host_.SyncLayout();
    Settle();
  }

  void TearDown() override {
    controller_.BindShellPinGate({});
    controller_.BindGateComplete({});
    host_.BindPinGateActions({});
    Settle();
    AppRuntime::ShutdownUI();
    AppRuntime::InitializeUI();
    IAssetLocator::SetInstance(nullptr);
    ViewCatalog::ClearCache();
    DocumentLoader::CloseActive(context_);
    DataModelHost::Instance().Clear();
    ui::RemoveContext("pin-gate-page-test");
    ui::Shutdown();
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
  }

  virtual int Width() const { return 390; }
  virtual int Height() const { return 844; }

  static std::string Path(const char* relative) { return std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative; }

  void Settle() {
    for (int i = 0; i < 4; ++i) {
      AppRuntime::RunUITasks();
      context_->Update();
      host_.NotifyFrameEnd(context_);
    }
  }

  void ShowPhrasePage() {
    controller_.ShowIdentityFork(IdentityForkMode::RestoreOnly);
    controller_.OnIdentityPhrase();
    Settle();
  }

  std::vector<ui::Element*> All(const char* cls) {
    ui::ElementList found;
    document_->GetElementsByClassName(found, cls);
    return std::vector<ui::Element*>(found.begin(), found.end());
  }
  ui::Element* Cell(const int index) { return All("phrase-input").at(static_cast<size_t>(index)); }
  ui::Element* Card(const int index) { return All("phrase-card").at(static_cast<size_t>(index)); }
  /** Types `text` into cell `index` the way the keyboard does: focus, then the text-input event. */
  void Type(const int index, const std::string& text) {
    Cell(index)->Focus();
    context_->ProcessTextInput(text.c_str());
    Settle();
  }
  void Key(const ui::Input::KeyIdentifier key) {
    context_->ProcessKeyDown(key, 0);
    context_->ProcessKeyUp(key, 0);
    Settle();
  }
  /** Cmd/Ctrl+V in the focused cell. */
  void PasteKey() {
    context_->ProcessKeyDown(ui::Input::KI_V, ui::Input::KM_CTRL);
    context_->ProcessKeyUp(ui::Input::KI_V, ui::Input::KM_CTRL);
    Settle();
  }
  int FocusedCell() {
    const auto cells = All("phrase-input");
    for (size_t i = 0; i < cells.size(); ++i) {
      if (cells[i] == context_->GetFocusElement()) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }
  std::string Text(const int index) {
    return host_.State().pin_gate.phrase_cells.at(static_cast<size_t>(index)).text.c_str();
  }
  static bool Has(ui::Element* element, const char* cls) { return element->IsClassSet(cls); }

  NullRender renderer_;
  ClipSystem system_;
  AssetsLocator locator_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  ShellHost host_;
  ChatScreenState chat_;
  ChatShellState shell_;
  std::chrono::steady_clock::time_point clock_{};
  PinGateController controller_;
  std::string submitted_;
  int submits_ = 0;
  int cancels_ = 0;
};

TEST_F(PinGatePageTest, ThePhraseEntryIsAFullPageOfTwentyFourCellsInThreeColumnsWithATitleOnly) {
  ShowPhrasePage();
  ASSERT_EQ(All("phrase-input").size(), 24u);
  ASSERT_EQ(All("shell-pin-gate--page").size(), 1u);
  EXPECT_TRUE(All("shell-dialog-message").empty()) << "no caption";
  EXPECT_TRUE(All("shell-scrim").empty()) << "not a card over the dimmed start page";
  const ui::Vector2f at = All("shell-pin-gate--page").front()->GetAbsoluteOffset(ui::BoxArea::Border);
  const ui::Vector2f size = All("shell-pin-gate--page").front()->GetBox().GetSize(ui::BoxArea::Border);
  EXPECT_FLOAT_EQ(at.x, 0.f);
  EXPECT_FLOAT_EQ(at.y, 0.f);
  ui::Element* mount = document_->GetElementById("shell-pin-gate-mount");
  ASSERT_NE(mount, nullptr);
  EXPECT_FLOAT_EQ(size.x, mount->GetBox().GetSize(ui::BoxArea::Border).x);
  EXPECT_FLOAT_EQ(size.y, mount->GetBox().GetSize(ui::BoxArea::Border).y) << "the whole window";
  EXPECT_FLOAT_EQ(size.x, 390.f);
  // Three to a row, read left to right then down: cells 1..3 share a top, cell 4 starts the next row below cell 1.
  const auto top = [this](const int i) { return Card(i)->GetAbsoluteOffset(ui::BoxArea::Border).y; };
  const auto left = [this](const int i) { return Card(i)->GetAbsoluteOffset(ui::BoxArea::Border).x; };
  EXPECT_FLOAT_EQ(top(0), top(1));
  EXPECT_FLOAT_EQ(top(1), top(2));
  EXPECT_GT(top(3), top(0));
  EXPECT_FLOAT_EQ(left(0), left(3));
  EXPECT_LT(left(0), left(1));
  EXPECT_LT(left(1), left(2));
  EXPECT_EQ(All("recovery-num").at(0)->GetInnerRML(), "1");
  EXPECT_EQ(All("recovery-num").at(23)->GetInnerRML(), "24");
}

TEST_F(PinGatePageTest, AllTwentyFourCellsAreOnScreenWithTheFooterOnAPhone) {
  ShowPhrasePage();
  const float bottom =
      Cell(23)->GetAbsoluteOffset(ui::BoxArea::Border).y + Cell(23)->GetBox().GetSize(ui::BoxArea::Border).y;
  EXPECT_LE(bottom, 844.f);
}

// The bare Home has a cached dock layout that deliberately stays under the keyboard. The PIN gate over it must
// instead shrink to the keyboard top, and a cell focused before the keyboard arrived must be revealed after layout.
TEST_F(PinGatePageTest, RecoveryOverTheCachedHomeRevealsTheFocusedLastRowWhenTheKeyboardArrives) {
  host_.SelectNavTab(NavTab::Home);
  Settle();
  ASSERT_NE(document_->GetElementById("home-landing"), nullptr);
  host_.SetSafeAreaInsetsFromPrefs(47, 34);
  Settle();
  ui::Element* root = document_->GetElementById("shell-root");
  ASSERT_NE(root, nullptr);
  const float resting_bottom = root->GetProperty<float>("bottom");
  host_.SetSafeAreaInsetsFromPrefs(47, 400);
  Settle();
  ASSERT_FLOAT_EQ(root->GetProperty<float>("bottom"), resting_bottom) << "the Home dock cache is active";
  host_.SetSafeAreaInsetsFromPrefs(47, 34);
  host_.RefreshSafeAreaInsets(context_);
  Settle();

  ShowPhrasePage();
  Cell(23)->Focus();
  Settle();
  host_.SetSafeAreaInsetsFromPrefs(47, 400);
  Settle();

  constexpr float keyboard_top = 844.f - 400.f;
  ui::Element* scroll = All("shell-pin-gate-page-scroll").front();
  const float scroll_top = scroll->GetAbsoluteOffset(ui::BoxArea::Border).y;
  EXPECT_LE(scroll_top + scroll->GetClientHeight(), keyboard_top + 1.f);
  EXPECT_GT(scroll->GetScrollTop(), 0.f);
  const float field_top = Cell(23)->GetAbsoluteOffset(ui::BoxArea::Border).y;
  EXPECT_GE(field_top, scroll_top);
  EXPECT_LE(field_top + Cell(23)->GetBox().GetSize(ui::BoxArea::Border).y, keyboard_top + 1.f);
  Type(23, "adapt");
  EXPECT_EQ(Text(23), "adapt");
  EXPECT_EQ(FocusedCell(), 23);
  EXPECT_EQ(submits_, 0);
}

TEST_F(PinGatePageTest, TheFinalTwoRowsStayEditableAsTypingAdvancesAboveTheKeyboard) {
  ShowPhrasePage();
  host_.SetSafeAreaInsetsFromPrefs(47, 400);
  Settle();
  host_.ApplyPhraseCellRequests(18, -1);
  Settle();
  ui::Element* scroll = All("shell-pin-gate-page-scroll").front();
  constexpr float keyboard_top = 844.f - 400.f;
  for (int i = 18; i < 24; ++i) {
    ASSERT_EQ(FocusedCell(), i);
    const float top = Cell(i)->GetAbsoluteOffset(ui::BoxArea::Border).y;
    EXPECT_GE(top, scroll->GetAbsoluteOffset(ui::BoxArea::Border).y);
    EXPECT_LE(top + Cell(i)->GetBox().GetSize(ui::BoxArea::Border).y, keyboard_top + 1.f);
    context_->ProcessTextInput(kWords[i]);
    Settle();
    EXPECT_EQ(Text(i), kWords[i]);
    if (i < 23) {
      Key(ui::Input::KI_RETURN);
    }
  }
  EXPECT_EQ(submits_, 0);
}

TEST_F(PinGatePageTest, ATypedWordWithASpaceFillsTheCellAndMovesOn) {
  ShowPhrasePage();
  Type(0, "Abandon ");
  EXPECT_EQ(Text(0), "abandon");
  EXPECT_EQ(std::string(Cell(0)->GetAttribute<ui::String>("value", "<none>").c_str()), "abandon")
      << "the field itself shows the lower-cased word, not what was typed";
  EXPECT_EQ(FocusedCell(), 1);
  Type(1, "ability,");
  EXPECT_EQ(Text(1), "ability");
  EXPECT_EQ(FocusedCell(), 2);
  Type(2, "able\xE3\x80\x80"); // a full-width space
  EXPECT_EQ(Text(2), "able");
  EXPECT_EQ(FocusedCell(), 3);
  Type(3, "about\xEF\xBC\x8C"); // a full-width comma
  EXPECT_EQ(FocusedCell(), 4);
}

TEST_F(PinGatePageTest, EnterEndsTheCellAndBackspaceInAnEmptyCellGoesBack) {
  ShowPhrasePage();
  Type(0, "abandon");
  EXPECT_EQ(FocusedCell(), 0);
  Key(ui::Input::KI_RETURN);
  EXPECT_EQ(FocusedCell(), 1);
  Key(ui::Input::KI_BACK);
  EXPECT_EQ(FocusedCell(), 0) << "cell 2 was empty";
  EXPECT_EQ(Text(0), "abandon");
  Key(ui::Input::KI_BACK); // deletes a letter of cell 1; the cell was not empty, so the focus stays
  EXPECT_EQ(FocusedCell(), 0);
  EXPECT_EQ(Text(0), "abando");
}

TEST_F(PinGatePageTest, BackspaceThatEmptiesACellStaysInItAndTheNextOneGoesBackWithTheWordIntact) {
  ShowPhrasePage();
  Type(0, "abandon ");
  Type(1, "ability ");
  ASSERT_EQ(FocusedCell(), 2);
  Type(2, "a"); // one letter in an empty cell past the first
  EXPECT_EQ(Text(2), "a");
  Key(ui::Input::KI_BACK); // the letter goes; the cell was not empty before, so the focus stays
  EXPECT_EQ(FocusedCell(), 2);
  EXPECT_EQ(Text(2), "");
  EXPECT_EQ(std::string(Cell(2)->GetAttribute<ui::String>("value", "<none>").c_str()), "")
      << "the field and the model agree: the letter does not come back";
  Key(ui::Input::KI_BACK); // the cell was empty: the focus goes to the cell before it, its word untouched
  EXPECT_EQ(FocusedCell(), 1);
  EXPECT_EQ(Text(1), "ability");
  EXPECT_EQ(Text(0), "abandon");
}

TEST_F(PinGatePageTest, CtrlVWithAWholePhraseFillsTheCellsFromTheFocusedOneOnWhateverSeparatesTheWords) {
  ShowPhrasePage();
  Type(0, "zoo ");
  Cell(2)->Focus();
  Settle();
  // 24 words with line breaks and tabs: far past the field's old 64 bytes, and the field alone would run the words together.
  std::string phrase;
  for (int i = 0; i < 22; ++i) {
    phrase += std::string(kWords[static_cast<size_t>(i)]) + (i % 3 == 0 ? "\r\n" : i % 3 == 1 ? "\t" : " ");
  }
  system_.clipboard = phrase;
  PasteKey();
  EXPECT_EQ(Text(0), "zoo") << "cells before the focused one are kept";
  EXPECT_EQ(Text(1), "");
  EXPECT_EQ(Text(2), kWords[0]);
  EXPECT_EQ(Text(3), kWords[1]);
  EXPECT_EQ(Text(23), kWords[21]) << "the 22 words fill cells 3..24";
  EXPECT_EQ(std::string(Cell(23)->GetAttribute<ui::String>("value", "<none>").c_str()), kWords[21]);
  EXPECT_EQ(std::string(Cell(2)->GetAttribute<ui::String>("value", "<none>").c_str()), kWords[0])
      << "the field shows one word, not the whole clipboard";
}

TEST_F(PinGatePageTest, ThePhrasePageHasNoPasteButtonAndASystemPasteStillFillsFromTheCell) {
  ShowPhrasePage();
  EXPECT_TRUE(All("shell-pin-gate-paste").empty()) << "the keyboard covers it: no Paste button on this page";
  std::string words;
  for (int i = 0; i < 24; ++i) {
    words += (i ? " " : "") + std::string(i % 2 ? "able" : "about");
  }
  Type(0, words);
  for (int i = 0; i < 24; ++i) {
    EXPECT_EQ(Text(i), i % 2 ? "able" : "about") << "cell " << i + 1;
  }
}

TEST_F(PinGatePageTest, TheClipboardIsClearedOnlyWhenItStillHoldsTheText) {
  ShellPinGatePorts ports = MakeShellPinGatePorts(host_);
  system_.clipboard = "some words";
  ports.clear_clipboard_if_equals("other words");
  EXPECT_EQ(system_.clipboard, "some words") << "the person copied something else meanwhile";
  ports.clear_clipboard_if_equals("some words");
  EXPECT_EQ(system_.clipboard, "");
}

TEST_F(PinGatePageTest, CtrlVWithOneWordIsLeftToTheField) {
  ShowPhrasePage();
  Cell(0)->Focus();
  system_.clipboard = "zoo";
  PasteKey();
  EXPECT_EQ(Text(0), "zoo");
  EXPECT_EQ(Text(1), "");
}

TEST_F(PinGatePageTest, ALongPressPasteOfLineSeparatedWordsFillsTheCellsAndASpaceSeparatedOneToo) {
  ShowPhrasePage();
  Cell(0)->Focus();
  context_->ProcessTextInput("abandon\nability\nable");
  Settle();
  EXPECT_EQ(Text(0), "abandon");
  EXPECT_EQ(Text(1), "ability");
  EXPECT_EQ(Text(2), "able");
  Cell(5)->Focus();
  std::string spaced;
  for (int i = 0; i < 18; ++i) {
    spaced += std::string(kWords[static_cast<size_t>(i)]) + " ";
  }
  ASSERT_GT(spaced.size(), 64u) << "longer than the old maxlength";
  context_->ProcessTextInput(spaced.c_str());
  Settle();
  EXPECT_EQ(Text(5), kWords[0]);
  EXPECT_EQ(Text(22), kWords[17]) << "the field took it whole (it is no longer cut) and the cells split it";
}

TEST_F(PinGatePageTest, ALastKeystrokeAndContinueInOneFrameSubmitsWhatWasTyped) {
  ShowPhrasePage();
  std::string first23;
  for (int i = 0; i < 23; ++i) {
    first23 += std::string(kWords[static_cast<size_t>(i)]) + " ";
  }
  Cell(0)->Focus();
  context_->ProcessTextInput(first23.c_str());
  Settle();
  ASSERT_EQ(Text(22), kWords[22 - 0]) << "23 words in";
  Cell(23)->Focus();
  Settle();
  context_->ProcessTextInput(kWords[23]); // the last word, and Continue in the same frame (no Settle between)
  ui::Element* submit = nullptr;
  for (ui::Element* button : All("btn-primary")) {
    if (button->GetInnerRML() == "Continue") {
      submit = button;
    }
  }
  ASSERT_NE(submit, nullptr);
  submit->Click();
  Settle();
  EXPECT_EQ(submits_, 1);
  EXPECT_NE(submitted_.find(kWords[23]), std::string::npos);
}

TEST_F(PinGatePageTest, SeveralWordsAtOnceFillTheCellsFromTheCurrentOne) {
  ShowPhrasePage();
  Type(4, "able about above");
  EXPECT_EQ(Text(3), "");
  EXPECT_EQ(Text(4), "able");
  EXPECT_EQ(Text(5), "about");
  EXPECT_EQ(Text(6), "above");
  EXPECT_EQ(FocusedCell(), 7);
}

TEST_F(PinGatePageTest, AWordNotOnTheListTurnsRedWhenFocusLeavesAndNotBefore) {
  ShowPhrasePage();
  Type(0, "abandonn");
  EXPECT_FALSE(Has(Card(0), "phrase-bad"));
  Cell(1)->Focus();
  Settle();
  EXPECT_TRUE(Has(Card(0), "phrase-bad"));
}

TEST_F(PinGatePageTest, ContinueWithGapsMarksEveryOneShowsTheFirstAndSubmitsNothing) {
  ShowPhrasePage();
  Type(0, "abandon ");
  controller_.OnSubmit();
  Settle();
  EXPECT_EQ(submits_, 0);
  EXPECT_FALSE(Has(Card(0), "phrase-bad"));
  for (int i = 1; i < 24; ++i) {
    EXPECT_TRUE(Has(Card(i), "phrase-bad")) << i;
  }
}

class PinGatePageNarrowTest : public PinGatePageTest {
protected:
  int Width() const override { return 320; }
  int Height() const override { return 568; }
};

// The cells share the display page's metrics (52dp tall, 17dp words, 15dp under 360dp): the widest list words on one
// line, no clipping, at 390dp and at 320dp.
void ExpectWidestWordsFit(const std::vector<ui::Element*>& cells, const std::vector<ui::Element*>& cards,
                          const float width) {
  ASSERT_EQ(cells.size(), 24u);
  for (size_t i = 0; i < cells.size(); ++i) {
    EXPECT_GE(cards[i]->GetBox().GetSize(ui::BoxArea::Border).y, 44.f);
    EXPECT_FLOAT_EQ(cards[i]->GetBox().GetSize(ui::BoxArea::Border).y, 52.f);
    EXPECT_LE(cells[i]->GetScrollWidth(), cells[i]->GetClientWidth() + 0.5f) << "cell " << i + 1 << " clipped";
    EXPECT_FLOAT_EQ(cells[i]->GetProperty<float>("font-size"), width < 360.f ? 15.f : 17.f);
    const float right =
        cards[i]->GetAbsoluteOffset(ui::BoxArea::Border).x + cards[i]->GetBox().GetSize(ui::BoxArea::Border).x;
    EXPECT_LE(right, width) << "cell " << i + 1 << " inside the page";
  }
}

const char* const kWidestWords =
    "mushroom marriage midnight swimming tomorrow wrestle mixture maximum mushroom marriage midnight swimming "
    "tomorrow wrestle mixture maximum mushroom marriage midnight swimming tomorrow wrestle mixture maximum";

TEST_F(PinGatePageTest, TheWidestWordsFitTheirCellsAt390) {
  ShowPhrasePage();
  controller_.OnPhrasePaste(kWidestWords);
  Settle();
  ExpectWidestWordsFit(All("phrase-input"), All("phrase-card"), 390.f);
}

TEST_F(PinGatePageNarrowTest, TheWidestWordsFitTheirCellsAt320) {
  ShowPhrasePage();
  controller_.OnPhrasePaste(kWidestWords);
  Settle();
  ExpectWidestWordsFit(All("phrase-input"), All("phrase-card"), 320.f);
}

// The entry page on the phones the owner tried (iPhone 11: 414 x 896): the cursor, the number, the head.
struct Rect {
  float left, top, right, bottom;
  float MidY() const { return (top + bottom) / 2; }
};

Rect BoxOf(ui::Element* e, const ui::BoxArea area = ui::BoxArea::Border) {
  const ui::Vector2f at = e->GetAbsoluteOffset(area);
  const ui::Vector2f size = e->GetBox().GetSize(area);
  return {at.x, at.y, at.x + size.x, at.y + size.y};
}

bool Intersects(const Rect& a, const Rect& b) {
  return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

class PinGatePage414Test : public PinGatePageTest {
protected:
  int Width() const override { return 414; }
  int Height() const override { return 896; }
};

#define PP_EXPECT_ENTRY_GEOMETRY(width)                                                                               \
  do {                                                                                                                \
    ShowPhrasePage();                                                                                                 \
    controller_.OnPhrasePaste(kWidestWords);                                                                          \
    Settle();                                                                                                         \
    const auto inputs = All("phrase-input");                                                                          \
    const auto cards = All("phrase-card");                                                                            \
    const auto numbers = All("recovery-num");                                                                         \
    ASSERT_EQ(inputs.size(), 24u);                                                                                    \
    for (size_t i = 0; i < inputs.size(); ++i) {                                                                      \
      const Rect card = BoxOf(cards[i]);                                                                              \
      const Rect box = BoxOf(inputs[i]);                                                                              \
      const Rect text = BoxOf(inputs[i], ui::BoxArea::Content);                                                       \
      EXPECT_NEAR(box.MidY(), card.MidY(), 2.f)                                                                       \
          << "cell " << i + 1 << ": the input is centred in its cell (card " << card.top << ".." << card.bottom       \
          << ", input " << box.top << ".." << box.bottom << ", number " << BoxOf(numbers[i]).top << ".."              \
          << BoxOf(numbers[i]).bottom << ")";                                                                         \
      EXPECT_FALSE(Intersects(text, BoxOf(numbers[i]))) << "cell " << i + 1 << ": the text area clears the number";   \
      EXPECT_NEAR(box.left - card.left, 8.f, 1.5f) << "cell " << i + 1 << ": the word starts at the card padding";    \
      EXPECT_LE(inputs[i]->GetScrollWidth(), inputs[i]->GetClientWidth() + 0.5f) << "cell " << i + 1;                 \
      EXPECT_LE(BoxOf(numbers[i]).bottom - card.top, 20.f) << "the number stays small in the corner";                 \
    }                                                                                                                 \
    const auto titles = All("shell-dialog-title");                                                                    \
    ASSERT_EQ(titles.size(), 1u);                                                                                     \
    EXPECT_GE(BoxOf(cards[0]).top - BoxOf(titles[0]).bottom, 12.f) << "the title is clear of the first row";          \
    EXPECT_LE(BoxOf(titles[0]).top, 20.f) << "no blank band above the title";                                         \
    EXPECT_TRUE(All("shell-pin-gate-page-back").empty()) << "no Back in the header";                                  \
    const auto actions = All("shell-dialog-actions");                                                                 \
    ASSERT_EQ(actions.size(), 1u);                                                                                    \
    ASSERT_EQ(actions[0]->GetNumChildren(), 3);                                                                       \
    const Rect last = BoxOf(actions[0]->GetChild(2));                                                                 \
    const Rect pg = BoxOf(All("shell-pin-gate--page").front());                                                       \
    EXPECT_GE(pg.bottom - last.bottom, 24.f) << "24dp under the last button";                                         \
    EXPECT_LE(BoxOf(actions[0]->GetChild(0)).top - BoxOf(cards[23]).bottom, 40.f) << "the column is under the grid";  \
    RecordProperty("page" #width "_last_bottom_to_page_bottom", std::to_string(pg.bottom - last.bottom));             \
    RecordProperty("page" #width "_column_height", std::to_string(last.bottom - BoxOf(actions[0]->GetChild(0)).top)); \
    RecordProperty("page" #width "_last_bottom", std::to_string(last.bottom));                                        \
    std::cout << "[geometry " #width "] last bottom " << last.bottom << " page bottom " << pg.bottom << " column "    \
              << BoxOf(actions[0]->GetChild(0)).top << ".." << last.bottom << " grid bottom "                         \
              << BoxOf(cards[23]).bottom << std::endl;                                                                \
  } while (false)

TEST_F(PinGatePageTest, TheEntryCellsCentreTheirInputClearOfTheNumberAndTheHeadHasOnlyTheTitleAt390) {
  PP_EXPECT_ENTRY_GEOMETRY(390);
}

TEST_F(PinGatePage414Test, TheEntryCellsCentreTheirInputClearOfTheNumberAndTheHeadHasOnlyTheTitleAt414) {
  PP_EXPECT_ENTRY_GEOMETRY(414);
}

TEST_F(PinGatePageTest, APickedSavedCopyIsOnThePillOnceAndTheButtonKeepsItsNameNoLineUnderIt) {
  ShowPhrasePage();
  EXPECT_TRUE(host_.State().toasts.empty());
  controller_.OnUseSavedCopy();
  Settle();
  ASSERT_EQ(host_.State().toasts.size(), 1u);
  EXPECT_EQ(std::string(host_.State().toasts.front().message.c_str()),
            Tr("pin.phrase_saved_copy_selected", {{"name", "pp-account-2026-10-30.json"}}));
  ASSERT_EQ(All("shell-pin-gate-copy").size(), 1u);
  EXPECT_NE(All("shell-pin-gate-copy").front()->GetInnerRML().find("pp-account-2026-10-30.json"), std::string::npos)
      << "the button itself shows that a copy is attached";
  EXPECT_TRUE(All("shell-pin-gate-note").empty()) << "no status line under the button";
}

TEST_F(PinGatePageTest, TheEntryPageColumnIsContinueSavedCopyAndTheNeutralBackAllFullWidthTwelveApart) {
  ShowPhrasePage();
  EXPECT_TRUE(All("shell-pin-gate-page-back").empty());
  ASSERT_EQ(All("shell-dialog-actions").size(), 1u);
  ui::Element* column = All("shell-dialog-actions").front();
  ASSERT_EQ(column->GetNumChildren(), 3);
  const Rect page = BoxOf(All("shell-pin-gate-page-scroll").front());
  ui::Element* cont = column->GetChild(0);
  ui::Element* copy = column->GetChild(1);
  ui::Element* back = column->GetChild(2);
  EXPECT_TRUE(Has(cont, "btn-primary"));
  EXPECT_TRUE(Has(copy, "btn-secondary"));
  EXPECT_TRUE(Has(copy, "shell-pin-gate-copy"));
  EXPECT_TRUE(Has(back, "btn-neutral"));
  EXPECT_FALSE(Has(back, "btn-ghost"));
  for (ui::Element* b : {cont, copy, back}) {
    const Rect r = BoxOf(b);
    EXPECT_NEAR(r.right - r.left, page.right - page.left, 1.f) << "full width";
    EXPECT_GE(r.bottom - r.top, 43.9f);
  }
  EXPECT_NEAR(BoxOf(copy).top - BoxOf(cont).bottom, 12.f, 1.f);
  EXPECT_NEAR(BoxOf(back).top - BoxOf(copy).bottom, 12.f, 1.f);
  back->Click();
  Settle();
  EXPECT_EQ(cancels_, 1) << "Back is the old Back action";
}

TEST_F(PinGatePageTest, TheForkConfirmCancelIsTheNeutralFill) {
  controller_.ShowIdentityFork(IdentityForkMode::Leftover);
  Settle();
  controller_.OnIdentityNew();
  Settle();
  ASSERT_TRUE(host_.State().pin_gate.fork_confirm);
  bool found = false;
  for (ui::Element* b : All("btn")) {
    if (std::string(b->GetInnerRML().c_str()) == Tr("common.cancel") && b->GetParentNode() &&
        Has(b->GetParentNode(), "shell-pin-gate-chooser") && Has(b, "btn-neutral")) {
      found = true;
      EXPECT_FALSE(Has(b, "btn-ghost"));
    }
  }
  EXPECT_TRUE(found);
}

TEST_F(PinGatePageTest, CantScanUseTextCopiesAtOnceWithOnePillAndHasNoCopyButton) {
  PinGateState& gate = host_.State().pin_gate;
  gate.active = true;
  gate.link_paste_mode = true;
  gate.link_offer_text = "pp-offer-text";
  gate.link_offer_qr = "<rect/>";
  gate.link_offer_code = "0427";
  host_.SyncLayout();
  Settle();
  EXPECT_TRUE(All("shell-pin-gate-copy").empty()) << "no separate Copy as text button";
  ui::Element* use_text = nullptr;
  for (ui::Element* e : All("shell-pin-gate-link")) {
    if (std::string(e->GetInnerRML().c_str()) == Tr("pin.link_use_text")) {
      use_text = e;
    }
  }
  ASSERT_NE(use_text, nullptr);
  EXPECT_TRUE(host_.State().toasts.empty());
  use_text->Click();
  Settle();
  EXPECT_EQ(system_.clipboard, "pp-offer-text") << "the copy port ran";
  ASSERT_EQ(host_.State().toasts.size(), 1u) << "one pill";
  EXPECT_EQ(std::string(host_.State().toasts.front().message.c_str()), Tr("pin.link_offer_copied"));
  system_.clipboard.clear();
  use_text->Click();
  Settle();
  EXPECT_EQ(system_.clipboard, "pp-offer-text") << "a second tap copies again";
}

} // namespace
} // namespace pbr
