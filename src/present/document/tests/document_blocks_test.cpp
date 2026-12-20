// How a document page reads a file (DocumentBlocks): the format by the file's name, plain text as paragraphs with their
// line breaks, and Markdown simply (headings, paragraphs, items, quotes, code, tables, rules; inline marks taken off).
#include "present/document/DocumentBlocks.h"
#include "present/document/tests/DocumentBlockPrint.h"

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

DocumentBlock TableOf(std::string text, std::vector<std::vector<DocumentCell>> rows) {
  DocumentBlock block{Kind::Table, 0, "", std::move(text)};
  block.rows = std::move(rows);
  return block;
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
      {Kind::Paragraph,
       0,
       "",
       "Some bold words and code on two lines, with a link and a picture.",
       {{5, kDocumentBold}, {9, 0}, {20, kDocumentCode}, {24, 0}}},
      {Kind::Heading, 1, "", "Second"},
      {Kind::Heading, 2, "", "Section"},
      {Kind::Item, 0, kBullet, "one"},
      {Kind::Item, 0, kBullet, "two going on"},
      {Kind::Item, 0, "3.", "three"},
      {Kind::Quote, 0, "", "quoted words"},
      {Kind::Rule, 0, "", ""},
      {Kind::Code, 0, "", "keep   this\n  ### not a heading"},
      TableOf("a | b\n1 | 2", {{{"a", {}, true}, {"b", {}, true}}, {{"1"}, {"2"}}}),
      {Kind::Heading, 3, "", "Deep heading"},
  };
  EXPECT_EQ(MarkdownBlocks(text), expected);
}

// Markdown's inline marks (IR010): code, bold and italic with `*` or `_` (never `_` inside a word), three marks for
// both, over a line's end too; an emphasis never closed, an escaped mark and a lone backtick are their characters.
TEST(DocumentBlocksTest, MarkdownsBoldItalicAndCodeAreKept) {
  const auto one = [](const char* text) {
    const std::vector<DocumentBlock> blocks = MarkdownBlocks(text);
    return blocks.size() == 1 ? blocks[0] : DocumentBlock{};
  };
  EXPECT_EQ(one("a *it* __bo__ ***both*** _x_"), (DocumentBlock{Kind::Paragraph,
                                                                0,
                                                                "",
                                                                "a it bo both x",
                                                                {{2, kDocumentItalic},
                                                                 {4, 0},
                                                                 {5, kDocumentBold},
                                                                 {7, 0},
                                                                 {8, kDocumentBold | kDocumentItalic},
                                                                 {12, 0},
                                                                 {13, kDocumentItalic}}}));
  EXPECT_EQ(one("**bold\nover lines**"),
            (DocumentBlock{Kind::Paragraph, 0, "", "bold over lines", {{0, kDocumentBold}}}));
  EXPECT_EQ(one("snake_case_name and 2 * 3 * 4 and *open"),
            (DocumentBlock{Kind::Paragraph, 0, "", "snake_case_name and 2 * 3 * 4 and *open"}));
  EXPECT_EQ(one("\\*not\\* \\`x\\` a ` b"), (DocumentBlock{Kind::Paragraph, 0, "", "*not* `x` a ` b"}));
  EXPECT_EQ(one("``a `tick` b`` and `**not bold**` [*see* `x`](u)"), (DocumentBlock{Kind::Paragraph,
                                                                                    0,
                                                                                    "",
                                                                                    "a `tick` b and **not bold** see x",
                                                                                    {{0, kDocumentCode},
                                                                                     {10, 0},
                                                                                     {15, kDocumentCode},
                                                                                     {27, 0},
                                                                                     {28, kDocumentItalic},
                                                                                     {31, 0},
                                                                                     {32, kDocumentCode}}}));
  EXPECT_EQ(one("## A `code` title"),
            (DocumentBlock{Kind::Heading, 2, "", "A code title", {{2, kDocumentCode}, {6, 0}}}));
}

