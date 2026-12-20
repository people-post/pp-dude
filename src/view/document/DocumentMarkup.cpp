#include "view/document/DocumentMarkup.h"

#include "view/RmlEscape.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace pp::dude::view {

namespace {

constexpr int kMaxSpan = 16;
/** Columns weighed at most; a wider table's columns share alike. */
constexpr size_t kMaxWeighedColumns = 64;
/** A column's share, in ems of its longest text: at least this... */
constexpr float kMinColumnEms = 3.f;
/** ...and at most this (a long text wraps rather than taking the table). */
constexpr float kMaxColumnEms = 16.f;
/** A column whose longest text is at most this long keeps it on one line... */
constexpr float kShortColumnEms = 6.f;
/** ...while those columns together are at most this wide (a phone's page is about 25). */
constexpr float kShortColumnsEms = 14.f;
/**
 * A short column's width over its text: the width holds the cell's padding (`.document-cell`, 16dp, about 1.15 ems of
 * its 14dp text) and a little to spare, as the estimate is a guess.
 */
constexpr float kCellSpareEms = 1.4f;

/** About how wide `text` is in ems on a line: a wide character (CJK, kana, hangul, full-width) 1, others half. */
float Ems(const std::string_view text) {
  float ems = 0.f;
  for (size_t k = 0; k < text.size();) {
    const auto lead = static_cast<unsigned char>(text[k]);
    const size_t length = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    // U+1100 and up begin with E1 or more: in a document, mostly the wide scripts.
    ems += length >= 3 ? 1.f : 0.55f;
    k += length;
  }
  return ems;
}

/**
 * Each column's longest text, in ems, of a cell that spans it alone; row and column spans are followed to find each
 * cell's column. Empty when there are fewer than two columns or more than kMaxWeighedColumns.
 */
std::vector<float> ColumnEms(const std::vector<std::vector<TableCell>>& rows) {
  std::vector<float> widest;
  std::vector<int> busy; // per column: the rows a span from above still holds
  for (const std::vector<TableCell>& row : rows) {
    size_t column = 0;
    for (const TableCell& cell : row) {
      while (column < busy.size() && busy[column] > 0) {
        ++column;
      }
      const auto colspan = static_cast<size_t>(std::clamp(cell.colspan, 1, kMaxSpan));
      const int rowspan = std::clamp(cell.rowspan, 1, kMaxSpan);
      if (column + colspan > kMaxWeighedColumns) {
        return {};
      }
      if (busy.size() < column + colspan) {
        busy.resize(column + colspan, 0);
        widest.resize(column + colspan, 0.f);
      }
      if (colspan == 1) {
        widest[column] = std::max(widest[column], Ems(cell.text));
      }
      for (size_t k = 0; k < colspan; ++k) {
        busy[column + k] = rowspan;
      }
      column += colspan;
    }
    for (int& left : busy) {
      left = std::max(0, left - 1);
    }
  }
  if (widest.size() < 2) {
    return {};
  }
  return widest;
}

/**
 * The `col` elements for a table (the engine shares auto columns alike): short columns (kShortColumnEms) as wide as
 * their text while they fit together (kShortColumnsEms), the others sharing the rest by their longest texts, clamped
 * to kMinColumnEms..kMaxColumnEms (a width of 100% or more is a flexible share to the engine: 250% is two and a half
 * of 100%'s).
 */
std::string ColumnsMarkup(const std::vector<std::vector<TableCell>>& rows) {
  const std::vector<float> ems = ColumnEms(rows);
  float short_ems = 0.f;
  bool any_long = false;
  for (const float width : ems) {
    if (width <= kShortColumnEms) {
      short_ems += std::max(width, 1.f);
    } else {
      any_long = true;
    }
  }
  const bool fix_short = any_long && short_ems <= kShortColumnsEms;
  std::string out;
  for (const float width : ems) {
    if (fix_short && width <= kShortColumnEms) {
      const int tenths = static_cast<int>(std::ceil((std::max(width, 1.f) + kCellSpareEms) * 10.f));
      out += "<col style=\"width: " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + "em\"></col>";
    } else {
      const int share = static_cast<int>(std::clamp(width, kMinColumnEms, kMaxColumnEms) * 100.f);
      out += "<col style=\"width: " + std::to_string(share) + "%\"></col>";
    }
  }
  return out;
}

void OpenStyle(std::string& out, const uint8_t style) {
  out += "<span class=\"";
  const char* sep = "";
  if (style & kTextBold) {
    out += "document-bold";
    sep = " ";
  }
  if (style & kTextItalic) {
    out += sep;
    out += "document-italic";
    sep = " ";
  }
  if (style & kTextCode) {
    out += sep;
    out += "document-code";
  }
  out += "\">";
}

void AppendStyled(std::string& out, const std::string_view text, const std::vector<StyleRun>& styles) {
  size_t at = 0;
  uint8_t style = 0;
  auto emit = [&](const size_t end) {
    if (end <= at) {
      return;
    }
    const uint8_t shown = style & (kTextBold | kTextItalic | kTextCode);
    if (shown != 0) {
      OpenStyle(out, shown);
    }
    out += EscapeRml(text.substr(at, end - at));
    if (shown != 0) {
      out += "</span>";
    }
    at = end;
  };
  for (const StyleRun& run : styles) {
    if (run.begin < at || run.begin > text.size()) {
      continue;
    }
    emit(run.begin);
    style = run.style;
  }
  emit(text.size());
}

void AppendSpan(std::string& out, const char* name, const int span) {
  const int clamped = std::clamp(span, 1, kMaxSpan);
  if (clamped > 1) {
    out += ' ';
    out += name;
    out += "=\"";
    out += std::to_string(clamped);
    out += '"';
  }
}

} // namespace

