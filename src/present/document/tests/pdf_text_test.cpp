// A PDF's text (PdfReadText, projects/in-app-reader design § PDF). The first cases are files with no page tree, read
// stream by stream in file order; the rest are whole files (BuildPdf: a cross-reference table or stream, a page tree)
// with fonts, filters and broken or hostile parts. The files are written by hand, so each case is what it says.
#include "present/document/PdfText.h"

#include <zlib.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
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

// --- whole files ---------------------------------------------------------------------------------------------------

/** A file of `objects` (1, 2, ... in order) with a cross-reference table and a trailer whose root is object 1. */
std::string BuildPdf(const std::vector<std::string>& objects, const std::string& trailer_extra = "") {
  std::string pdf = "%PDF-1.7\n";
  std::vector<size_t> offsets;
  for (size_t i = 0; i < objects.size(); ++i) {
    offsets.push_back(pdf.size());
    pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
  }
  const size_t xref = pdf.size();
  pdf += "xref\n0 " + std::to_string(objects.size() + 1) + "\n0000000000 65535 f \n";
  for (const size_t offset : offsets) {
    std::string number = std::to_string(offset);
    pdf += std::string(10 - number.size(), '0') + number + " 00000 n \n";
  }
  pdf += "trailer\n<< /Size " + std::to_string(objects.size() + 1) + " /Root 1 0 R" + trailer_extra +
         " >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
  return pdf;
}

std::string Stream(const std::string& dictionary, const std::string& data) {
  return "<< /Length " + std::to_string(data.size()) + dictionary + " >>\nstream\n" + data + "\nendstream";
}

/** A catalog (1), a page tree (2) and one page per content (3, 4, ...: page then its content), font F1 as object 9. */
std::vector<std::string> Pages(const std::vector<std::string>& contents, const std::string& font) {
  std::vector<std::string> objects = {"<< /Type /Catalog /Pages 2 0 R >>", ""};
  std::string kids;
  for (size_t i = 0; i < contents.size(); ++i) {
    const size_t page = objects.size() + 1;
    kids += std::to_string(page) + " 0 R ";
    objects.push_back("<< /Type /Page /Parent 2 0 R /Contents " + std::to_string(page + 1) + " 0 R >>");
    objects.push_back(Stream("", contents[i]));
  }
  objects[1] = "<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(contents.size()) +
               " /Resources << /Font << /F1 " + std::to_string(objects.size() + 1) + " 0 R >> >> >>";
  objects.push_back(font);
  return objects;
}

/** The blocks' text: a page's paragraphs (a block each) apart by a blank line, a rule between pages as "|". */
std::string Text(const std::vector<DocumentBlock>& blocks) {
  std::string out;
  for (const DocumentBlock& block : blocks) {
    if (block.kind == Kind::Rule) {
      out += "|";
    } else {
      out += (out.empty() || out.back() == '|' ? "" : "\n\n") + block.text;
    }
  }
  return out;
}

TEST(PdfTextTest, PagesInThePageTreesOrderNotTheFilesWithARuleBetween) {
  // The second page's objects come first in the file; the tree says which page is first.
  std::vector<std::string> objects = {
      "<< /Type /Catalog /Pages 2 0 R >>",
      "<< /Type /Pages /Kids [5 0 R 3 0 R] /Count 2 /Resources << /Font << /F1 7 0 R >> >> >>",
      "<< /Type /Page /Parent 2 0 R /Contents 4 0 R >>",
      Stream("", "BT /F1 12 Tf (second page) Tj ET"),
      "<< /Type /Page /Parent 2 0 R /Contents [6 0 R] >>",
      Stream(" /Filter /FlateDecode", Deflate("BT /F1 12 Tf (first page) Tj ET")),
      "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
  };
  EXPECT_EQ(PdfBlocks(BuildPdf(objects)),
            (std::vector<DocumentBlock>{
                {Kind::Lines, 0, "", "first page"}, {Kind::Rule, 0, "", ""}, {Kind::Lines, 0, "", "second page"}}));
}

TEST(PdfTextTest, ToUnicodeMapsReadAFontsGlyphCodes) {
  const std::string cmap =
      "/CIDInit /ProcSet findresource begin 12 dict begin begincmap\n"
      "1 begincodespacerange <0000> <FFFF> endcodespacerange\n"
      "2 beginbfchar <0003> <0048> <0004> <00660069> endbfchar\n"
      "2 beginbfrange <0010> <0012> <0061> <0020> <0021> [<4E2D> <6587>] endbfrange\n"
      "endcmap CMapName currentdict /CMap defineresource pop end end";
  std::vector<std::string> objects =
      Pages({"BT /F1 10 Tf <0003001000110012> Tj 0 -12 Td <00040020002100FF> Tj ET"},
            "<< /Type /Font /Subtype /Type0 /BaseFont /ABCDEF+Some /Encoding /Identity-H /ToUnicode 6 0 R >>");
  objects.push_back(Stream("", cmap));
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "Habc\nfi\xE4\xB8\xAD\xE6\x96\x87")
      << "bfchar (one code, two letters), bfrange from a start and as an array; an unmapped code is left out";
}

