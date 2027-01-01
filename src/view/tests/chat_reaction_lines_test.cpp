// Reactions hung on a bubble, on the real stylesheets and the emoji font: lines filled by width (six chips without
// counts, fewer with), going down from the bubble's bottom edge 34dp apart, the row keeping room below for each, and
// ours ending clear of the bubble's time so a short bubble's row grows to its left; on a 360dp screen, all of it
// stays on the screen.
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

/** `n` chips of different emoji, each of `count` reactions (a count shows for more than one). */
std::vector<TranscriptReactionChip> Chips(const size_t n, const size_t count = 1) {
  static const char* const kEmoji[] = {"\xF0\x9F\x91\x8D", "\xE2\x9D\xA4\xEF\xB8\x8F", "\xF0\x9F\x98\x82",
                                       "\xF0\x9F\x98\xAE", "\xF0\x9F\x98\xA2",         "\xF0\x9F\x99\x8F",
                                       "\xF0\x9F\x8E\x89", "\xF0\x9F\x94\xA5"};
  std::vector<TranscriptReactionChip> chips;
  for (size_t i = 0; i < n; ++i) {
    chips.push_back({kEmoji[i % std::size(kEmoji)], count, i == 0});
  }
  return chips;
}

constexpr float kScreenDp = 360.f;

size_t Count(const std::string& text, const std::string& needle) {
  size_t n = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
    ++n;
  }
  return n;
}

/** A message row as chat.rml draws it (its row classes, and its room for lines after the first), holding a bubble
 *  dressed with `chips`. */
std::string Row(const std::string& id, const bool ours, const std::string& text,
                const std::vector<TranscriptReactionChip>& chips) {
  std::string content = "<div class=\"bubble " + std::string(ours ? "bubble-user" : "bubble-assistant") + "\" id=\"" +
                        id + "-bubble\"><p class=\"bubble-text\">" + text + "</p><div class=\"bubble-time\" id=\"" +
                        id + "-time\">18:32</div></div>";
  TranscriptRowDress dress;
  dress.message_id = id;
  dress.reactions = chips;
  const size_t lines = DressTranscriptRow(content, dress);
  const std::string classes =
      std::string("message-row ") + (ours ? "message-row-user" : "message-row-peer") + " message-row-has-reactions";
  const std::string room = lines > 1
                               ? "<div class=\"chat-reaction-room\" id=\"" + id +
                                     "-room\" style=\"height: " + std::to_string((lines - 1) * 34) + "dp;\"></div>"
                               : "";
  return "<div class=\"" + classes + "\" id=\"" + id +
         "\"><div class=\"chat-row-body\"><div class=\"chat-row-content\">" + content + "</div></div>" + room +
         "</div>";
}

TEST(ChatReactionLinesTest, LinesAreFilledByWidth) {
  EXPECT_EQ(ReactionLineCount(Chips(0)), 0u);
  // Without counts, six to a line.
  EXPECT_EQ(ReactionLineCount(Chips(1)), 1u);
  EXPECT_EQ(ReactionLineCount(Chips(6)), 1u);
  EXPECT_EQ(ReactionLineCount(Chips(7)), 2u);
  EXPECT_EQ(ReactionLineCount(Chips(13)), 3u);
  EXPECT_EQ(ReactionLineCount(Chips(60)), 10u) << "as many lines as they need, none wider";
  // With a one- or two-digit count, four; with three digits, three.
  EXPECT_EQ(ReactionLineCount(Chips(4, 3)), 1u);
  EXPECT_EQ(ReactionLineCount(Chips(5, 3)), 2u);
  EXPECT_EQ(ReactionLineCount(Chips(4, 12)), 1u);
  EXPECT_EQ(ReactionLineCount(Chips(5, 12)), 2u);
  EXPECT_EQ(ReactionLineCount(Chips(3, 120)), 1u);
  EXPECT_EQ(ReactionLineCount(Chips(4, 120)), 2u);
}

