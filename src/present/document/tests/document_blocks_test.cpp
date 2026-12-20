// How a document page reads a file (DocumentBlocks): the format by the file's name, plain text as paragraphs with their
// line breaks, and Markdown simply (headings, paragraphs, items, quotes, code, tables, rules; inline marks taken off).
#include "present/document/DocumentBlocks.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

using Kind = DocumentBlock::Kind;
constexpr const char* kBullet = "\xE2\x80\xA2";

TEST(DocumentBlocksTest, TheFormatComesFromTheFilesExtension) {
  EXPECT_EQ(DocumentFormatOfName("README.md"), DocumentFormat::Markdown);
  EXPECT_EQ(DocumentFormatOfName("notes.MARKDOWN"), DocumentFormat::Markdown);
  EXPECT_EQ(DocumentFormatOfName("paper.PDF"), DocumentFormat::Pdf);
  EXPECT_EQ(DocumentFormatOfName("LICENSE"), DocumentFormat::Text);
  EXPECT_EQ(DocumentFormatOfName("log.txt"), DocumentFormat::Text);
  EXPECT_EQ(DocumentFormatOfName("archive.md.zip"), DocumentFormat::Text);
}

TEST(DocumentBlocksTest, PlainTextIsParagraphsThatKeepTheirLines) {
  const std::vector<DocumentBlock> expected = {
      {Kind::Lines, 0, "", "MIT License"},
      {Kind::Lines, 0, "", "Permission is hereby granted,\nfree of charge,"},
  };
  EXPECT_EQ(TextBlocks("\xEF\xBB\xBFMIT License\r\n\r\n\r\nPermission is hereby granted,  \r\nfree of charge,\r\n"),
            expected);
  EXPECT_TRUE(TextBlocks("  \n\n").empty());
}

TEST(DocumentBlocksTest, MarkdownReadsItsBlocks) {
  const char* text = R"(<!-- a marker line -->
# Title #

Some **bold** words and `code`
on two lines, with a [link](https://example.org) and ![a picture](p.png).

Second
======

## Section
- one
* two
  going on
3. three

> quoted
> words

---

```text
keep   this
  ### not a heading
```
| a | b |
|---|:-:|
| 1 | 2 |
#### Deep heading
)";
  const std::vector<DocumentBlock> expected = {
      {Kind::Heading, 1, "", "Title"},
      {Kind::Paragraph, 0, "", "Some bold words and code on two lines, with a link and a picture."},
      {Kind::Heading, 1, "", "Second"},
      {Kind::Heading, 2, "", "Section"},
      {Kind::Item, 0, kBullet, "one"},
      {Kind::Item, 0, kBullet, "two going on"},
      {Kind::Item, 0, "3.", "three"},
      {Kind::Quote, 0, "", "quoted words"},
      {Kind::Rule, 0, "", ""},
      {Kind::Code, 0, "", "keep   this\n  ### not a heading"},
      {Kind::Code, 0, "", "| a | b |\n| 1 | 2 |"},
      {Kind::Heading, 3, "", "Deep heading"},
  };
  EXPECT_EQ(MarkdownBlocks(text), expected);
}

TEST(DocumentBlocksTest, ACommentRunningOverLinesIsDropped) {
  const std::vector<DocumentBlock> expected = {
      {Kind::Paragraph, 0, "", "before"},
      {Kind::Paragraph, 0, "", "after"},
  };
  EXPECT_EQ(MarkdownBlocks("before\n\n<!-- one\ntwo\nthree -->\n\nafter\n"), expected);
  EXPECT_EQ(MarkdownBlocks("keep <!-- gone --> this\n"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "keep  this"}}));
}

TEST(DocumentBlocksTest, AnUnclosedFenceRunsToTheEnd) {
  EXPECT_EQ(MarkdownBlocks("```\nline one\n\nline two"),
            (std::vector<DocumentBlock>{{Kind::Code, 0, "", "line one\n\nline two"}}));
}

TEST(DocumentBlocksTest, EachFormatGoesToItsReader) {
  EXPECT_EQ(DocumentBlocksOf(DocumentFormat::Text, "# not a heading").front().kind, Kind::Lines);
  EXPECT_EQ(DocumentBlocksOf(DocumentFormat::Markdown, "# a heading").front().kind, Kind::Heading);
  EXPECT_TRUE(DocumentBlocksOf(DocumentFormat::Pdf, "# not a PDF").empty());
}

