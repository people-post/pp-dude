// An HTML page read as a reader view (projects/in-app-reader IR009): its text and structure as the document page's
// blocks; scripts, styles, frames and remote pictures leave nothing; nothing runs or is fetched; deep nesting and
// unclosed tags stay bounded.
#include "present/document/HtmlText.h"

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

TEST(HtmlTextTest, APageReadsAsHeadingsParagraphsItemsQuotesCodeAndRules) {
  const std::string page = R"(<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Ignored</title>
<style>p { color: red }</style><script>document.write("<p>injected</p>")</script></head>
<body>
<h1>Trip   notes</h1>
<p>Leave at <b>8&nbsp;am</b> &amp; meet at the <a href="https://example.org">station</a>.</p>
<p>Line one<br>Line two</p>
<ul><li>Tickets<li>Water</ul>
<ol start="3"><li><p>Third</p><p>More</p></li><li>Fourth</li></ol>
<blockquote><p>Quoted &ldquo;words&rdquo;</p></blockquote>
<pre>
  code  kept
    as is</pre>
<hr>
<h5>Small</h5>
</body></html>)";
  const std::vector<DocumentBlock> expected = {
      {Kind::Heading, 1, "", "Trip notes"},
      {Kind::Paragraph, 0, "", "Leave at 8 am & meet at the station.", {{9, kDocumentBold}, {14, 0}}},
      {Kind::Lines, 0, "", "Line one\nLine two"},
      {Kind::Item, 0, kBullet, "Tickets"},
      {Kind::Item, 0, kBullet, "Water"},
      {Kind::Item, 0, "3.", "Third"},
      {Kind::Paragraph, 0, "", "More"},
      {Kind::Item, 0, "4.", "Fourth"},
      {Kind::Quote, 0, "", "Quoted “words”"},
      {Kind::Code, 0, "", "  code  kept\n    as is"},
      {Kind::Rule, 0, "", ""},
      {Kind::Heading, 3, "", "Small"},
  };
  EXPECT_EQ(HtmlBlocks(page), expected);
}

DocumentBlock TableBlock(std::string text, std::vector<std::vector<DocumentCell>> rows) {
  DocumentBlock block{Kind::Table, 0, "", std::move(text)};
  block.rows = std::move(rows);
  return block;
}

// A table keeps its rows and cells (IR010): header cells marked, spans read, its caption a paragraph above it; its
// text is the same rows, cells split by " | ".
TEST(HtmlTextTest, ATableKeepsItsRowsAndCells) {
  const std::string page =
      "<p>Before</p><table><caption>Times</caption><thead><tr><th>Stop</th><th>Time</th></tr>"
      "</thead><tr><td><p>A</p></td><td>9:00<br><b>daily</b></td></tr><tr><td>B<td>9:30</table>"
      "<p>After</p>";
  const std::vector<DocumentBlock> expected = {
      {Kind::Paragraph, 0, "", "Before"},
      {Kind::Paragraph, 0, "", "Times"},
      TableBlock(
          "Stop | Time\nA | 9:00 daily\nB | 9:30",
          {{{"Stop", {}, true}, {"Time", {}, true}}, {{"A"}, {"9:00 daily", {{5, kDocumentBold}}}}, {{"B"}, {"9:30"}}}),
      {Kind::Paragraph, 0, "", "After"},
  };
  EXPECT_EQ(HtmlBlocks(page), expected);
}

// Spans are clamped (kDocumentMaxCellSpan), an empty cell keeps its place, a table inside a cell is its text, and
// attributes other than the spans leave nothing.
TEST(HtmlTextTest, ATablesSpansAreBoundedAndItsCellsKeepTheirPlaces) {
  const std::vector<DocumentBlock> expected = {
      TableBlock("a | b\nc | x y", {{{"a", {}, false, 16, 1}, {"", {}, false, 1, 2}, {"b", {}, false, 2, 1}},
                                    {{"c", {}, false, 1, 1}, {"x y"}}}),
  };
  EXPECT_EQ(HtmlBlocks("<table><tr><td colspan=\"99999999999\">a<td rowspan=2 onclick=\"x()\"></td>"
                       "<td colspan=' 2x' style=\"color:red\">b<tr><td colspan=0>c<td><table><tr><td>x<td>y"
                       "</table></table>"),
            expected);
}

