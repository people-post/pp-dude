// A PDF's text, simply (PdfBlocks): the strings of each content stream, plain or FlateDecode, a line where the text
// moves down, a rule between streams; pictures and other filters skipped; strings in a font's own two-byte codes left
// out. The files here are written by hand, so each case is what it says.
#include "present/document/PdfText.h"

#include <zlib.h>

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

using Kind = DocumentBlock::Kind;

std::string Deflate(const std::string& in) {
  uLongf size = compressBound(static_cast<uLong>(in.size()));
  std::string out(size, '\0');
  EXPECT_EQ(compress2(reinterpret_cast<Bytef*>(out.data()), &size, reinterpret_cast<const Bytef*>(in.data()),
                      static_cast<uLong>(in.size()), Z_BEST_COMPRESSION),
            Z_OK);
  out.resize(size);
  return out;
}

std::string Object(const int number, const std::string& dictionary, const std::string& data) {
  return std::to_string(number) + " 0 obj\n<< /Length " + std::to_string(data.size()) + dictionary + " >>\nstream\n" +
         data + "\nendstream\nendobj\n";
}

TEST(PdfTextTest, EachContentStreamsStringsInOrderWithItsLines) {
  const std::string pdf =
      "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n" +
      Object(1, "", "BT /F1 12 Tf 72 712 Td (Hello, world) Tj 0 -14 Td [(Sec) 20 (ond) -300 (line)] TJ ET") +
      Object(2, " /Filter /FlateDecode", Deflate("BT (Page \\(two\\)) Tj T* <FEFF00E900E9> Tj <0012003A> Tj ET")) +
      Object(3, " /Subtype /Image /Filter /DCTDecode", "BT (picture bytes) Tj ET") +
      Object(4, " /Filter [/ASCII85Decode /FlateDecode]", "BT (not read) Tj ET") + "trailer\n%%EOF\n";
  const std::vector<DocumentBlock> expected = {
      {Kind::Lines, 0, "", "Hello, world\nSecond line"},
      {Kind::Rule, 0, "", ""},
      {Kind::Lines, 0, "", "Page (two)\n\xC3\xA9\xC3\xA9"},
  };
  EXPECT_EQ(PdfBlocks(pdf), expected);
}

TEST(PdfTextTest, QuotesStartALineAndOctalEscapesAreRead) {
  const std::string pdf = "%PDF-1.7\n" + Object(1, "", "BT (first) Tj (second) ' 1 2 (caf\\351) \" ET");
  EXPECT_EQ(PdfBlocks(pdf), (std::vector<DocumentBlock>{{Kind::Lines, 0, "", "first\nsecond\ncaf\xC3\xA9"}}));
}

TEST(PdfTextTest, NoTextOrNoPdfGivesNothing) {
  EXPECT_TRUE(PdfBlocks("").empty());
  EXPECT_TRUE(PdfBlocks("Hello (world) Tj").empty()) << "not a PDF";
  EXPECT_TRUE(PdfBlocks("%PDF-1.4\n" + Object(1, " /Filter /FlateDecode", Deflate("0 0 m 10 10 l S"))).empty())
      << "drawing only";
  EXPECT_TRUE(PdfBlocks("%PDF-1.4\n" + Object(1, " /Filter /FlateDecode", "not zlib at all BT")).empty());
  EXPECT_TRUE(PdfBlocks("%PDF-1.4\n1 0 obj << >> stream\nBT (cut off) Tj").empty()) << "no endstream";
}

TEST(PdfTextTest, UnpairedSurrogatesBecomeTheReplacementCharacter) {
  const std::string pdf = "%PDF-1.4\n" + Object(1, "", "BT <FEFFD83DDE00> Tj T* <FEFFD8000041> Tj T* <FEFFDC00> Tj ET");
  EXPECT_EQ(PdfBlocks(pdf), (std::vector<DocumentBlock>{{Kind::Lines, 0, "",
                                                         "\xF0\x9F\x98\x80\n\xEF\xBF\xBD"
                                                         "A\n\xEF\xBF\xBD"}}));
}

// Hostile files stay cheap: each would take minutes or gigabytes if read naively.
TEST(PdfTextTest, ManyStreamsWithNoObjectsAreReadInOnePass) {
  std::string pdf = "%PDF-1.4\n";
  for (int i = 0; i < 300000; ++i) {
    pdf += "stream\nendstream\n";
  }
  pdf += Object(1, "", "BT (last) Tj ET");
  EXPECT_EQ(PdfBlocks(pdf), (std::vector<DocumentBlock>{{Kind::Lines, 0, "", "last"}}));
}

TEST(PdfTextTest, OperandsWithNoOperatorAndLongArraysKeepOnlyWhatIsUsed) {
  std::string content = "BT ";
  for (int i = 0; i < 1000000; ++i) {
    content += "1 ";
  }
  content += "(after) Tj T* [";
  for (int i = 0; i < 5000; ++i) {
    content += "(a) ";
  }
  content += "] TJ ET";
  const std::vector<DocumentBlock> blocks =
      PdfBlocks("%PDF-1.4\n" + Object(1, " /Filter /FlateDecode", Deflate(content)));
  ASSERT_EQ(blocks.size(), 1u);
  EXPECT_EQ(blocks[0].text, "after\n" + std::string(4096, 'a')) << "a TJ array keeps its first 4096 parts";
}

} // namespace
} // namespace pp::dude::present
