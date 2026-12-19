#pragma once

#include <string>
#include <string_view>

namespace pp::dude::present {

/** How a document's bytes are read for showing (DocumentBlocks). */
enum class DocumentFormat {
  Text,     ///< plain text: paragraphs at blank lines, line breaks kept
  Markdown, ///< headings, paragraphs, lists, quotes, code blocks, rules; inline marks taken off
  Pdf,      ///< the text of its pages (PdfText), no pictures or layout
};

/** By the file name's extension: .md / .markdown are Markdown, .pdf is PDF, anything else is text. */
DocumentFormat DocumentFormatOfName(std::string_view file_name);

/**
 * A file to show on a document page (DocumentPages): its title in the bar, how to read it, and its bytes. The page
 * keeps it as its route (projects/nav-stacks NV005), so a page shown again reads it again.
 */
struct Document {
  std::string title;
  DocumentFormat format = DocumentFormat::Text;
  std::string bytes;
};

} // namespace pp::dude::present
