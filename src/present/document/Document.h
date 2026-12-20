#pragma once

#include <string>
#include <string_view>

namespace pp::dude::present {

/** How a document's bytes are read for showing (DocumentBlocks). */
enum class DocumentFormat {
  Text,     ///< plain text: paragraphs at blank lines, line breaks kept
  Markdown, ///< headings, paragraphs, lists, quotes, code blocks, rules; inline marks taken off
  Pdf,      ///< the text of its pages (PdfText), no pictures or layout
  Html,     ///< a reader view (HtmlText): its text and structure, no layout, nothing run or fetched
};

/** By the file name's extension: .md / .markdown are Markdown, .pdf is PDF, .html / .htm / .xhtml HTML, else text. */
DocumentFormat DocumentFormatOfName(std::string_view file_name);

/**
 * A file to show on a document page (DocumentPages): its title in the bar, how to read it, and its bytes. The page
 * reads it once and keeps the blocks (ReadDocument), not the bytes.
 */
struct Document {
  std::string title;
  DocumentFormat format = DocumentFormat::Text;
  std::string bytes;
};

} // namespace pp::dude::present