TEST(PdfTextTest, SimpleFontsReadThroughTheirEncodingAndDifferences) {
  const std::string font =
      "<< /Type /Font /Subtype /Type1 /BaseFont /Times /Encoding << /BaseEncoding "
      "/WinAnsiEncoding /Differences [65 /Eacute /uni4E2D 96 /quoteleft /f_i] >> >>";
  const std::string content = "BT /F1 12 Tf (ABC \\223q\\224 \\200 `a) Tj ET";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({content}, font)))),
            "\xC3\x89\xE4\xB8\xAD"
            "C \xE2\x80\x9Cq\xE2\x80\x9D \xE2\x82\xAC \xE2\x80\x98"
            "fi")
      << "Differences over WinAnsi: by name, uniXXXX, and ligatures as letters";
  const std::string mac = "<< /Type /Font /Subtype /Type1 /BaseFont /Times /Encoding /MacRomanEncoding >>";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({"BT /F1 12 Tf (\\216t\\216) Tj ET"}, mac)))), "\xC3\xA9t\xC3\xA9");
  const std::string standard = "<< /Type /Font /Subtype /Type1 /BaseFont /Times >>";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({"BT /F1 12 Tf (it's) Tj ET"}, standard)))), "it\xE2\x80\x99s")
      << "a Type 1 font with no encoding is Standard: 39 is a right quote";
}

TEST(PdfTextTest, PositionsMakeTheSpacesAndLinesNotTheOperators) {
  // Widths 500/1000 em; each word placed by its own Tm, as browsers write. A wide gap is a space; a small kern is not;
  // the next baseline is a line; a gap of more than two lines is a paragraph.
  const std::string font =
      "<< /Type /Font /Subtype /Type1 /BaseFont /Courier /FirstChar 32 /LastChar 126 "
      "/Widths [" +
      [] {
        std::string widths;
        for (int i = 32; i <= 126; ++i) {
          widths += "500 ";
        }
        return widths;
      }() +
      "] >>";
  const std::string content =
      "BT /F1 10 Tf 1 0 0 1 72 700 Tm (Hello) Tj 1 0 0 1 99 700 Tm (world) Tj "
      "1 0 0 1 130 700 Tm [(kern) 30 (ed)] TJ 1 0 0 1 72 688 Tm (next) Tj 1 0 0 1 72 640 Tm (para) Tj ET";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({content}, font)))), "Hello world kerned\nnext\n\npara");
}

TEST(PdfTextTest, AnObjectStreamAndACrossReferenceStreamWithAPredictor) {
  // Objects 2 to 4 sit in object stream 5; object 6 is the cross-reference stream (PNG Up predictor).
  const std::string inner2 = "<< /Type /Pages /Kids [3 0 R] /Count 1 /Resources << /Font << /F1 4 0 R >> >> >>";
  const std::string inner3 = "<< /Type /Page /Parent 2 0 R /Contents 7 0 R >>";
  const std::string inner4 = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>";
  const std::string header =
      "2 0 3 " + std::to_string(inner2.size() + 1) + " 4 " + std::to_string(inner2.size() + inner3.size() + 2) + " ";
  const std::string body = inner2 + " " + inner3 + " " + inner4;
  std::string pdf = "%PDF-1.5\n";
  std::vector<size_t> offsets(8, 0);
  offsets[1] = pdf.size();
  pdf += "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
  offsets[5] = pdf.size();
  pdf += "5 0 obj\n" +
         Stream(" /Type /ObjStm /N 3 /First " + std::to_string(header.size()) + " /Filter /FlateDecode",
                Deflate(header + body)) +
         "\nendobj\n";
  offsets[7] = pdf.size();
  pdf += "7 0 obj\n" + Stream(" /Filter /FlateDecode", Deflate("BT /F1 9 Tf (packed) Tj ET")) + "\nendobj\n";
  // Rows: type (1 byte), offset or stream (2 bytes), generation or index (1 byte); each row after a PNG Up filter byte.
  std::vector<std::vector<int>> rows = {{0, 0, 0, 255}, {1, 0, 0, 0}, {2, 0, 5, 0}, {2, 0, 5, 1},
                                        {2, 0, 5, 2},   {1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}};
  rows[1] = {1, static_cast<int>(offsets[1] >> 8), static_cast<int>(offsets[1] & 255), 0};
  rows[5] = {1, static_cast<int>(offsets[5] >> 8), static_cast<int>(offsets[5] & 255), 0};
  rows[7] = {1, static_cast<int>(offsets[7] >> 8), static_cast<int>(offsets[7] & 255), 0};
  const size_t xref = pdf.size();
  rows[6] = {1, static_cast<int>(xref >> 8), static_cast<int>(xref & 255), 0};
  std::string predicted;
  std::vector<int> previous(4, 0);
  for (const std::vector<int>& row : rows) {
    predicted += '\x02'; // Up
    for (size_t i = 0; i < 4; ++i) {
      predicted += static_cast<char>((row[i] - previous[i]) & 255);
    }
    previous = row;
  }
  pdf += "6 0 obj\n" +
         Stream(
             " /Type /XRef /Size 8 /W [1 2 1] /Root 1 0 R /Filter /FlateDecode /DecodeParms << /Predictor 12 "
             "/Columns 4 >>",
             Deflate(predicted)) +
         "\nendobj\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
  EXPECT_EQ(Text(PdfBlocks(pdf)), "packed");
}