std::string StyledTextMarkup(const std::string_view text, const std::vector<StyleRun>& styles) {
  std::string out;
  out.reserve(text.size() + text.size() / 8);
  AppendStyled(out, text, styles);
  return out;
}

std::string TableMarkup(const std::vector<std::vector<TableCell>>& rows) {
  std::string out = "<table class=\"document-table\">";
  out += ColumnsMarkup(rows);
  for (const std::vector<TableCell>& row : rows) {
    out += "<tr>";
    for (const TableCell& cell : row) {
      out += cell.header ? "<td class=\"document-cell document-cell--head\"" : "<td class=\"document-cell\"";
      AppendSpan(out, "colspan", cell.colspan);
      AppendSpan(out, "rowspan", cell.rowspan);
      out += '>';
      AppendStyled(out, cell.text, cell.styles);
      out += "</td>";
    }
    out += "</tr>";
  }
  out += "</table>";
  return out;
}

namespace {

/** A name the figure may write: an ASCII letter, then up to 31 letters, digits and '-' (the allowlist's are such). */
bool IsFigureName(const std::string_view name) {
  const auto letter = [](const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
  return !name.empty() && name.size() <= 32 && letter(name.front()) &&
         std::all_of(name.begin(), name.end(),
                     [&letter](const char c) { return letter(c) || (c >= '0' && c <= '9') || c == '-'; });
}

/** Whether the text under the `text` at `at` has a character of three UTF-8 bytes or more. */
bool HasWideText(const std::vector<FigureNode>& nodes, const size_t at) {
  for (size_t k = at + 1; k < nodes.size() && nodes[k].depth > nodes[at].depth; ++k) {
    if (std::any_of(nodes[k].text.begin(), nodes[k].text.end(),
                    [](const char c) { return static_cast<unsigned char>(c) >= 0xE0; })) {
      return true;
    }
  }
  return false;
}

} // namespace

std::string FigureMarkup(const Figure& figure) {
  if (figure.nodes.empty() || figure.width <= 0 || figure.height <= 0) {
    return {};
  }
  std::string out = "<svg class=\"document-figure\" width=\"" + std::to_string(figure.width) + "\" height=\"" +
                    std::to_string(figure.height) + "\" viewBox=\"" + EscapeRml(figure.view_box) + "\"";
  if (!figure.preserve_aspect_ratio.empty()) {
    out += " preserveAspectRatio=\"" + EscapeRml(figure.preserve_aspect_ratio) + "\"";
  }
  out += ">";
  std::vector<std::string_view> open;
  const auto close_to = [&out, &open](const size_t depth) {
    while (open.size() > depth) {
      out += "</" + std::string(open.back()) + ">";
      open.pop_back();
    }
  };
  for (size_t k = 0; k < figure.nodes.size(); ++k) {
    const FigureNode& node = figure.nodes[k];
    close_to(std::min<size_t>(node.depth, open.size()));
    if (node.name.empty()) {
      out += EscapeRml(node.text);
      continue;
    }
    if (!IsFigureName(node.name)) {
      return {};
    }
    out += "<" + std::string(node.name);
    for (const auto& [name, value] : node.attributes) {
      if (!IsFigureName(name) || name == "font-family") {
        return {};
      }
      out += " " + std::string(name) + "=\"" + EscapeRml(value) + "\"";
    }
    if (node.name == "text") {
      out += std::string(" font-family=\"") + (HasWideText(figure.nodes, k) ? kFigureCjkFamily : kFigureFamily) + "\"";
    }
    out += ">";
    open.push_back(node.name);
  }
  close_to(0);
  out += "</svg>";
  return out;
}

} // namespace pp::dude::view