// A table of more than kDocumentMaxTableCells cells is shown as text: its rows as code.
TEST(HtmlTextTest, AHugeTableIsShownAsText) {
  std::string page = "<table>";
  for (size_t row = 0; row < 2 * kDocumentMaxTableCells / 4; ++row) {
    page += "<tr><td>1<td>2<td>3<td>4";
  }
  page += "</table>";
  const std::vector<DocumentBlock> blocks = HtmlBlocks(page);
  ASSERT_EQ(blocks.size(), 1u);
  EXPECT_EQ(blocks[0].kind, Kind::Code);
  EXPECT_TRUE(blocks[0].rows.empty());
  EXPECT_EQ(blocks[0].text.substr(0, 28), "1 | 2 | 3 | 4\n1 | 2 | 3 | 4\n");
}

// Bold, italic and code are kept as style runs (IR010); a space between two styles is in what they share; preformatted
// text is code already; marks nest deep without growing.
TEST(HtmlTextTest, BoldItalicAndCodeAreKept) {
  EXPECT_EQ(HtmlBlocks("<p>a <strong>b <em>c</em></strong> <code>{{x}}</code> <kbd>K</kbd><i>i</i></p>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph,
                                         0,
                                         "",
                                         "a b c {{x}} Ki",
                                         {{2, kDocumentBold},
                                          {4, kDocumentBold | kDocumentItalic},
                                          {5, 0},
                                          {6, kDocumentCode}, // the space between two codes is code
                                          {13, kDocumentItalic}}}}));
  EXPECT_EQ(HtmlBlocks("<pre><b>kept</b> as is</pre>"),
            (std::vector<DocumentBlock>{{Kind::Code, 0, "", "kept as is"}}));
  EXPECT_EQ(HtmlBlocks("<p><b>unclosed</p><p>next</p>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "unclosed", {{0, kDocumentBold}}},
                                        {Kind::Paragraph, 0, "", "next", {{0, kDocumentBold}}}}))
      << "as in a browser, an unclosed mark goes on";
  std::string deep = "<p>";
  for (int k = 0; k < 10000; ++k) {
    deep += "<b><i>";
  }
  deep += "x";
  for (int k = 0; k < 10000; ++k) {
    deep += "</i></b>";
  }
  deep += "y</p>";
  EXPECT_EQ(
      HtmlBlocks(deep),
      (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "xy", {{0, kDocumentBold | kDocumentItalic}, {1, 0}}}}));
}

// Nothing runs and nothing is fetched: a script's, a style's and a frame's content are dropped (markup inside a script
// is no markup), a picture keeps only its alt text, and an icon or a button inside a paragraph leaves a space.
TEST(HtmlTextTest, ScriptsStylesFramesAndPicturesLeaveNothingButAltText) {
  const std::string page =
      "<p>One<script>var s = '</p><h1>not a heading</h1>';</script>two</p>"
      "<style>h1 { display: none }</style><iframe src=\"https://example.org\">frame</iframe>"
      "<p>Map: <img src=\"https://tracker.example/pixel.gif\" alt=\"the route\"><img src=x></p>"
      "<p>Save<svg viewBox=\"0 0 1 1\"><text>icon</text></svg>now<button>Click</button></p>"
      "<noscript><p>Turn on scripts</p></noscript><template><p>later</p></template>"
      "<object data=\"x.swf\">fallback</object><video src=\"v.mp4\">Your browser...</video>"
      "<form><input value=\"secret\"><select><option>a</option></select>"
      "<textarea>typed <b>text</b></textarea></form>";
  const std::vector<DocumentBlock> expected = {
      {Kind::Paragraph, 0, "", "Onetwo"},
      {Kind::Paragraph, 0, "", "Map: [the route]"},
      {Kind::Paragraph, 0, "", "Save now"},
  };
  EXPECT_EQ(HtmlBlocks(page), expected);
}

