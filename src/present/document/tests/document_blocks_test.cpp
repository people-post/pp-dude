// How a document page reads a file (DocumentBlocks): the format by the file's name, plain text as paragraphs with their
// line breaks, and Markdown simply (headings, paragraphs, items, quotes, code, tables, rules; inline marks taken off).
#include "present/document/DocumentBlocks.h"

#include <gtest/gtest.h>

#include <string>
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

} // namespace
} // namespace pp::dude::present