// A table needs its |---| row after the header; cells keep their marks and `\|` is a pipe in one; a table of too many
// cells, or with no |---| row, is its lines.
TEST(DocumentBlocksTest, AMarkdownTableKeepsItsCells) {
  EXPECT_EQ(MarkdownBlocks("| *a* | b \\| c |\n|:-|-:|\n| `1` |\n| 3 | 4 | 5 |\n"),
            (std::vector<DocumentBlock>{
                TableOf("a | b | c\n1\n3 | 4 | 5", {{{"a", {{0, kDocumentItalic}}, true}, {"b | c", {}, true}},
                                                    {{"1", {{0, kDocumentCode}}}},
                                                    {{"3"}, {"4"}, {"5"}}})}));
  EXPECT_EQ(MarkdownBlocks("| no | rule |\n| 1 | 2 |"),
            (std::vector<DocumentBlock>{{Kind::Code, 0, "", "| no | rule |\n| 1 | 2 |"}}));
  std::string huge = "| a | b |\n|---|---|\n";
  for (size_t row = 0; row < kDocumentMaxTableCells; ++row) {
    huge += "| 1 | 2 |\n";
  }
  const std::vector<DocumentBlock> blocks = MarkdownBlocks(huge);
  ASSERT_EQ(blocks.size(), 1u);
  EXPECT_EQ(blocks[0].kind, Kind::Code);
}