TEST(HtmlTextTest, CharacterReferencesAreDecoded) {
  const std::vector<DocumentBlock> expected = {
      {Kind::Paragraph, 0, "", "< > & \" ' © € – \U0001F600 € ½ � &unknown; & AT&T &lt"},
  };
  EXPECT_EQ(HtmlBlocks("<p>&lt; &gt; &amp; &quot; &#39; &copy; &euro; &#150; &#x1F600; &#8364; &frac12; &#0; "
                       "&unknown; & AT&T &amp;lt</p>"),
            expected)
      << "a numeric reference in 0x80..0x9F is windows-1252's; 0 becomes U+FFFD";
  EXPECT_EQ(HtmlBlocks("<p>a&nbspb &ampc</p>"), (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "a b &c"}}))
      << "the old references with no ';'";
  EXPECT_EQ(HtmlBlocks("<p>&#99999999999999999999;</p>"), (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "�"}}));
}

TEST(HtmlTextTest, WhiteSpaceIsCollapsedOutsidePre) {
  EXPECT_EQ(HtmlBlocks("  <p>\n  a \t\r\n b  </p>\n\n<div>c<br><br><br><br>d<br></div>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "a b"}, {Kind::Lines, 0, "", "c\n\nd"}}))
      << "at most one empty line in a row";
  EXPECT_EQ(HtmlBlocks("<pre>\r\nx\r\n  y\r</pre>"), (std::vector<DocumentBlock>{{Kind::Code, 0, "", "x\n  y"}}));
}

// What browsers forgive is read too: no html, head or body, unclosed elements, a head never closed, a lone '<', end
// tags with nothing open, upper case and attributes with or without quotes.
// A heading's number label, which the page's style set apart, gets a space before the title. Sibling spans stay
// joined, though a flex row would set them apart: rich-text exports cut sentences and words into spans, and the markup
// cannot tell the two apart without the style.
TEST(HtmlTextTest, AHeadingsLabelIsKeptApartAndSiblingSpansStayJoined) {
  EXPECT_EQ(HtmlBlocks("<h2><span class=\"no\">一</span>账本是什么</h2><h3><span>2.</span> <b>Two</b></h3>"),
            (std::vector<DocumentBlock>{{Kind::Heading, 2, "", "一 账本是什么"},
                                        {Kind::Heading, 3, "", "2. Two", {{3, kDocumentBold}}}}));
  EXPECT_EQ(HtmlBlocks("<h1>Title <span>v2</span>beta</h1>"),
            (std::vector<DocumentBlock>{{Kind::Heading, 1, "", "Title v2beta"}}))
      << "only a span that starts the heading is a label";
  EXPECT_EQ(HtmlBlocks("<h2><span class=\"c1\">账本</span><span class=\"c2\">是什么</span></h2>"),
            (std::vector<DocumentBlock>{{Kind::Heading, 2, "", "账本是什么"}}))
      << "a heading of rich-text runs: a span after the first is no title";
  EXPECT_EQ(HtmlBlocks("<p><span>重要</span><span>的事情</span></p><p><span class=c1>Ex</span><span class=c2>ample"
                       "</span></p>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "重要的事情"}, {Kind::Paragraph, 0, "", "Example"}}))
      << "a rich-text export's runs";
  EXPECT_EQ(HtmlBlocks("<div class=\"meta\"><span>用户简介</span><span>2026 年 12 月</span></div>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "用户简介2026 年 12 月"}}))
      << "a flex row's pieces too: only a block between them breaks them apart";
  EXPECT_EQ(HtmlBlocks("<p>Un<span>believ</span>able, <b>bold</b><i>italic</i></p>"),
            (std::vector<DocumentBlock>{
                {Kind::Paragraph, 0, "", "Unbelievable, bolditalic", {{14, kDocumentBold}, {18, kDocumentItalic}}}}));
}

TEST(HtmlTextTest, ATolerantReaderReadsUntidyPages) {
  EXPECT_EQ(HtmlBlocks("just text"), (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "just text"}}));
  EXPECT_EQ(HtmlBlocks("<HTML><HEAD><TITLE>t</TITLE><BODY><P CLASS=x>One<P>Two</div></span>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "One"}, {Kind::Paragraph, 0, "", "Two"}}));
  EXPECT_EQ(HtmlBlocks("<head><meta charset=utf-8><p>no body tag</p>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "no body tag"}}))
      << "content ends a head left open";
  EXPECT_EQ(HtmlBlocks("<p>1 < 2 and a <> b</p>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "1 < 2 and a <> b"}}));
  EXPECT_EQ(HtmlBlocks("<p title='a > b' data-x=\"<p>\">kept</p>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "kept"}}));
  EXPECT_EQ(HtmlBlocks("<p>a<!-- <p>hidden</p> -->b<!-- never closed"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "ab"}}));
  EXPECT_EQ(HtmlBlocks("<?xml version=\"1.0\"?><html xmlns=\"http://www.w3.org/1999/xhtml\"><p/>"
                       "<p>A<![CDATA[ <b> ]]>B</p><script/><p>after</p></html>"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "A <b> B"}, {Kind::Paragraph, 0, "", "after"}}))
      << "XHTML: a self-closed script has no content";
  EXPECT_EQ(HtmlBlocks("<p>a</br>b</p>"), (std::vector<DocumentBlock>{{Kind::Lines, 0, "", "a\nb"}}));
  EXPECT_EQ(HtmlBlocks("<p>open <script>never closed <p>x"),
            (std::vector<DocumentBlock>{{Kind::Paragraph, 0, "", "open"}}))
      << "a script never closed runs to the end, as in a browser";
}

TEST(HtmlTextTest, AnOrderedListCountsFromItsStartAndListsNest) {
  EXPECT_EQ(HtmlBlocks("<ol start=\"-2\"><li>a<li>b<ul><li>c</ul><li>d</ol><ol start=99999999999999><li>e</ol>"),
            (std::vector<DocumentBlock>{{Kind::Item, 0, "-2.", "a"},
                                        {Kind::Item, 0, "-1.", "b"},
                                        {Kind::Item, 0, kBullet, "c"},
                                        {Kind::Item, 0, "0.", "d"},
                                        {Kind::Item, 0, "999999999.", "e"}}));
  EXPECT_EQ(HtmlBlocks("<li>loose</li>"), (std::vector<DocumentBlock>{{Kind::Item, 0, kBullet, "loose"}}));
}

TEST(HtmlTextTest, DeepNestingAndHugePagesStayBounded) {
  std::string deep;
  for (int k = 0; k < 100'000; ++k) {
    deep += "<div><blockquote><ul><li>";
  }
  deep += "bottom";
  const std::vector<DocumentBlock> blocks = HtmlBlocks(deep);
  ASSERT_EQ(blocks.size(), 1u);
  EXPECT_EQ(blocks[0].text, "bottom");

  std::string wide;
  for (int k = 0; k < 200'000; ++k) {
    wide += "<td>x</td></tr></p></div></li>";
  }
  const std::vector<DocumentBlock> flat = HtmlBlocks("<table><tr>" + wide);
  ASSERT_EQ(flat.size(), 1u) << "every end tag with nothing open costs nothing";

  std::string tables(500'000, ' ');
  for (size_t k = 0; k + 7 < tables.size(); k += 7) {
    tables.replace(k, 7, "<table>");
  }
  EXPECT_TRUE(HtmlBlocks(tables).empty());
}

TEST(HtmlTextTest, APageWithNothingButScriptsSaysItNeedsThem) {
  const std::string app =
      "<!doctype html><html><head><SCRIPT src=\"app.js\"></SCRIPT></head><body><div id=\"root\">"
      "</div><noscript>You need to enable JavaScript to run this app.</noscript></body></html>";
  EXPECT_TRUE(HtmlBlocks(app).empty());
  EXPECT_TRUE(HtmlHasScript(app));
  EXPECT_FALSE(HtmlHasScript("<p>a <scripture> b</p>"));
  const ReadDocument read = ReadDocumentOf("app.html", DocumentFormat::Html, app);
  EXPECT_EQ(read.note_key, kDocumentHtmlNeedsScriptsNote);
  EXPECT_EQ(ReadDocumentOf("empty.html", DocumentFormat::Html, "<p> </p>").note_key, kDocumentEmptyNote);
  EXPECT_EQ(DocumentFormatOfName("Saved.HTM"), DocumentFormat::Html);
}

} // namespace
} // namespace pp::dude::present
