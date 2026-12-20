// A received file's reader and its bytes (projects/in-app-reader IR004, IR006): which files the app reads, the size
// limits known before anything is decrypted, and the bytes checked against the type (UTF-16 converted).
#include "present/document/DocumentBytes.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>

namespace pp::dude::present {
namespace {

TEST(DocumentBytesTest, TheSendersMimeThenTheNamePickTheReader) {
  EXPECT_EQ(ReadableDocumentFormat("application/pdf", "x.bin"), DocumentFormat::Pdf);
  EXPECT_EQ(ReadableDocumentFormat("text/markdown; charset=utf-8", ""), DocumentFormat::Markdown);
  EXPECT_EQ(ReadableDocumentFormat("TEXT/PLAIN", "a"), DocumentFormat::Text);
  EXPECT_EQ(ReadableDocumentFormat("text/plain", "notes.md"), DocumentFormat::Text) << "the mime comes first";
  EXPECT_EQ(ReadableDocumentFormat("application/octet-stream", "Paper.PDF"), DocumentFormat::Pdf);
  EXPECT_EQ(ReadableDocumentFormat("application/octet-stream", "README.markdown"), DocumentFormat::Markdown);
  EXPECT_EQ(ReadableDocumentFormat("", "todo.txt"), DocumentFormat::Text);
  EXPECT_EQ(ReadableDocumentFormat("text/html; charset=utf-8", ""), DocumentFormat::Html);
  EXPECT_EQ(ReadableDocumentFormat("application/xhtml+xml", "x"), DocumentFormat::Html);
  EXPECT_EQ(ReadableDocumentFormat("application/octet-stream", "Saved Page.HTM"), DocumentFormat::Html);
  EXPECT_EQ(ReadableDocumentFormat("", "page.xhtml"), DocumentFormat::Html);
  EXPECT_EQ(DocumentReadLimit(DocumentFormat::Html), kTextReadLimitBytes);
  EXPECT_FALSE(ReadableDocumentFormat("application/zip", "a.zip"));
  EXPECT_FALSE(ReadableDocumentFormat("application/octet-stream", "Makefile"));
}

TEST(DocumentBytesTest, LimitsAreCheckedFromTheDeclaredAndTheStoredSize) {
  EXPECT_FALSE(OverDocumentReadLimit(DocumentFormat::Text, kTextReadLimitBytes, kTextReadLimitBytes));
  EXPECT_TRUE(OverDocumentReadLimit(DocumentFormat::Text, kTextReadLimitBytes + 1, 0)) << "the sender's word";
  EXPECT_FALSE(OverDocumentReadLimit(DocumentFormat::Markdown, 10, kTextReadLimitBytes + kReadStoredOverheadSlack))
      << "the encrypted copy is a little larger";
  EXPECT_TRUE(OverDocumentReadLimit(DocumentFormat::Markdown, 10, kTextReadLimitBytes + kReadStoredOverheadSlack + 1))
      << "a 2 GB file declared small is refused before it is read";
  EXPECT_FALSE(OverDocumentReadLimit(DocumentFormat::Pdf, kPdfReadLimitBytes, 0));
  EXPECT_TRUE(OverDocumentReadLimit(DocumentFormat::Pdf, kPdfReadLimitBytes + 1, 0));
}

TEST(DocumentBytesTest, APdfHasItsHeaderWithinItsFirstKilobyte) {
  EXPECT_TRUE(DocumentTextOf(DocumentFormat::Pdf, "%PDF-1.7\n"));
  EXPECT_TRUE(DocumentTextOf(DocumentFormat::Pdf, std::string(1019, ' ') + "%PDF-1.4"));
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Pdf, std::string(1024, ' ') + "%PDF-1.4"));
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Pdf, "PK\x03\x04 a zip named .pdf"));
}

TEST(DocumentBytesTest, TextIsCleanUtf8AndItsByteOrderMarkIsTakenOff) {
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Text, "caf\xC3\xA9"), std::optional<std::string>("caf\xC3\xA9"));
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Markdown, "\xEF\xBB\xBF# Title"), std::optional<std::string>("# Title"));
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Text, ""), std::optional<std::string>(""));
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, std::string("a\0b", 3))) << "a NUL: not text";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, "\xFF\xD8\xFF\xE0 a jpeg named .txt"));
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, "\xC0\xAF")) << "an overlong form";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, "\xED\xA0\x80")) << "a surrogate";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, "cut \xE2\x82")) << "cut inside a character";
}

// HTML that is not UTF-8 (IR009): windows-1252 when the page names it, a subset of it, or nothing, as browsers read it;
// a page in another encoding is not read, and text keeps its strict check.
TEST(DocumentBytesTest, HtmlThatIsNotUtf8IsReadAsWindows1252UnlessItNamesAnotherEncoding) {
  const std::string latin = "<meta charset=\"windows-1252\"><p>Caf\xE9 \x93hi\x94 \x80</p>";
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Html, latin),
            "<meta charset=\"windows-1252\"><p>Caf\u00E9 \u201Chi\u201D \u20AC</p>");
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Html, "<p>na\xEFve</p>"), "<p>na\u00EFve</p>") << "no encoding named";
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Html,
                           "<meta http-equiv=\"Content-Type\" content=\"text/html; charset=ISO-8859-1\">\xE9"),
            "<meta http-equiv=\"Content-Type\" content=\"text/html; charset=ISO-8859-1\">\u00E9");
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Html, "<meta charset=\"iso-8859-1\"><p>caf\u00E9</p>"),
            "<meta charset=\"iso-8859-1\"><p>caf\u00E9</p>")
      << "bytes that are UTF-8 are read as UTF-8 whatever the page says";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Html, "<meta charset=\"shift_jis\"><p>\x82\xA0</p>"))
      << "an encoding the reader lacks is unreadable";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Html, std::string("<p>a\0\xE9</p>", 10)));
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, "caf\xE9")) << "text stays strict";
}

TEST(DocumentBytesTest, Utf16AfterItsByteOrderMarkIsConverted) {
  // "hé😀" as Notepad saves it, little and big endian.
  const std::string le(
      "\xFF\xFE"
      "h\0"
      "\xE9\0"
      "\x3D\xD8\x00\xDE",
      10);
  const std::string be(
      "\xFE\xFF"
      "\0h"
      "\0\xE9"
      "\xD8\x3D\xDE\x00",
      10);
  const std::string utf8 = "h\xC3\xA9\xF0\x9F\x98\x80";
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Text, le), std::optional<std::string>(utf8));
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Markdown, be), std::optional<std::string>(utf8));
  EXPECT_EQ(DocumentTextOf(DocumentFormat::Text, std::string("\xFF\xFE\x00\xD8"
                                                             "a\0",
                                                             6)),
            std::optional<std::string>("\xEF\xBF\xBD"
                                       "a"))
      << "an unpaired surrogate is U+FFFD";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, std::string("\xFF\xFE"
                                                                "a\0\0\0",
                                                                6)))
      << "a NUL";
  EXPECT_FALSE(DocumentTextOf(DocumentFormat::Text, std::string("\xFF\xFE"
                                                                "a\0b",
                                                                5)))
      << "an odd last byte";
}

} // namespace
} // namespace pp::dude::present