TEST(ChatReactionLinesTest, TheChipsOnABubbleGoInLines) {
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
    ASSERT_TRUE(ui::LoadFontFace(AssetPath("fonts/NotoColorEmoji.ttf"), /*fallback_face=*/true));
    context = ui::CreateContext("chat-reaction-lines-test", {static_cast<int>(kScreenDp), 844});
    ASSERT_NE(context, nullptr);
    const std::string rml = "<rml><head><style>" + ReadAll(AssetPath("themes/components.rcss")) +
                            ReadAll(AssetPath("themes/colors-light.rcss")) +
                            "</style></head><body style=\"font-family: Inter; font-size: 15dp; width: 360dp;\">"
                            "<div class=\"shell-chat-overlay\" style=\"width: 360dp;\">" +
                            Row("few", false, "Still on for Saturday?", Chips(2)) +
                            Row("many", false, "We meet at the trailhead at 7:30.", Chips(7)) +
                            Row("ours", true, "Ok!", Chips(6)) +
                            Row("counted", false, "Who is bringing the map?", Chips(8, 12)) +
                            Row("ours-counted", true, "Me", Chips(8, 12)) + "</div></body></rml>";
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
  ui::Element* room = Get("many-room");
  ASSERT_NE(room, nullptr);
  EXPECT_NEAR(room->GetBox().GetSize(ui::BoxArea::Border).y, 34.f, 0.5f) << "a line's room after the first";
  for (const char* id : {"few", "many", "counted"}) {
    ui::Element* row = Get(id);
    ASSERT_NE(row, nullptr);
    EXPECT_NEAR(row->GetBox().GetEdge(ui::BoxArea::Padding, ui::BoxEdge::Bottom), 18.f, 0.5f) << id;
    // The last line's pills (5dp into its hit box) end above the row's end, clear of the next message.
    const std::vector<ui::Element*> lines = All(row, ".chat-reaction-line");
    ASSERT_FALSE(lines.empty()) << id;
    EXPECT_LE(Bottom(lines.back()) - 5.f, Bottom(row) + 0.5f) << id;
  }
}

TEST_F(ChatReactionLinesLayoutTest, OursHangFromTheBubblesRightAndStayOnTheScreen) {
  for (const char* id : {"ours", "ours-counted"}) {
    ui::Element* bubble = Get(std::string(id) + "-bubble");
    ASSERT_NE(bubble, nullptr);
    const std::vector<ui::Element*> lines = All(bubble, ".chat-reaction-line");
    ASSERT_FALSE(lines.empty()) << id;
    for (ui::Element* line : lines) {
      const std::vector<ui::Element*> chips = All(line, ".chat-reaction-chip");
      ASSERT_FALSE(chips.empty()) << id;
      EXPECT_NEAR(Right(chips.back()), Right(bubble) - 76.f, 0.5f) << id << ": the line ends clear of the time";
      EXPECT_LT(Left(chips.front()), Left(bubble)) << id << ": a short bubble's line grows to its left";
    }
  }
}

// Each line, with an emoji and a two-digit count on every chip, stays within six chips without counts and on a 360dp
// screen, ours and received.
TEST_F(ChatReactionLinesLayoutTest, EveryLineStaysOnANarrowScreen) {
  ASSERT_EQ(All(Get("counted-bubble"), ".chat-reaction-line").size(), 2u);
  float six_plain = 0.f;
  for (ui::Element* chip : All(Get("ours-bubble"), ".chat-reaction-chip")) {
    six_plain += chip->GetBox().GetSize(ui::BoxArea::Margin).x;
  }
  for (const char* id : {"few", "many", "ours", "counted", "ours-counted"}) {
    for (ui::Element* line : All(Get(std::string(id) + "-bubble"), ".chat-reaction-line")) {
      const std::vector<ui::Element*> chips = All(line, ".chat-reaction-chip");
      ASSERT_FALSE(chips.empty()) << id;
      EXPECT_LE(Right(chips.back()) - Left(chips.front()), six_plain + 0.5f) << id;
      EXPECT_GE(Left(chips.front()), 0.f) << id;
      EXPECT_LE(Right(chips.back()), kScreenDp) << id;
    }
  }
}

TEST_F(ChatReactionLinesLayoutTest, ABubblesTimeStaysClearOfThePillsOnEitherSide) {
  for (const char* id : {"few", "many", "ours", "counted", "ours-counted"}) {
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
