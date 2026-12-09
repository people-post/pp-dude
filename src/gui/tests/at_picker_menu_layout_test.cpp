// The composer's "@" picker as the real ContextMenuHost lays it out (float card on the wide layout, the small sheet on
// a phone-width window): the three @ai rows with their detail lines and "@everyone", in English and Chinese. No row's
// text may leave the card, the "@everyone" row is one line, and a detail takes at most two lines.
#include "lib/ui/ContextMenuHost.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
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

std::string Path(const char* relative) {
  return std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative;
}

std::string Asset(const char* relative) {
  std::ifstream in(Path(relative), std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

struct Row {
  std::string label;
  std::string detail;
};

std::vector<Row> RowsFor(const bool zh) {
  if (zh) {
    return {{"@ai", "回答只有你能看到"},
            {"@ai+", "回答会发到聊天里"},
            {"@ai++", "问题和回答都会发到聊天里"},
            {"@所有人（所有成员）", ""},
            {"一个非常非常长的成员显示名字用来检查省略号不会跑出卡片之外的情况", ""}};
  }
  return {{"@ai", "Only you see the answer"},
          {"@ai+", "The answer is sent to the chat"},
          {"@ai++", "Your question and the answer are sent to the chat"},
          {"@everyone \xE2\x80\x94 all members", ""},
          {"A member with a really very long display name that must be cut inside the card", ""}};
}

struct Case {
  int width;
  bool zh;
};

class AtPickerMenuLayoutTest : public testing::TestWithParam<Case> {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    ASSERT_TRUE(ui::LoadFontFace(Path("fonts/LatoLatin-Regular.ttf")));
    ASSERT_TRUE(ui::LoadFontFace(Path("fonts/Inter-Regular.ttf"), /*fallback_face=*/true));
    // A CJK face for the Chinese rows when the assets carry one (the fallback chain otherwise draws boxes of the same
    // width, which still measures).
    context_ = ui::CreateContext("at-picker-menu-test", {GetParam().width, 800});
    ASSERT_NE(context_, nullptr);
    const std::string rml =
        "<rml><head><style>" + Asset("themes/foundation.rcss") + Asset("themes/base.rcss") + Asset("themes/components.rcss") +
        Asset("themes/wide.rcss") + Asset("themes/colors-light.rcss") +
        ".context-menu-layer { position: absolute; left: 0; top: 0; right: auto; bottom: auto; width: " +
        std::to_string(GetParam().width) +
        "px; height: 800px; }" // the window-sized containing block the app's fixed layer has
        "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
        "<div class=\"shell-body" +
        std::string(GetParam().width >= 768 ? " shell-body--wide" : "") + "\" style=\"width: " +
        std::to_string(GetParam().width) + "px; height: 800px;\"><input id=\"draft-input\" style=\"width: 300px;\"/>"
        "</div></body></rml>";
    document_ = context_->LoadDocumentFromMemory(rml);
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    ContextMenuHost::Instance().Install(context_);
    ContextMenuHost::Instance().SetCompactLayout(GetParam().width < 768);
  }

  void TearDown() override {
    ContextMenuHost::Instance().Dismiss();
    ContextMenuHost::Instance().SetCompactLayout(false);
    ContextMenuHost::Instance().Install(nullptr);
    if (context_) {
      ui::RemoveContext("at-picker-menu-test");
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  NullRender renderer_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
};

float Right(ui::Element* element) {
  return element->GetAbsoluteOffset(ui::BoxArea::Border).x + element->GetBox().GetSize(ui::BoxArea::Border).x;
}

float Height(ui::Element* element) {
  return element->GetBox().GetSize(ui::BoxArea::Border).y;
}

TEST_P(AtPickerMenuLayoutTest, EveryRowsTextStaysInsideTheCard) {
  std::vector<ContextMenuAction> actions;
  for (const Row& row : RowsFor(GetParam().zh)) {
    ContextMenuAction action;
    action.id = "row";
    action.label = row.label;
    action.detail = row.detail;
    action.run = [] {};
    action.icon = "";
    actions.push_back(std::move(action));
  }
  // The composer's own left edge, as the picker anchors it (at the draft input, a little above it).
  ContextMenuHost::Instance().ShowActionsAbove({GetParam().width >= 768 ? 384 : 16, 700}, std::move(actions), {},
                                               "Mention", /*min_width_dp=*/280);
  context_->Update();
  context_->Update();

  ui::Element* card = document_->GetElementById("context-menu-panel");
  if (!card) {
    card = document_->GetElementById("context-menu-sheet-list");
  }
  ASSERT_NE(card, nullptr) << "the menu's card";
  const float card_right = Right(card);
  EXPECT_LE(card_right, static_cast<float>(GetParam().width) + 0.5f) << "the card is inside the window";

  ui::ElementList labels;
  document_->GetElementsByClassName(labels, "context-menu-item-label");
  ui::ElementList details;
  document_->GetElementsByClassName(details, "context-menu-item-detail");
  ASSERT_EQ(labels.size(), 5u);
  ASSERT_EQ(details.size(), 3u);
  const bool float_card = GetParam().width >= 768; // the phone's sheet has its own row styles (it wraps a long name)
  const std::vector<Row> rows = RowsFor(GetParam().zh);
  const std::string long_name = rows[4].label;
  ui::Element* everyone = nullptr;
  ui::Element* long_label = nullptr;
  for (ui::Element* label : labels) {
    EXPECT_LE(Right(label), card_right + 0.5f) << "a label stays inside the card: " << label->GetInnerRML().c_str();
    const std::string text = label->GetInnerRML().c_str();
    if (text == long_name) {
      long_label = label;
    } else {
      if (text == rows[3].label) {
        everyone = label;
      }
      EXPECT_LE(label->GetScrollWidth(), label->GetClientWidth() + 0.5f)
          << "its text fits on one line: " << text;
    }
  }
  ASSERT_NE(everyone, nullptr);
  ASSERT_NE(long_label, nullptr);
  if (float_card) {
    // The long member name is cut inside the card: clipped by its box with an ellipsis, not running on past the edge.
    EXPECT_EQ(long_label->GetComputedValues().overflow_x(), ui::Style::Overflow::Hidden);
    EXPECT_EQ(long_label->GetComputedValues().text_overflow(), ui::Style::TextOverflow::Ellipsis);
  }
  for (ui::Element* detail : details) {
    EXPECT_LE(Right(detail), card_right + 0.5f) << "a detail stays inside the card";
    EXPECT_LE(Height(detail), 2.f * detail->GetLineHeight() + 1.f) << "a detail takes at most two lines";
  }
  // "@everyone — all members" (its Chinese text) is one line.
  EXPECT_LE(Height(everyone), 1.5f * everyone->GetLineHeight()) << "the everyone row is one line";
}

INSTANTIATE_TEST_SUITE_P(Widths, AtPickerMenuLayoutTest,
                         testing::Values(Case{390, false}, Case{390, true}, Case{1280, false}, Case{1280, true}));

} // namespace
} // namespace pbr
