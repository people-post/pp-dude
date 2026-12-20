#pragma once

#include "present/document/DocumentBlocks.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace pp::dude::present {

/** What PdfBlocks decodes at most, over all of a file's streams (a small file can inflate into a huge one). */
inline constexpr size_t kPdfMaxInflatedBytes = 64u * 1024u * 1024u;

/** A PDF's text as read (PdfReadText). */
struct PdfText {
  /** A Lines block per paragraph of each page that has text, a Rule between pages. */
  std::vector<DocumentBlock> blocks;
  /** The file is encrypted (even with an empty password): not read (projects/in-app-reader, design § PDF). */
  bool encrypted = false;
};

/**
 * A PDF's text, page by page (projects/in-app-reader, design § PDF): the pages in the page tree's order (through the
 * cross-reference tables or streams and object streams, or a scan of the file where those are broken), each page's
 * content streams and the forms it draws, strings read through their fonts (ToUnicode maps, the standard encodings and
 * Differences), a line where the text moves to another line and a space where it skips ahead, a paragraph's lines
 * joined again where the text runs on (design § PDF). Filters: Flate, LZW (with predictors), ASCII85, ASCIIHex,
 * RunLength. No layout beyond line order, no pictures. A file with no page tree has its content streams read in file
 * order. Bounded for any input (IR005).
 */
PdfText PdfReadText(std::string_view bytes);

/** PdfReadText's blocks; empty when `bytes` is not a PDF, is encrypted, or has no text. */
std::vector<DocumentBlock> PdfBlocks(std::string_view bytes);

} // namespace pp::dude::present