TEST(PdfTextTest, TheOtherFiltersAndAChainOfThem) {
  const auto page = [](const std::string& dictionary, const std::string& data) {
    std::vector<std::string> objects = Pages({""}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
    objects[3] = Stream(dictionary, data);
    return Text(PdfBlocks(BuildPdf(objects)));
  };
  EXPECT_EQ(page(" /Filter /ASCIIHexDecode", "42 54 2F 46 31 20 31 32 20 54 66 28 68 65 78 29 20 54 6A 20 45 54>"),
            "hex");
  EXPECT_EQ(page(" /Filter /ASCII85Decode", "6<#'\\7PQ#G+B2qq-t.1,Bk]Oa+EV1>F=A>3C*5rE~>"), "ascii85 text");
  // RunLength: a literal run of 13 bytes, then "zz" as a repeat of 2, then the end.
  EXPECT_EQ(page(" /Filter /RunLengthDecode", std::string("\x0C") + "BT /F1 9 Tf (" +
                                                  "\xFF"
                                                  "z" +
                                                  "\x06"
                                                  ") Tj ET" +
                                                  "\x80"),
            "zz");
  // LZW of "BT (lzw) Tj ET", 9-bit codes written by hand: the bytes as literals, then end of data.
  std::string bits;
  for (const char c : std::string("BT (lzw) Tj ET")) {
    for (int b = 8; b >= 0; --b) {
      bits += ((static_cast<unsigned char>(c) >> b) & 1) ? '1' : '0';
    }
  }
  for (int b = 8; b >= 0; --b) {
    bits += ((257 >> b) & 1) ? '1' : '0';
  }
  while (bits.size() % 8 != 0) {
    bits += '0';
  }
  std::string lzw;
  for (size_t i = 0; i < bits.size(); i += 8) {
    lzw += static_cast<char>(std::stoi(bits.substr(i, 8), nullptr, 2));
  }
  EXPECT_EQ(page(" /Filter /LZWDecode", lzw), "lzw");
  EXPECT_EQ(page(" /Filter [/ASCIIHexDecode /FlateDecode]",
                 [] {
                   const std::string deflated = Deflate("BT (chained) Tj ET");
                   std::string hex;
                   for (const char c : deflated) {
                     constexpr char kDigits[] = "0123456789ABCDEF";
                     hex += kDigits[(static_cast<unsigned char>(c) >> 4) & 15];
                     hex += kDigits[static_cast<unsigned char>(c) & 15];
                   }
                   return hex + ">";
                 }()),
            "chained");
  EXPECT_EQ(page(" /Filter /DCTDecode", "BT (picture) Tj ET"), "") << "a picture's filter is not read";
}

TEST(PdfTextTest, AFormDrawnOnAPageIsReadWithItsOwnFonts) {
  std::vector<std::string> objects = {
      "<< /Type /Catalog /Pages 2 0 R >>",
      "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
      "<< /Type /Page /Parent 2 0 R /Contents 4 0 R /Resources << /XObject << /X1 5 0 R >> >> >>",
      Stream("", "q /X1 Do Q /X1 Do"),
      Stream(" /Type /XObject /Subtype /Form /Resources << /Font << /F1 6 0 R >> >>",
             "BT /F1 10 Tf 0 0 Td (in a form) Tj ET"),
      "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
  };
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "in a form\nin a form");
}

TEST(PdfTextTest, AnEncryptedFileIsNotRead) {
  const std::vector<std::string> objects = Pages({"BT /F1 12 Tf (secret) Tj ET"}, "<< /Type /Font >>");
  const PdfText read = PdfReadText(BuildPdf(objects, " /Encrypt << /Filter /Standard /V 2 >>"));
  EXPECT_TRUE(read.encrypted);
  EXPECT_TRUE(read.blocks.empty());
  const ReadDocument document = ReadDocumentOf("x.pdf", DocumentFormat::Pdf, BuildPdf(objects, " /Encrypt 9 0 R"));
  EXPECT_EQ(document.note_key, kDocumentUnreadableNote) << "said as a file the app cannot show";
  EXPECT_EQ(ReadDocumentOf("x.pdf", DocumentFormat::Pdf, "%PDF-1.4\n").note_key, kDocumentPdfNoTextNote);
}

