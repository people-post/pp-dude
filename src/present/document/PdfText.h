#pragma once

#include "present/document/DocumentBlocks.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace pp::dude::present {

/** What PdfBlocks inflates at most, over all of a file's streams (a small file can inflate into a huge one). */
inline constexpr size_t kPdfMaxInflatedBytes = 64u * 1024u * 1024u;

/**
 * A PDF's text, simply: each content stream (plain or FlateDecode) that draws text gives a Lines block of its strings
 * (Tj, TJ, ' and "), a new line where the text moves down; a Rule goes between them, so usually between pages. No
 * layout, pictures or fonts: strings in a font's own two-byte codes, with no Unicode map read, are left out. Empty when
 * `bytes` is not a PDF or no text was found.
 */
std::vector<DocumentBlock> PdfBlocks(std::string_view bytes);

} // namespace pp::dude::present
