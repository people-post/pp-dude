// Reactions hung on a bubble, on the real stylesheets: six chips to a line, the lines going down from the bubble's
// bottom edge 34dp apart, the row keeping room below for each, and ours ending clear of the bubble's time so a short
// bubble's row grows to its left and stays on the screen.
#include "view/chat/TranscriptMarkup.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {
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

std::vector<TranscriptReactionChip> Chips(const size_t n) {
  std::vector<TranscriptReactionChip> chips;
  for (size_t i = 0; i < n; ++i) {
    chips.push_back({"x", i % 2 == 0 ? size_t{2} : size_t{1}, i == 0});
  }
  return chips;
}

size_t Count(const std::string& text, const std::string& needle) {
  size_t n = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
    ++n;
  }
  return n;
}

/** A message row as chat.rml draws it (its row classes), holding a bubble dressed with `chips` reactions. */
std::string Row(const std::string& id, const bool ours, const std::string& text, const size_t chips) {
  std::string content = "<div class=\"bubble " + std::string(ours ? "bubble-user" : "bubble-assistant") + "\" id=\"" +
                        id + "-bubble\"><p class=\"bubble-text\">" + text + "</p><div class=\"bubble-time\" id=\"" +
                        id + "-time\">18:32</div></div>";
  TranscriptRowDress dress;
  dress.message_id = id;
  dress.reactions = Chips(chips);
  DressTranscriptRow(content, dress);
  const size_t lines = ReactionLineCount(chips);
  std::string classes =
      std::string("message-row ") + (ours ? "message-row-user" : "message-row-peer") + " message-row-has-reactions";
  if (lines >= 2) {
    classes += " message-row-reactions-" + std::to_string(std::min<size_t>(lines, 4));
  }
  return "<div class=\"" + classes + "\" id=\"" + id +
         "\"><div class=\"chat-row-body\"><div class=\"chat-row-content\">" + content + "</div></div></div>";
}

TEST(ChatReactionLinesTest, SixChipsToALineAndAtMostFourLines) {
  EXPECT_EQ(ReactionLineCount(0), 0u);
  EXPECT_EQ(ReactionLineCount(1), 1u);
  EXPECT_EQ(ReactionLineCount(6), 1u);
  EXPECT_EQ(ReactionLineCount(7), 2u);
  EXPECT_EQ(ReactionLineCount(12), 2u);
  EXPECT_EQ(ReactionLineCount(13), 3u);
  EXPECT_EQ(ReactionLineCount(24), 4u);
  EXPECT_EQ(ReactionLineCount(25), 4u) << "more on each line, not a fifth";
  EXPECT_EQ(ReactionLineCount(60), 4u);
}

TEST(ChatReactionLinesTest, TheChipsOnABubbleGoInLinesOfSix) {
  std::string content = "<div class=\"bubble bubble-assistant\"><p>hi</p></div>";
  TranscriptRowDress dress;
  dress.message_id = "m1";
  dress.reactions = Chips(7);
  EXPECT_EQ(DressTranscriptRow(content, dress), 2u);
  EXPECT_EQ(Count(content, "<div class=\"chat-reaction-line\">"), 2u) << content;
  const size_t second = content.find("<div class=\"chat-reaction-line\">", content.find("chat-reaction-line") + 1);
  EXPECT_EQ(Count(content.substr(0, second), "<button class=\"chat-reaction-chip"), 6u) << content;
  EXPECT_EQ(Count(content.substr(second), "<button class=\"chat-reaction-chip"), 1u) << content;
}

TEST(ChatReactionLinesTest, AChatWithoutABubbleKeepsOneWrappingRow) {
  std::string content = "<p class=\"chat-system-line\">x</p>";
  TranscriptRowDress dress;
  dress.message_id = "m1";
  dress.reactions = Chips(7);
  EXPECT_EQ(DressTranscriptRow(content, dress), 0u) << "they wrap in the row: no room below for lines";
  EXPECT_EQ(content.find("chat-reaction-line"), std::string::npos) << content;
  EXPECT_NE(content.find("<div class=\"chat-reaction-row\" menu-anchor-end=\"\">"), std::string::npos) << content;
}

class ChatReactionLinesLayoutTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/Inter-Regular.ttf"), /*fallback_face=*/true));
    context = ui::CreateContext("chat-reaction-lines-test", {390, 844});
    ASSERT_NE(context, nullptr);
    const std::string rml = "<rml><head><style>" + ReadAll(AssetPath("themes/components.rcss")) +
                            ReadAll(AssetPath("themes/colors-light.rcss")) +
                            "</style></head><body style=\"font-family: Inter; font-size: 15dp; width: 390dp;\">"
                            "<div class=\"shell-chat-overlay\" style=\"width: 390dp;\">" +
                            Row("few", false, "Still on for Saturday?", 2) +
                            Row("many", false, "We meet at the trailhead at 7:30.", 7) + Row("ours", true, "Ok!", 6) +
                            "</div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
    context->Update();
  }
  void TearDown() override {
    if (context) {
      ui::RemoveContext("chat-reaction-lines-test");
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  ui::Element* Get(const std::string& id) {
    ui::Element* element = document->GetElementById(id);
    EXPECT_NE(element, nullptr) << id;
    return element;
  }
  std::vector<ui::Element*> All(ui::Element* root, const std::string& selector) {
    ui::ElementList list;
    root->QuerySelectorAll(list, selector);
    return {list.begin(), list.end()};
  }
  static float Top(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border).y; }
  static float Bottom(ui::Element* e) { return Top(e) + e->GetBox().GetSize(ui::BoxArea::Border).y; }
  static float Left(ui::Element* e) { return e->GetAbsoluteOffset(ui::BoxArea::Border).x; }
  static float Right(ui::Element* e) { return Left(e) + e->GetBox().GetSize(ui::BoxArea::Border).x; }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
};

TEST_F(ChatReactionLinesLayoutTest, TheFirstLineSitsOnTheBubblesEdgeAndTheNextGoesDown34dp) {
  ui::Element* bubble = Get("many-bubble");
  ASSERT_NE(bubble, nullptr);
  const std::vector<ui::Element*> lines = All(bubble, ".chat-reaction-line");
  ASSERT_EQ(lines.size(), 2u);
  // A line is the chips' 40dp hit boxes, its 30dp pills centred: the first one's centre is the bubble's bottom.
  EXPECT_NEAR(Top(lines[0]) + 20.f, Bottom(bubble), 0.5f);
  EXPECT_NEAR(Top(lines[1]) - Top(lines[0]), 34.f, 0.5f);
  // The received row starts 10dp into the bubble.
  EXPECT_NEAR(Left(All(lines[0], ".chat-reaction-chip").front()), Left(bubble) + 10.f, 0.5f);
}

TEST_F(ChatReactionLinesLayoutTest, EachRowKeepsRoomBelowForItsLines) {
  for (const auto& [id, room] : {std::pair<const char*, float>{"few", 18.f}, {"many", 52.f}}) {
    ui::Element* row = Get(id);
    ASSERT_NE(row, nullptr);
    EXPECT_NEAR(row->GetBox().GetEdge(ui::BoxArea::Padding, ui::BoxEdge::Bottom), room, 0.5f) << id;
    // The last line's pills (5dp into its hit box) end above the row's end, clear of the next message.
    const std::vector<ui::Element*> lines = All(row, ".chat-reaction-line");
    ASSERT_FALSE(lines.empty()) << id;
    EXPECT_LE(Bottom(lines.back()) - 5.f, Bottom(row) + 0.5f) << id;
  }
}

TEST_F(ChatReactionLinesLayoutTest, OursHangFromTheBubblesRightAndStayOnTheScreen) {
  ui::Element* bubble = Get("ours-bubble");
  ASSERT_NE(bubble, nullptr);
  const std::vector<ui::Element*> chips = All(bubble, ".chat-reaction-chip");
  ASSERT_EQ(chips.size(), 6u);
  EXPECT_NEAR(Right(chips.back()), Right(bubble) - 76.f, 0.5f) << "the row ends clear of the bubble's time";
  for (ui::Element* chip : chips) {
    EXPECT_GE(Left(chip), 0.f);
    EXPECT_LE(Right(chip), 390.f);
  }
  EXPECT_LT(Left(chips.front()), Left(bubble)) << "a short bubble's row grows to its left";
}

TEST_F(ChatReactionLinesLayoutTest, ABubblesTimeStaysClearOfThePillsOnEitherSide) {
  for (const char* id : {"few", "many", "ours"}) {
    ui::Element* time = Get(std::string(id) + "-time");
    ui::Element* bubble = Get(std::string(id) + "-bubble");
    ASSERT_NE(time, nullptr);
    ASSERT_NE(bubble, nullptr);
    for (ui::Element* pill : All(bubble, ".chat-reaction-pill")) {
      const bool beside = Right(pill) <= Left(time) + 0.5f || Left(pill) >= Right(time) - 0.5f;
      EXPECT_TRUE(beside || Top(pill) >= Bottom(time) - 0.5f) << id << ": a pill covers the time";
    }
  }
}

} // namespace
} // namespace pp::dude::view