TEST(PdfTextTest, AWrongCrossReferenceAndAWrongLengthAreFoundByTheirObjects) {
  std::vector<std::string> objects =
      Pages({"BT /F1 12 Tf (still read) Tj ET"}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  objects[3] = "<< /Length 3 >>\nstream\nBT /F1 12 Tf (still read) Tj ET\nendstream";
  std::string pdf = BuildPdf(objects);
  pdf.insert(9, "% a comment put in after the table was written: every offset is 40 bytes off\n");
  EXPECT_EQ(Text(PdfBlocks(pdf)), "still read");
  std::string no_table = pdf.substr(0, pdf.find("xref"));
  EXPECT_EQ(Text(PdfBlocks(no_table + "trailer << /Root 1 0 R >>\n%%EOF")), "still read") << "no table at all";
}

// Hostile files stay cheap and end: each would loop, recurse or allocate without its bound.
TEST(PdfTextTest, LoopsInThePageTreeAndInReferencesEnd) {
  std::vector<std::string> objects = {
      "<< /Type /Catalog /Pages 2 0 R >>",
      "<< /Type /Pages /Kids [2 0 R 3 0 R 3 0 R 4 0 R] /Resources << /Font << /F1 6 0 R >> >> >>",
      "<< /Type /Page /Contents 5 0 R >>",
      "<< /Type /Pages /Kids [2 0 R] >>",
      "<< /Length 7 0 R >>\nstream\nBT /F1 12 Tf (once) Tj ET\nendstream",
      "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /ToUnicode 6 0 R /Widths 8 0 R >>",
      "8 0 R",
      "7 0 R",
  };
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "once") << "a page reached twice is read once";
}

TEST(PdfTextTest, DeepNestingAndHugeRangesStayBounded) {
  std::string deep = "<< /Deep ";
  for (int i = 0; i < 200000; ++i) {
    deep += "[";
  }
  deep += " /Type /Catalog /Pages 2 0 R >>";
  std::vector<std::string> objects =
      Pages({"BT /F1 12 Tf <0001> Tj ET"}, "<< /Type /Font /Subtype /Type0 /Encoding /Identity-H /ToUnicode 6 0 R >>");
  objects[0] = deep;
  objects.push_back(Stream("", "1 beginbfrange <0000> <FFFFFFFF> <0041> <0000> <0002> <0041> endbfrange"));
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "") << "the catalog is too deep to read: no pages, no fonts";
  objects[0] = "<< /Type /Catalog /Pages 2 0 R >>";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "B") << "a range over 65536 codes is dropped, a sane one read";
}

TEST(PdfTextTest, AnInflateBombStopsAtTheBudget) {
  // 96 MiB of zeros inflating from about 100 KiB: the reader stops at its 64 MiB budget.
  std::string zeros(96u << 20, '\0');
  const std::string bomb = Deflate(zeros);
  zeros.clear();
  zeros.shrink_to_fit();
  std::vector<std::string> objects =
      Pages({"BT /F1 12 Tf (after) Tj ET"}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  objects.push_back(Stream(" /Filter /FlateDecode", bomb));
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents [6 0 R 4 0 R] >>";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "after");
}

// --- hostile files (a review of the reader): each was a crash, gigabytes or minutes from a small file ----------------

/** `read` done in well under the time a quadratic walk or a rebuilt font per draw took (minutes). */
void Quick(const std::function<void()>& read) {
  const auto start = std::chrono::steady_clock::now();
  read();
  const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  EXPECT_LT(seconds, 20.0) << "sanitizer builds are slower; a release build takes well under a second";
}

TEST(PdfTextTest, AChainOfLoadsInsideLoadsStopsBeforeTheStackDoes) {
  // Each stream's /Length is in the next object, which is a stream whose /Length is in the next...: 50000 deep.
  std::string pdf = "%PDF-1.4\n";
  for (int k = 1; k <= 50000; ++k) {
    pdf += std::to_string(k) + " 0 obj<</Length " + std::to_string(k + 1) +
           " 0 R>>stream\nBT (x) Tj ET\nendstream\nendobj\n";
  }
  Quick([&pdf] {
    const std::vector<DocumentBlock> blocks = PdfBlocks(pdf);
    ASSERT_FALSE(blocks.empty());
    EXPECT_EQ(blocks.front().text, "x");
  });
}

TEST(PdfTextTest, AStreamListedOverAndOverIsNotCopiedEachTime) {
  // A 1 MiB unfiltered content stream, listed 200000 times in /Contents and drawn as a form 100000 times: each copy
  // once held at once was gigabytes; now the file's own bytes are read in place, and reading it again stops at its
  // budget (4 MiB): once, then three times again.
  const std::string content = "BT (a) Tj ET\n%" + std::string(1u << 20, 'x');
  std::vector<std::string> objects =
      Pages({"BT (unused) Tj ET"}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  std::string list = "[";
  for (int i = 0; i < 200000; ++i) {
    list += "6 0 R ";
  }
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents " + list + "] >>";
  objects.push_back(Stream("", content)); // 6
  Quick([&objects] {
    const std::string text = Text(PdfBlocks(BuildPdf(objects)));
    EXPECT_EQ(text, "aaaa");
  });

  std::string draws;
  for (int i = 0; i < 100000; ++i) {
    draws += "/Fm Do ";
  }
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents 4 0 R /Resources << /XObject << /Fm 7 0 R >> >> >>";
  objects[3] = Stream("", draws);
  objects.push_back(Stream(" /Subtype /Form", content)); // 7
  Quick([&objects] { EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "a\na\na\na"); });
}

