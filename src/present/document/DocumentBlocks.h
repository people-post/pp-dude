#pragma once

#include "present/document/Document.h"

#include <cstddef>
#include <optional>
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

/**
 * The most text one block holds. A longer one (a text with no empty line, a long table, a dense PDF page) is cut into
 * blocks of the same kind, at a line break when there is one, else at a space, else between characters: the page
 * draws a long document a few blocks at a time (projects/in-app-reader, design § Long documents), and one block is
 * never all of it. An item's or a heading's later parts are paragraphs.
 */
inline constexpr size_t kDocumentBlockMaxBytes = 8 * 1024;
std::vector<DocumentBlock> SplitLongBlocks(std::vector<DocumentBlock> blocks);

/** `bytes` read as `format` says, long blocks cut (SplitLongBlocks); an empty result means there is nothing to show. */
std::vector<DocumentBlock> DocumentBlocksOf(DocumentFormat format, std::string_view bytes);

/** The chat message whose attachment a document was read from (projects/in-app-reader). */
struct DocumentSource {
  std::string thread_id;
  std::string message_id;

  bool operator==(const DocumentSource&) const = default;
};

/**
 * A document read into blocks: what a document page keeps as its route (projects/nav-stacks NV005) and shows again
 * without reading it again. An attachment's is read on a worker and its bytes dropped there (in-app-reader IR003).
 */
struct ReadDocument {
  std::string title;
  std::vector<DocumentBlock> blocks;
  /** With no blocks, the view text key of the note said instead (document.empty, document.too_large, ...). */
  std::string note_key;
  /** Read from a chat's attachment: popped at the lock (IR008), and "Open in another app" offered (IR002). */
  std::optional<DocumentSource> source;
};

/** The note keys a page says with no blocks. */
inline constexpr const char* kDocumentEmptyNote = "document.empty";
inline constexpr const char* kDocumentPdfNoTextNote = "document.pdf_no_text";
inline constexpr const char* kDocumentHtmlNeedsScriptsNote = "document.html_needs_scripts";
inline constexpr const char* kDocumentTooLargeNote = "document.too_large";
inline constexpr const char* kDocumentUnreadableNote = "document.unreadable";

/** `format`'s `bytes` read: its blocks, and with none the note that says why (a PDF with bytes has no text). */
ReadDocument ReadDocumentOf(std::string title, DocumentFormat format, std::string_view bytes);

} // namespace pp::dude::present