// One block is never a whole long document (the page draws a few blocks at a time): a long one is cut at a line
// break, else a space, else between characters; an item's later parts are paragraphs.
TEST(DocumentBlocksTest, ALongBlockIsCutIntoBlocksOfTheSameKind) {
  std::string lines;
  while (lines.size() < 3 * kDocumentBlockMaxBytes) {
    lines += "a line of text\n";
  }
  lines.pop_back();
  const std::vector<DocumentBlock> text = DocumentBlocksOf(DocumentFormat::Text, lines);
  ASSERT_GE(text.size(), 3u);
  std::string joined;
  for (const DocumentBlock& block : text) {
    EXPECT_EQ(block.kind, Kind::Lines);
    EXPECT_LE(block.text.size(), kDocumentBlockMaxBytes);
    EXPECT_EQ(block.text.substr(0, 1), "a") << "cut at a line break";
    joined += (joined.empty() ? "" : "\n") + block.text;
  }
  EXPECT_EQ(joined, lines) << "nothing lost but the breaks it was cut at";

  std::string word(kDocumentBlockMaxBytes + 10, 'x');
  word.replace(kDocumentBlockMaxBytes - 2, 3, "\xE2\x80\xA2"); // a character across the cut
  const std::vector<DocumentBlock> item = SplitLongBlocks({{Kind::Item, 0, kBullet, word}});
  ASSERT_EQ(item.size(), 2u);
  EXPECT_EQ(item[0].kind, Kind::Item);
  EXPECT_EQ(item[0].marker, kBullet);
  EXPECT_EQ(item[0].text.size(), kDocumentBlockMaxBytes - 2) << "not inside a character";
  EXPECT_EQ(item[1].kind, Kind::Paragraph);
  EXPECT_EQ(item[1].marker, "");
  EXPECT_EQ(item[0].text + item[1].text, word);

  // CJK with no space or line break: cut between characters, never inside one.
  std::string cjk;
  while (cjk.size() < kDocumentBlockMaxBytes + 100) {
    cjk += "\u6587\u5B57"; // 3 bytes each
  }
  cjk += "\u3002";
  const std::vector<DocumentBlock> chinese = SplitLongBlocks({{Kind::Paragraph, 0, "", cjk}});
  ASSERT_EQ(chinese.size(), 2u);
  EXPECT_EQ(chinese[0].text.size() % 3, 0u);
  EXPECT_LE(chinese[0].text.size(), kDocumentBlockMaxBytes);
  EXPECT_EQ(chinese[0].text + chinese[1].text, cjk);

  // A letter with its combining mark, and a family emoji joined by U+200D, across the cut: kept whole.
  const std::string accent = "e\u0301";                                    // 3 bytes
  const std::string family = "\U0001F469\u200D\U0001F469\u200D\U0001F467"; // 18 bytes
  const std::string thai = "\u0E19\u0E49\u0E33";                           // น้ำ: a letter and two marks, 9 bytes
  const std::string hindi = "\u0915\u094D\u0937\u093F";                    // क्षि: a conjunct and a vowel sign, 12 bytes
  const std::string flags = "\U0001F1EF\U0001F1F5\U0001F1EB\U0001F1F7";    // two flags, 16 bytes
  // Each starts where the cut would land inside it: on the mark, on the first joiner, on a mark, after the virama, inside
  // the second flag.
  for (const auto& [cluster, starts_before_limit] : {std::pair{accent, size_t{2}}, std::pair{family, size_t{6}},
                                                     std::pair{thai, size_t{3}}, std::pair{hindi, size_t{6}}}) {
    const std::string before(kDocumentBlockMaxBytes - starts_before_limit, 'y');
    const std::string long_line = before + cluster + std::string(20, 'z');
    const std::vector<DocumentBlock> parts = SplitLongBlocks({{Kind::Paragraph, 0, "", long_line}});
    ASSERT_EQ(parts.size(), 2u);
    EXPECT_EQ(parts[0].text, before);
    EXPECT_EQ(parts[1].text.substr(0, cluster.size()), cluster);
  }
  {
    // The cut lands between the second flag's two indicators: the first flag stays, the second goes whole.
    const std::string before(kDocumentBlockMaxBytes - 12, 'y');
    const std::vector<DocumentBlock> parts =
        SplitLongBlocks({{Kind::Paragraph, 0, "", before + flags + std::string(20, 'z')}});
    ASSERT_EQ(parts.size(), 2u);
    EXPECT_EQ(parts[0].text, before + flags.substr(0, 8));
    EXPECT_EQ(parts[1].text.substr(0, 8), flags.substr(8));
  }

  const std::vector<DocumentBlock> small = {{Kind::Heading, 1, "", "Title"}, {Kind::Rule, 0, "", ""}};
  EXPECT_EQ(SplitLongBlocks(small), small);
}

} // namespace
} // namespace pp::dude::present