TEST(PdfTextTest, FormsDrawnAgainInFormsAreReadAgainOnlyALittle) {
  // The page draws G 100 times, G draws F 100 times, F draws E 100 times, and E (1 KiB) writes an x: a million draws,
  // which the draws' budget cut to 65536, each reading its form's bytes again. Now each form is read once, and again
  // only within 4 MiB: about 4000 times E's KiB (the other forms' reads take a little of it).
  const auto draws = [](const char* name) {
    std::string content;
    for (int i = 0; i < 100; ++i) {
      content += std::string("/") + name + " Do ";
    }
    return content;
  };
  std::vector<std::string> objects = Pages({draws("G")}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents 4 0 R /Resources << /XObject << /G 6 0 R >> >> >>";
  objects.push_back(Stream(" /Subtype /Form /Resources << /XObject << /F 7 0 R >> >>", draws("F"))); // 6
  objects.push_back(Stream(" /Subtype /Form /Resources << /XObject << /E 8 0 R >> >>", draws("E"))); // 7
  const std::string mark = "BT (x) Tj ET\n%";
  objects.push_back(Stream(" /Subtype /Form", mark + std::string(1024 - mark.size(), ' '))); // 8
  Quick([&objects] {
    const std::string text = Text(PdfBlocks(BuildPdf(objects)));
    const auto xs = static_cast<size_t>(std::count(text.begin(), text.end(), 'x'));
    EXPECT_GE(xs, 3500u);
    EXPECT_LE(xs, 4097u) << "once, then 4 MiB of it again at most";
  });
}

TEST(PdfTextTest, AFontWrittenIntoAFormDrawnManyTimesIsBuiltOnce) {
  // Form G draws form F 3000 times; the page draws G 3000 times; F sets a font written into its own resources.
  std::string thousands;
  for (int i = 0; i < 3000; ++i) {
    thousands += "/F Do ";
  }
  std::string page;
  for (int i = 0; i < 3000; ++i) {
    page += "/G Do ";
  }
  std::vector<std::string> objects = Pages({page}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents 4 0 R /Resources << /XObject << /G 6 0 R >> >> >>";
  objects.push_back(Stream(" /Subtype /Form /Resources << /XObject << /F 7 0 R >> >>", thousands)); // 6
  objects.push_back(
      Stream(" /Subtype /Form /Resources << /Font << /A << /Type /Font /Subtype /Type1 /BaseFont "
             "/Helvetica /Encoding /WinAnsiEncoding >> >> >>",
             "BT /A 1 Tf (y) Tj ET")); // 7
  Quick([&objects] { EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))).substr(0, 1), "y"); });
}

TEST(PdfTextTest, ALexerSentOverTheSameBytesAgainStopsAtItsBudget) {
  // No startxref: the scan reads each "trailer", and each one's comment runs to the end of the file.
  std::string trailers = "%PDF-1.4\n";
  for (int i = 0; i < 50000; ++i) {
    trailers += "trailer%";
  }
  Quick([&trailers] { EXPECT_TRUE(PdfBlocks(trailers).empty()); });

  // Objects that are each an unclosed string to the end of the file, each a kid of the page tree.
  std::string strings = "%PDF-1.4\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n2 0 obj<</Type/Pages/Kids[";
  for (int k = 10; k < 20010; ++k) {
    strings += std::to_string(k) + " 0 R ";
  }
  strings += "]>>endobj\n";
  for (int k = 10; k < 20010; ++k) {
    strings += std::to_string(k) + " 0 obj (";
  }
  Quick([&strings] { EXPECT_TRUE(PdfBlocks(strings).empty()); });
}

