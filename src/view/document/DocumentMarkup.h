#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pp::dude::view {

/** Inline styles of a document's text (projects/in-app-reader IR010): bits of StyleRun::style, as present's. */
inline constexpr uint8_t kTextBold = 1;
inline constexpr uint8_t kTextItalic = 2;
inline constexpr uint8_t kTextCode = 4;

/** From byte `begin` of its text on, up to the next run's `begin` (or the end), the text is in `style`. */
struct StyleRun {
  uint32_t begin = 0;
  uint8_t style = 0;

  bool operator==(const StyleRun&) const = default;
};

/**
 * What a table's cell counts for beside its text when the page sizes its window (DocumentWindow's chunks), as each one
 * is laid out: present's kDocumentCellBytes.
 */
inline constexpr size_t kTableCellBytes = 32;

/** One cell of a table block. */
struct TableCell {
  std::string text;
  std::vector<StyleRun> styles;
  bool header = false;
  int colspan = 1;
  int rowspan = 1;

  bool operator==(const TableCell&) const = default;
};

/**
 * The markup the document page draws for a block's styled text or table (projects/in-app-reader IR010): the app writes
 * every element, and every byte of the document's text is escaped (EscapeRml, braces too), so a document never adds
 * an element, an attribute or a binding. Runs out of order or past the text are ignored; spans are clamped to 1..16.
 * A table's columns share its width by their longest texts (`col` widths), not alike: a short column keeps its text on
 * one line, the others share the rest.
 */
std::string StyledTextMarkup(std::string_view text, const std::vector<StyleRun>& styles);
std::string TableMarkup(const std::vector<std::vector<TableCell>>& rows);

/** One node of a figure as present's reader kept it (SvgFigure.h): names from its allowlist, empty for text. */
struct FigureNode {
  std::string_view name;
  uint16_t depth = 0;
  std::vector<std::pair<std::string_view, std::string>> attributes;
  std::string text;

  bool operator==(const FigureNode&) const = default;
};

/** A figure (an inline `svg` of an HTML file, IR010): its user space, the size it is drawn at in dp, its nodes. */
struct Figure {
  std::string view_box;
  std::string preserve_aspect_ratio;
  int width = 0;
  int height = 0;
  std::vector<FigureNode> nodes;

  bool operator==(const Figure&) const = default;
};

/**
 * The families a figure's text is drawn in, the app's fonts as the figure renderer has them (present/document,
 * DocumentPages.cpp): Inter, and for a text with a character of three UTF-8 bytes or more (CJK and the like) Noto
 * Sans SC.
 */
inline constexpr const char* kFigureFamily = "pp-figure";
inline constexpr const char* kFigureCjkFamily = "pp-figure-cjk";

/**
 * The markup the page draws for a figure: an `svg` of the app's (class `document-figure`, the figure's size and view
 * box), holding the figure's nodes as elements of their names, every value and text escaped (EscapeRml, braces too);
 * each `text` names the app's family. A node deeper than the one before it by more than one is taken as one deeper.
 * Empty when the figure has nothing to draw, or a name is not one an allowlist could hold (a letter, then letters,
 * digits and '-').
 */
std::string FigureMarkup(const Figure& figure);

} // namespace pp::dude::view