// The marks are read in time linear in the text, however it is made to search.
TEST(DocumentBlocksTest, MarkdownsMarksStayLinearOnHostileText) {
  for (const char* unit : {"[", "[a](", "`` ` ", "*a ", "_a* ", "![x]", "\\*", "**a __b "}) {
    std::string text;
    while (text.size() < 2'000'000) {
      text += unit;
    }
    const std::vector<DocumentBlock> blocks = SplitLongBlocks(MarkdownBlocks(text));
    ASSERT_FALSE(blocks.empty()) << unit;
  }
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

// A table of empty cells is no small block (each cell counts kDocumentCellBytes): it is cut between rows into tables
// of at most 256 cells, and a row of more cells than that alone is shown as text. From a page: 4096 cells, 37 KB.
TEST(DocumentBlocksTest, ATableOfEmptyCellsIsCutByItsCells) {
  DocumentBlock table{Kind::Table, 0, "", "x"};
  for (int row = 0; row < 64; ++row) {
    table.rows.emplace_back(64);
  }
  table.rows[0][0].text = "x";
  const std::vector<DocumentBlock> parts = SplitLongBlocks({table});
  ASSERT_EQ(parts.size(), 22u) << "three rows of 64 cells a part (a row: 64 x 32 bytes, its text and a line break)";
  size_t cells = 0;
  for (const DocumentBlock& part : parts) {
    EXPECT_EQ(part.kind, Kind::Table);
    EXPECT_LE(DocumentBlockBytes(part), kDocumentBlockMaxBytes);
    for (const std::vector<DocumentCell>& row : part.rows) {
      cells += row.size();
    }
  }
  EXPECT_EQ(cells, 4096u);

  DocumentBlock wide{Kind::Table, 0, "", "x"};
  wide.rows.emplace_back(300);
  wide.rows[0][0].text = "x";
  EXPECT_EQ(SplitLongBlocks({wide}), (std::vector<DocumentBlock>{{Kind::Code, 0, "", "x"}}))
      << "300 cells in a row: shown as its text";

  std::string page = "<table>";
  for (int row = 0; row < 64; ++row) {
    page += "<tr>";
    for (int cell = 0; cell < 64; ++cell) {
      page += "<td></td>";
    }
  }
  page += "</table><p>x</p>";
  for (const DocumentBlock& block : DocumentBlocksOf(DocumentFormat::Html, page)) {
    EXPECT_LE(DocumentBlockBytes(block), kDocumentBlockMaxBytes);
  }
}

// A style run starts where the style changes; one with no bytes is replaced; past kDocumentMaxStyleRuns the rest is
// plain. A part of a text gets the runs of its bytes, counted from its own start.
TEST(DocumentBlocksTest, StyleRunsStartWhereTheStyleChanges) {
  std::vector<DocumentStyleRun> runs;
  AppendStyleRun(runs, 0, 0);
  AppendStyleRun(runs, 2, kDocumentBold);
  AppendStyleRun(runs, 3, kDocumentBold);
  AppendStyleRun(runs, 5, kDocumentItalic);
  AppendStyleRun(runs, 5, kDocumentCode);
  AppendStyleRun(runs, 7, 0);
  EXPECT_EQ(runs, (std::vector<DocumentStyleRun>{{2, kDocumentBold}, {5, kDocumentCode}, {7, 0}}));
  AppendStyleRun(runs, 7, kDocumentCode);
  EXPECT_EQ(runs, (std::vector<DocumentStyleRun>{{2, kDocumentBold}, {5, kDocumentCode}}))
      << "back to the style before the run with no bytes: merged";

  EXPECT_EQ(StyleRunsIn(runs, 3, 6), (std::vector<DocumentStyleRun>{{0, kDocumentBold}, {2, kDocumentCode}}));
  EXPECT_EQ(StyleRunsIn(runs, 0, 2), (std::vector<DocumentStyleRun>{}));
  EXPECT_EQ(StyleRunsIn(runs, 5, 9), (std::vector<DocumentStyleRun>{{0, kDocumentCode}}));

  std::vector<DocumentStyleRun> many;
  for (uint32_t at = 0; at < 4 * kDocumentMaxStyleRuns; ++at) {
    AppendStyleRun(many, at, at % 2 == 0 ? kDocumentBold : 0);
  }
  ASSERT_EQ(many.size(), kDocumentMaxStyleRuns);
  EXPECT_EQ(many.back().style, 0) << "the rest plain";
  EXPECT_EQ(many.back().begin, kDocumentMaxStyleRuns - 1);
}

// A long styled text keeps its styles in its parts; a long table is cut between rows into tables (a row span stops at
// its part's end), and a row too long for a block alone is shown as text.
TEST(DocumentBlocksTest, ALongTableIsCutBetweenRowsAndStylesGoWithTheirText) {
  const std::string text = std::string(kDocumentBlockMaxBytes - 6, 'a') + " bold"; // cut at the space after it
  const auto bold_at = static_cast<uint32_t>(kDocumentBlockMaxBytes - 5);
  DocumentBlock styled{Kind::Paragraph, 0, "", text + " " + std::string(100, 'c')};
  styled.styles = {{bold_at, kDocumentBold}};
  const std::vector<DocumentBlock> parts = SplitLongBlocks({styled});
  ASSERT_EQ(parts.size(), 2u);
  EXPECT_TRUE(parts[0].text == text);
  EXPECT_EQ(parts[0].styles, (std::vector<DocumentStyleRun>{{bold_at, kDocumentBold}}));
  EXPECT_EQ(parts[1].styles, (std::vector<DocumentStyleRun>{{0, kDocumentBold}})) << "the bold goes on";

  DocumentBlock table{Kind::Table, 0, "", ""};
  const std::string cell(1000, 'x');
  for (int row = 0; row < 20; ++row) {
    table.rows.push_back({{cell, {}, false, 1, row == 6 ? 5 : 1}, {"b"}});
  }
  table.rows.push_back({{std::string(kDocumentBlockMaxBytes + 10, 'w')}});
  table.rows.push_back({{"last"}});
  for (const std::vector<DocumentCell>& row : table.rows) {
    table.text += (table.text.empty() ? "" : "\n") + row[0].text + (row.size() > 1 ? " | b" : "");
  }
  const std::vector<DocumentBlock> cut = SplitLongBlocks({table});
  ASSERT_EQ(cut.size(), 6u);
  size_t rows = 0;
  for (size_t k : {0u, 1u, 2u}) {
    EXPECT_EQ(cut[k].kind, Kind::Table);
    EXPECT_LE(cut[k].text.size(), kDocumentBlockMaxBytes);
    EXPECT_EQ(cut[k].text.substr(0, 3), "xxx");
    rows += cut[k].rows.size();
  }
  EXPECT_EQ(rows, 20u);
  ASSERT_EQ(cut[0].rows.size(), 7u) << "a row: its 1004 bytes of text, a line break and two cells of 32";
  EXPECT_EQ(cut[0].rows[6][0].rowspan, 1) << "the last row of 7: its span of 5 stops at the part's end";
  EXPECT_EQ(cut[3].kind, Kind::Code) << "the row too long alone, as text";
  EXPECT_EQ(cut[4].kind, Kind::Code);
  EXPECT_EQ(cut[3].text.size() + cut[4].text.size(), kDocumentBlockMaxBytes + 10);
  EXPECT_EQ(cut[5].kind, Kind::Table);
  EXPECT_EQ(cut[5].rows, (std::vector<std::vector<DocumentCell>>{{{"last"}}}));
  EXPECT_EQ(cut[5].text, "last");
}

} // namespace
} // namespace pp::dude::present