TEST(PdfTextTest, CodespaceRangesAreFew) {
  // 1.2 million codespace ranges that match nothing, then a string of 60000 codes: each code was tried against every
  // range.
  std::string cmap;
  for (int block = 0; block < 40; ++block) {
    cmap += "30000 begincodespacerange\n";
    for (int i = 0; i < 30000; ++i) {
      cmap += "<FFFFFFFF> <FFFFFFFF>\n";
    }
    cmap += "endcodespacerange\n";
  }
  cmap += "1 beginbfchar <0041> <0042> endbfchar\n";
  std::string codes = "BT /F1 12 Tf <";
  for (int i = 0; i < 60000; ++i) {
    codes += "0102";
  }
  codes += "> Tj ET";
  std::vector<std::string> objects =
      Pages({codes}, "<< /Type /Font /Subtype /Type0 /Encoding /Identity-H /ToUnicode 6 0 R >>");
  objects.push_back(Stream(" /Filter /FlateDecode", Deflate(cmap))); // 6
  Quick([&objects] { (void)PdfBlocks(BuildPdf(objects)); });
}

TEST(PdfTextTest, AnObjectStreamWithWrongIndicesIsLookedUpOnce) {
  // 50000 objects in object stream 5, the cross-reference stream giving each the index 0; the page tree names each.
  constexpr int kCount = 50000;
  std::string header;
  std::string body;
  for (int i = 0; i < kCount; ++i) {
    header += std::to_string(100 + i) + " " + std::to_string(body.size()) + " ";
    body += "(s) ";
  }
  std::string kids;
  for (int i = 0; i < kCount; ++i) {
    kids += std::to_string(100 + i) + " 0 R ";
  }
  std::string pdf = "%PDF-1.5\n";
  const size_t catalog = pdf.size();
  pdf += "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
  const size_t pages = pdf.size();
  pdf += "2 0 obj\n<< /Type /Pages /Kids [3 0 R " + kids + "] >>\nendobj\n";
  const size_t page = pdf.size();
  pdf += "3 0 obj\n<< /Type /Page /Contents 4 0 R /Resources << /Font << /F1 6 0 R >> >> >>\nendobj\n";
  const size_t content = pdf.size();
  pdf += "4 0 obj\n" + Stream("", "BT /F1 12 Tf (found) Tj ET") + "\nendobj\n";
  const size_t stream = pdf.size();
  pdf += "5 0 obj\n" +
         Stream(" /Type /ObjStm /N " + std::to_string(kCount) + " /First " + std::to_string(header.size()) +
                    " /Filter /FlateDecode",
                Deflate(header + body)) +
         "\nendobj\n";
  const size_t font = pdf.size();
  pdf += "6 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n";
  const size_t xref = pdf.size();
  // Rows of W [1 4 4]: type, offset or stream, generation or index.
  std::string rows;
  const auto row = [&rows](const int type, const size_t second, const size_t third) {
    rows += static_cast<char>(type);
    for (int shift = 24; shift >= 0; shift -= 8) {
      rows += static_cast<char>((second >> shift) & 255);
    }
    for (int shift = 24; shift >= 0; shift -= 8) {
      rows += static_cast<char>((third >> shift) & 255);
    }
  };
  row(0, 0, 0);
  for (const size_t offset : {catalog, pages, page, content, stream, font, xref}) {
    row(1, offset, 0);
  }
  for (int i = 0; i < kCount; ++i) {
    row(2, 5, 0); // all but object 100's index is wrong
  }
  pdf += "7 0 obj\n" +
         Stream(" /Type /XRef /Size " + std::to_string(100 + kCount) + " /Index [0 8 100 " + std::to_string(kCount) +
                    "] /W [1 4 4] /Root 1 0 R /Filter /FlateDecode",
                Deflate(rows)) +
         "\nendobj\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
  Quick([&pdf] { EXPECT_EQ(Text(PdfBlocks(pdf)), "found"); });
}

TEST(PdfTextTest, ArraysNestedInAContentStreamAreReadPastNotKept) {
  // 2000 arrays of 4096 numbers inside one TJ: eight million values, all once kept.
  std::string content = "BT /F1 12 Tf [(before) ";
  std::string inner = "[";
  for (int i = 0; i < 4096; ++i) {
    inner += "1 ";
  }
  inner += "] ";
  for (int i = 0; i < 2000; ++i) {
    content += inner;
  }
  content += "(after)] TJ ET";
  const std::vector<std::string> objects = Pages({content}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  Quick([&objects] { EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "beforeafter"); });
}

TEST(PdfTextTest, HugeNumbersInTheCrossReferencesAreClamped) {
  // A table whose first object number has 300 digits, and /Prev and /XRefStm far past the file: read past, not cast.
  const std::string huge(300, '9');
  std::vector<std::string> objects =
      Pages({"BT /F1 12 Tf (kept) Tj ET"}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  std::string pdf = BuildPdf(objects, " /Prev " + huge + " /XRefStm " + huge);
  const size_t xref = pdf.find("xref\n0 ");
  ASSERT_NE(xref, std::string::npos);
  pdf.insert(xref + 5, huge + " 1\n0000000000 00000 n \n");
  pdf.replace(pdf.rfind("startxref\n") + 10, std::string::npos, std::to_string(xref) + "\n%%EOF\n");
  EXPECT_EQ(Text(PdfBlocks(pdf)), "kept");
}

TEST(PdfTextTest, AFilterThatWritesNothingIsDecodedOnce) {
  // 8 MiB of spaces through ASCIIHexDecode (nothing written, so nothing spent), listed 200000 times in /Contents: each
  // listing walked the 8 MiB again. Now the stream is decoded once and its input charged as it is walked.
  std::vector<std::string> objects = Pages({"BT (a) Tj ET"}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  std::string list = "[4 0 R ";
  for (int i = 0; i < 200000; ++i) {
    list += "6 0 R ";
  }
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents " + list + "] >>";
  objects.push_back(Stream(" /Filter /ASCIIHexDecode", std::string(8u << 20, ' '))); // 6
  Quick([&objects] { EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "a"); });
}

