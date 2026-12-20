#pragma once

#include "present/document/DocumentBlocks.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace pp::dude::present {

/** How deep open elements are followed (projects/in-app-reader IR005); deeper tags are ignored, their text kept. */
inline constexpr size_t kHtmlMaxOpenElements = 256;

/**
 * An HTML page read as a reader view (projects/in-app-reader IR009), in one pass with no tree kept: headings (h4 to h6
 * show as 3), paragraphs, line breaks (a Lines block), list items ("•" or their number), quotes, `pre` as code, a
 * table's rows as code with cells split by " | ", rules. White space is collapsed outside `pre`, and a space keeps a
 * heading's number label (a span that starts it) from its title, as the page's style would; character references
 * are decoded; a picture shows its `alt` text in brackets; a link keeps its words. `head`, scripts, styles, frames,
 * objects, forms' controls, SVG and MathML are dropped with their content; attributes are never kept. Nothing is
 * fetched and nothing runs. `text` is UTF-8 (DocumentTextOf). Empty when no text is left.
 */
std::vector<DocumentBlock> HtmlBlocks(std::string_view text);

/** `text` with its character references decoded, as the page's text is (an SVG figure's text and values too). */
std::string HtmlDecoded(std::string_view text);

/** Whether the page has a script (an empty reader view then says the page needs its scripts). */
bool HtmlHasScript(std::string_view text);

} // namespace pp::dude::present
