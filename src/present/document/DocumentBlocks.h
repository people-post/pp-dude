#pragma once

#include "present/document/Document.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pp::dude::present {

/** Inline styles (projects/in-app-reader IR010), bits of DocumentStyleRun::style. */
inline constexpr uint8_t kDocumentBold = 1;
inline constexpr uint8_t kDocumentItalic = 2;
inline constexpr uint8_t kDocumentCode = 4;

/** From byte `begin` of its text on, up to the next run's `begin` (or the end), the text is in `style`. */
struct DocumentStyleRun {
  uint32_t begin = 0;
  uint8_t style = 0;

  bool operator==(const DocumentStyleRun&) const = default;
};

/** The most runs one text keeps; past them the rest of the text is plain. */
inline constexpr size_t kDocumentMaxStyleRuns = 1024;

/**
 * Byte `at` of a text (each byte given in order, `at` never smaller than the last run's) is in `style`: a run starts
 * there when the style changes. A text that starts plain has no run at 0; at most kDocumentMaxStyleRuns.
 */
void AppendStyleRun(std::vector<DocumentStyleRun>& runs, uint32_t at, uint8_t style);
/** The runs of bytes `begin` to `end` of a text whose runs are `runs`, from 0. */
std::vector<DocumentStyleRun> StyleRunsIn(const std::vector<DocumentStyleRun>& runs, size_t begin, size_t end);
/** A table's cells at most; a larger one is shown as text (its rows as code). */
inline constexpr size_t kDocumentMaxTableCells = 4096;
/** A cell spans at most this many columns and rows. */
inline constexpr int kDocumentMaxCellSpan = 16;

/** One cell of a table block. */
struct DocumentCell {
  std::string text;
  std::vector<DocumentStyleRun> styles;
  bool header = false;
  int colspan = 1;
  int rowspan = 1;

  bool operator==(const DocumentCell&) const = default;
};

/**
 * One element of a figure (an inline `svg`, IR010), or a run of text inside its `text`: the figure's tree in document
 * order, each node under the nearest one before it that is less deep.
 */
struct DocumentFigureNode {
  /** An element of the figure allowlist (SvgFigure.h), a name with static storage; empty for text. */
  std::string_view name;
  /** 0 under the figure's own `svg`. */
  uint16_t depth = 0;
  /** Allowlisted attributes (names with static storage), each value read and written again by the reader. */
  std::vector<std::pair<std::string_view, std::string>> attributes;
  std::string text;

  bool operator==(const DocumentFigureNode&) const = default;
};

/** A figure the page draws (IR010): its user space, the size it is drawn at, and its allowlisted nodes. */
struct DocumentFigure {
  /** "x y width height", the figure's user space. */
  std::string view_box;
  /** Empty for the default (centred, whole). */
  std::string preserve_aspect_ratio;
  /** The size it is drawn at, in dp, capped (SvgFigure.h); a narrower page draws it smaller. */
  int width = 0;
  int height = 0;
  std::vector<DocumentFigureNode> nodes;

  bool operator==(const DocumentFigure&) const = default;
};

/** One block of a document as the page shows it, top to bottom. */
struct DocumentBlock {
  enum class Kind {
    Heading,   ///< `level` 1 to 3 (deeper Markdown headings show as 3)
    Paragraph, ///< wrapped prose: its lines were joined
    Lines,     ///< text whose line breaks are kept (a plain-text paragraph, a PDF page's lines)
    Item,      ///< a list item; `marker` is "•" or its number ("2.")
    Quote,
    Code,   ///< a fenced block or a table, line breaks and spaces kept
    Rule,   ///< a thematic break; between a PDF's pages too
    Table,  ///< `rows` of cells; `text` is the same rows as text, cells split by " | "
    Figure, ///< `figure`, drawn; `text` is its words, for a page that cannot draw it
  };
  Kind kind = Kind::Paragraph;
  int level = 0;
  std::string marker;
  std::string text;
  /** Where `text` is bold, italic or code; empty when it is all plain. */
  std::vector<DocumentStyleRun> styles;
  /** A table's rows, header cells marked, spans clamped (kDocumentMaxCellSpan); at most kDocumentMaxTableCells. */
  std::vector<std::vector<DocumentCell>> rows;
  /** A figure's nodes; empty for any other kind. */
  DocumentFigure figure;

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
 * never all of it. An item's or a heading's later parts are paragraphs; the styles go with their text. A long table is
 * cut between rows into tables (a row span stops at its part's end); a row longer than that alone is shown as text.
 * A table counts its cells too (kDocumentCellBytes each): a table of empty cells is no small block.
 */
inline constexpr size_t kDocumentBlockMaxBytes = 8 * 1024;
/** What a table's cell counts for beside its text, as the page lays out each one: at most 256 cells a block. */
inline constexpr size_t kDocumentCellBytes = 32;
/**
 * A block's size against kDocumentBlockMaxBytes: its text, and kDocumentCellBytes for each cell of a table. A figure
 * is never cut and counts as a whole block (kDocumentBlockMaxBytes).
 */
size_t DocumentBlockBytes(const DocumentBlock& block);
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
  /**
   * A simple view: the format holds more than the reader shows (HTML's look, a PDF's pages as drawn; IR007, IR009).
   * An attachment's page says so above its blocks (kDocumentSimpleViewLead), beside the offer of another app.
   */
  bool simple_view = false;
};

/** The note keys a page says with no blocks. */
inline constexpr const char* kDocumentEmptyNote = "document.empty";
inline constexpr const char* kDocumentPdfNoTextNote = "document.pdf_no_text";
inline constexpr const char* kDocumentHtmlNeedsScriptsNote = "document.html_needs_scripts";
inline constexpr const char* kDocumentTooLargeNote = "document.too_large";
inline constexpr const char* kDocumentUnreadableNote = "document.unreadable";
/** Said above a simple view's blocks (ReadDocument::simple_view): why it is simple, and what another app costs. */
inline constexpr const char* kDocumentSimpleViewLead = "document.simple_view";

/** `format`'s `bytes` read: its blocks, and with none the note that says why (a PDF with bytes has no text). */
ReadDocument ReadDocumentOf(std::string title, DocumentFormat format, std::string_view bytes);

} // namespace pp::dude::present