TEST(PdfTextTest, ALongStringLookedUpOverAndOverIsNotCopiedEachTime) {
  // Object 6 is a 1 MiB string, listed 1.2 million times in /Contents (about as many as the value budget lets a page
  // list): each lookup copied the string out of the cache, 1.2 TiB in all (17 s in a release build, far longer under
  // sanitizers; 60 ms now).
  std::vector<std::string> objects = Pages({"BT (a) Tj ET"}, "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  std::string list = "[4 0 R ";
  for (int i = 0; i < 1200000; ++i) {
    list += "6 0 R ";
  }
  objects[2] = "<< /Type /Page /Parent 2 0 R /Contents " + list + "] >>";
  objects.push_back("(" + std::string(1u << 20, 'x') + ")"); // 6
  Quick([&objects] { EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))), "a"); });
}

TEST(PdfTextTest, CodesOfMixedLengthsAreSplitByTheirCodespaceRanges) {
  // One-byte codes 00-80, two-byte codes 8140-9FFC (a Shift-JIS-like CMap), and a three-byte range whose first byte
  // matches A0 but whose second byte never does: a code is the shortest range that holds all its bytes, else one byte.
  const std::string cmap =
      "/CIDInit /ProcSet findresource begin 12 dict begin begincmap\n"
      "3 begincodespacerange <00> <80> <8140> <9FFC> <A00000> <A00000> endcodespacerange\n"
      "4 beginbfchar <41> <0041> <8140> <3042> <9FFC> <3044> <A0> <0042> endbfchar\n"
      "endcmap CMapName currentdict /CMap defineresource pop end end";
  std::vector<std::string> objects =
      Pages({"BT /F1 10 Tf <41814041A0419FFC> Tj ET"},
            "<< /Type /Font /Subtype /Type0 /BaseFont /ABCDEF+Some /Encoding /Identity-H /ToUnicode 6 0 R >>");
  objects.push_back(Stream("", cmap));
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))),
            "A\xE3\x81\x82"
            "ABA\xE3\x81\x84");
}

// Chrome's PDFs (Skia) draw text in Type 3 fonts whose ToUnicode map names a CJK radical's code point where the glyph
// is the ideograph (the font maps both to one glyph): ⽤ U+2F64 for 用, ⼾ U+2F3E for 户, ⻚ U+2EDA for 页, a stroke ㇒
// U+31D2 for 丿. Read back they are the ideographs, in the forms of the catalog's /Lang (户 in Simplified Chinese, 戶
// by Unicode's table with no language).
TEST(PdfTextTest, ChromesRadicalCodePointsReadAsTheIdeographsOfTheDocumentsLanguage) {
  const std::string cmap =
      "/CIDInit /ProcSet findresource begin 12 dict begin begincmap\n"
      "1 begincodespacerange <00> <FF> endcodespacerange\n"
      "5 beginbfchar <01> <2F64> <02> <2F3E> <03> <2EDA> <04> <31D2> <05> <0041> endbfchar\n"
      "endcmap CMapName currentdict /CMap defineresource pop end end";
  const std::string type3 =
      "<< /Type /Font /Subtype /Type3 /FontBBox [0 0 1000 1000] /FontMatrix [0.001 0 0 0.001 0 "
      "0] /CharProcs << >> /Encoding << /Differences [1 /g1 /g2 /g3 /g4 /g5] >> /FirstChar 1 "
      "/LastChar 5 /Widths [1000 1000 1000 1000 1000] /ToUnicode 6 0 R >>";
  const auto read = [&](const std::string& catalog) {
    std::vector<std::string> objects = Pages({"BT /F1 10 Tf <0102030405> Tj ET"}, type3);
    objects[0] = catalog;
    objects.push_back(Stream("", cmap));
    return Text(PdfBlocks(BuildPdf(objects)));
  };
  EXPECT_EQ(read("<< /Type /Catalog /Pages 2 0 R /Lang (zh-CN) >>"), "用户页丿A");
  EXPECT_EQ(read("<< /Type /Catalog /Pages 2 0 R /Lang (ja) >>"), "用戸页丿A");
  EXPECT_EQ(read("<< /Type /Catalog /Pages 2 0 R >>"), "用戶页丿A") << "no language: Unicode's table";
}

