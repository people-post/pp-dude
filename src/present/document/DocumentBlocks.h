#pragma once

#include "present/document/Document.h"

#include <string>
#include <string_view>
#include <vector>

namespace pp::dude::present {

/** One block of a document as the page shows it, top to bottom. */
struct DocumentBlock {
  enum class Kind {
    Heading,   ///< `level` 1 to 3 (deeper Markdown headings show as 3)
    Paragraph, ///< wrapped prose: its lines were joined
    Lines,     ///< text whose line breaks are kept (a plain-text paragraph, a PDF page's lines)
    Item,      ///< a list item; `marker` is "•" or its number ("2.")
    Quote,
    Code, ///< a fenced block or a table, line breaks and spaces kept
    Rule, ///< a thematic break; between a PDF's pages too
  };
  Kind kind = Kind::Paragraph;
  int level = 0;
  std::string marker;
  std::string text;

  bool operator==(const DocumentBlock&) const = default;
};

/** Plain text: a Lines block per paragraph (split at blank lines). */
std::vector<DocumentBlock> TextBlocks(std::string_view text);

/**
 * Markdown, simply: ATX headings, paragraphs (soft line breaks joined), bullet and numbered items, quotes, fenced code,
 * tables (kept as code), thematic breaks. HTML comments are dropped; `**`, `__`, backticks and link and image syntax
 * are taken off the text (a link keeps its words). No nesting: an indented item is an item.
 */
std::vector<DocumentBlock> MarkdownBlocks(std::string_view text);

/** `bytes` read as `format` says; an empty result means there is nothing to show. */
std::vector<DocumentBlock> DocumentBlocksOf(DocumentFormat format, std::string_view bytes);

} // namespace pp::dude::present
