// A long text message folds behind "Show more" (view/chat/TextFold.h): where its text is cut, and the bubble's markup.
// The text is a peer's: the cut never splits a character, an emoji sequence, a letter and its accent, or a link.
#include "view/chat/TextFold.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::view {
namespace {

const std::string kFamily =
    "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7"; // 👨‍👩‍👧
const std::string kHan = "\xE4\xBD\xA0";                                        // 你
const std::string kAcute = "e\xCC\x81";                                         // e and a combining acute accent

// `n` lines "line 1" … "line n".
std::string Lines(const int n) {
  std::string text;
  for (int i = 1; i <= n; ++i) {
    text += (i > 1 ? "\n" : "") + std::string("line ") + std::to_string(i);
  }
  return text;
}

std::string Repeat(const std::string& part, const size_t times) {
  std::string out;
  for (size_t i = 0; i < times; ++i) {
    out += part;
  }
  return out;
}

TranscriptTextMark Link(const size_t begin, const size_t end) {
  TranscriptTextMark mark;
  mark.begin = begin;
  mark.end = end;
  return mark;
}

TEST(TextFoldTest, TwelveLinesStayWholeThirteenFoldAfterTheEighth) {
  EXPECT_FALSE(TextFoldCut("", {}));
  EXPECT_FALSE(TextFoldCut("hello", {}));
  EXPECT_FALSE(TextFoldCut(Lines(12), {}));
  const std::string text = Lines(13);
  const auto cut = TextFoldCut(text, {});
  ASSERT_TRUE(cut);
  EXPECT_EQ(text.substr(0, *cut), Lines(8));
}

TEST(TextFoldTest, OneLongParagraphIsCutAtAWordEnd) {
  const std::string text = Repeat("word ", 200); // 1,000 columns: 17 lines of 60
  const auto cut = TextFoldCut(text, {});
  ASSERT_TRUE(cut);
  EXPECT_EQ(text[*cut], ' ');
  EXPECT_NE(text[*cut - 1], ' ');
  EXPECT_LE(*cut, kFoldKeepLines * kFoldLineColumns);
  EXPECT_GT(*cut, (kFoldKeepLines - 2) * kFoldLineColumns);
}

TEST(TextFoldTest, ChineseCountsTwoColumnsAndIsCutAtACharacter) {
  // 30 characters a line: 12 lines are 360 characters.
  EXPECT_FALSE(TextFoldCut(Repeat(kHan, 360), {}));
  const std::string text = Repeat(kHan, 361);
  const auto cut = TextFoldCut(text, {});
  ASSERT_TRUE(cut);
  EXPECT_EQ(*cut, 8 * 30 * kHan.size());
}

TEST(TextFoldTest, NeverInsideAnEmojiSequenceOrALetterWithItsAccent) {
  for (const std::string& unit : {kFamily, kAcute}) {
    // The sequence lands on every column around the eighth line's end.
    for (size_t lead = 470; lead <= 485; ++lead) {
      const std::string text = std::string(lead, 'x') + Repeat(unit, 300);
      const auto cut = TextFoldCut(text, {});
      ASSERT_TRUE(cut) << lead;
      if (*cut > lead) {
        EXPECT_EQ((*cut - lead) % unit.size(), 0u) << "cut inside a character at lead " << lead;
      }
    }
  }
}

TEST(TextFoldTest, NeverInsideALinkOrMention) {
  const std::string text = Repeat("word ", 200);
  const size_t plain = *TextFoldCut(text, {});
  // A link over the plain cut: the cut moves to its start (and off the space before it).
  const auto before = TextFoldCut(text, {Link(plain - 9, plain + 20)});
  ASSERT_TRUE(before);
  EXPECT_EQ(*before, plain - 10);
  // A link the text starts with, longer than the kept part: the cut moves to its end.
  const auto after = TextFoldCut(text, {Link(0, 699)});
  ASSERT_TRUE(after);
  EXPECT_EQ(*after, 699u);
  // One link to the end: drawn whole.
  EXPECT_FALSE(TextFoldCut(text, {Link(0, text.size())}));
}

TEST(TextFoldTest, TheLongestMessageIsCutEarlyAndBlankLinesStillFold) {
  const std::string longest = Repeat("abcdefgh ", 49152 / 9);
  const auto cut = TextFoldCut(longest, {});
  ASSERT_TRUE(cut);
  EXPECT_LE(*cut, kFoldKeepLines * kFoldLineColumns);
  const std::string blank = std::string(200, '\n') + "hi";
  const auto blank_cut = TextFoldCut(blank, {});
  ASSERT_TRUE(blank_cut);
  EXPECT_GT(*blank_cut, 0u);
  EXPECT_LE(*blank_cut, kFoldKeepLines);
}

TEST(TextFoldTest, BytesThatAreNotUtf8CountAsCharacters) {
  const std::string text = Repeat(std::string("\xFF\xC3", 2), 400) + "end";
  const auto cut = TextFoldCut(text, {});
  ASSERT_TRUE(cut);
  EXPECT_LT(*cut, text.size());
}

TranscriptTextBubble Long(const bool folds, const bool expanded) {
  TranscriptTextBubble bubble;
  bubble.message_id = "m1";
  bubble.id_arg = "m1";
  bubble.text = Lines(13);
  bubble.folds = folds;
  bubble.expanded = expanded;
  return bubble;
}

bool Has(const std::string& rml, const std::string& part) {
  return rml.find(part) != std::string::npos;
}

TEST(TextFoldTest, AFoldedBubbleShowsItsStartAndShowMore) {
  const std::string rml = TranscriptBodyRml(Long(true, false));
  EXPECT_TRUE(Has(rml, "line 8\xE2\x80\xA6</p>")) << rml;
  EXPECT_FALSE(Has(rml, "line 9")) << rml;
  EXPECT_TRUE(Has(rml, "<button class=\"bubble-fold\" type=\"button\" data-event-click=\"toggle_fold('m1')\">")) << rml;
}

TEST(TextFoldTest, ShownWholeItHasShowLessAndWithoutTheActionItDoesNotFold) {
  const std::string open = TranscriptBodyRml(Long(true, true));
  EXPECT_TRUE(Has(open, "line 13</p>")) << open;
  EXPECT_TRUE(Has(open, "toggle_fold('m1')")) << open;
  const std::string whole = TranscriptBodyRml(Long(false, false));
  EXPECT_TRUE(Has(whole, "line 13</p>")) << whole;
  EXPECT_FALSE(Has(whole, "bubble-fold")) << whole;
}

TEST(TextFoldTest, OnlyTheLinksBeforeTheCutAreDrawnWithTheirIndexes) {
  TranscriptTextBubble bubble = Long(true, false);
  TranscriptTextMark first = Link(0, 4); // "line"
  first.index = 0;
  first.shown = "line";
  TranscriptTextMark late = Link(bubble.text.size() - 7, bubble.text.size()); // "line 13"
  late.index = 1;
  late.shown = "line 13";
  bubble.marks = {first, late};
  const std::string rml = TranscriptBodyRml(bubble);
  EXPECT_TRUE(Has(rml, "open_message_link('m1', 0)")) << rml;
  EXPECT_FALSE(Has(rml, "open_message_link('m1', 1)")) << rml;
}

} // namespace
} // namespace pp::dude::view