// --- paragraphs (ir9) ----------------------------------------------------------------------------------------------

/** Courier-like: every character half an em wide, so a line of n characters at size 10 is 5n long. */
std::string HalfEmFont() {
  std::string widths;
  for (int i = 32; i <= 126; ++i) {
    widths += "500 ";
  }
  return "<< /Type /Font /Subtype /Type1 /BaseFont /Courier /FirstChar 32 /LastChar 126 /Widths [" + widths + "] >>";
}

/** `lines` at size 10 from (72, 700) down, each placed by its own Tm: {x, y, text}. */
std::string Placed(const std::vector<std::tuple<int, int, std::string>>& lines, const std::string& head = "") {
  std::string content = head + "BT /F1 10 Tf ";
  for (const auto& [x, y, text] : lines) {
    content += "1 0 0 1 " + std::to_string(x) + " " + std::to_string(y) + " Tm (" + text + ") Tj ";
  }
  return content + "ET";
}

TEST(PdfTextTest, AParagraphsLinesRunOnWhereTheyReachTheRightEdge) {
  // The first two lines end at the right edge (both reach it) and the next starts at the left at the usual step; the
  // third ends short. After a paragraph's gap, a short line keeps the line after it.
  const std::string content = Placed({{72, 700, "one two three four five six"},
                                      {72, 688, "seven eight nine ten eleven"},
                                      {72, 676, "twelve."},
                                      {72, 640, "A short line"},
                                      {72, 628, "next line here"}});
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({content}, HalfEmFont())))),
            "one two three four five six seven eight nine ten eleven twelve.\n\nA short line\nnext line here");
}

TEST(PdfTextTest, AHyphenJoinsWithNoSpaceAndAnIndentOrATablesGapKeepsTheLine) {
  const std::string content = Placed({{72, 700, "the answer is well-"},
                                      {72, 688, "known and it is the"},
                                      {92, 676, "next one"},
                                      {72, 664, "Name"},
                                      {152, 664, "Value"},
                                      {72, 652, "Alpha"},
                                      {152, 652, "One"}});
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({content}, HalfEmFont())))),
            "the answer is well-known and it is the\nnext one\nName Value\nAlpha One")
      << "an indented line starts a paragraph; a row with columns six em apart is a table's";
}

TEST(PdfTextTest, AFileThatTurnsItsPageOverHasItsLinesAndParagraphsRead) {
  // Chrome's: the page turned over (y down) and the text turned back (d = -1), so the next line has a larger y.
  const std::string content =
      "1 0 0 -1 0 792 cm BT /F1 10 Tf "
      "1 0 0 -1 72 100 Tm (one two three four five six) Tj "
      "1 0 0 -1 72 112 Tm (seven eight nine ten eleven) Tj "
      "1 0 0 -1 72 124 Tm (twelve.) Tj "
      "1 0 0 -1 72 160 Tm (A new paragraph.) Tj ET";
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(Pages({content}, HalfEmFont())))),
            "one two three four five six seven eight nine ten eleven twelve.\n\nA new paragraph.");
}

TEST(PdfTextTest, ChineseAndJapaneseRunOnWithNoSpace) {
  // One em a glyph: 中 文 。 あ A. Between two CJK characters and after full-width punctuation no space; between a
  // Latin word and Chinese one.
  const std::string cmap =
      "/CIDInit /ProcSet findresource begin 12 dict begin begincmap\n"
      "1 begincodespacerange <00> <FF> endcodespacerange\n"
      "5 beginbfchar <01> <4E2D> <02> <6587> <03> <3002> <04> <3042> <05> <0041> endbfchar\n"
      "endcmap CMapName currentdict /CMap defineresource pop end end";
  const std::string type3 =
      "<< /Type /Font /Subtype /Type3 /FontBBox [0 0 1000 1000] /FontMatrix [0.001 0 0 0.001 0 0] /CharProcs << >> "
      "/Encoding << /Differences [1 /g1 /g2 /g3 /g4 /g5] >> /FirstChar 1 /LastChar 5 "
      "/Widths [1000 1000 1000 1000 1000] /ToUnicode 6 0 R >>";
  const std::string content =
      "BT /F1 10 Tf 1 0 0 1 72 700 Tm <0102010201020104> Tj "
      "1 0 0 1 72 688 Tm <0401020102010203> Tj "
      "1 0 0 1 72 676 Tm <0505050505050505> Tj "
      "1 0 0 1 72 664 Tm <01> Tj ET";
  std::vector<std::string> objects = Pages({content}, type3);
  objects.push_back(Stream("", cmap));
  EXPECT_EQ(Text(PdfBlocks(BuildPdf(objects))),
            "中文中文中文中あ"
            "あ中文中文中文。"
            "AAAAAAAA 中");
}

} // namespace
} // namespace pp::dude::present
