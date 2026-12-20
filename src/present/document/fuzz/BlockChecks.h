#pragma once

// What every reader's blocks keep, checked on each fuzz input (a broken one traps, which libFuzzer reports): style runs
// inside their text, in order, each a change, at most kDocumentMaxStyleRuns; a table's cells at most
// kDocumentMaxTableCells, spans 1..kDocumentMaxCellSpan; after SplitLongBlocks no block over kDocumentBlockMaxBytes,
// its cells counted (DocumentBlockBytes).
// And IR010 itself: the markup the page draws for a styled text or a table (view's DocumentMarkup) holds no brace, and
// with the app's own tags taken out and its entities decoded it is the document's text again, byte for byte. A figure
// keeps its bounds (SvgFigure.h), only the allowlist's names, no href, style, class, event or font-family attribute and
// no url() but its own #id; its markup's tags are well formed with every value escaped, and its text is the figure's.

#include "present/document/DocumentBlocks.h"
#include "present/document/SvgFigure.h"
#include "view/document/DocumentMarkup.h"

#include <string>
#include <string_view>
#include <vector>

namespace pp::dude::present::fuzz {

inline void Check(const bool ok) {
  if (!ok) {
    __builtin_trap();
  }
}

inline void CheckRuns(const std::vector<DocumentStyleRun>& runs, const std::string& text) {
  Check(runs.size() <= kDocumentMaxStyleRuns);
  uint8_t style = 0;
  for (size_t k = 0; k < runs.size(); ++k) {
    Check(runs[k].begin < text.size());
    Check(k == 0 || runs[k].begin > runs[k - 1].begin);
    Check(runs[k].style != style);
    Check((runs[k].style & ~(kDocumentBold | kDocumentItalic | kDocumentCode)) == 0);
    style = runs[k].style;
  }
}

inline std::vector<view::StyleRun> ViewRuns(const std::vector<DocumentStyleRun>& runs) {
  std::vector<view::StyleRun> out;
  for (const DocumentStyleRun& run : runs) {
    out.push_back({run.begin, run.style});
  }
  return out;
}

/** The text of the page's markup: tags out, entities decoded; empty with a trap if it is not the app's markup. */
inline std::string TextOfMarkup(const std::string_view markup) {
  std::string text;
  for (size_t k = 0; k < markup.size(); ++k) {
    const char c = markup[k];
    Check(c != '{' && c != '}' && c != '"' && c != '>');
    if (c == '<') {
      const size_t end = markup.find('>', k);
      Check(end != std::string_view::npos);
      k = end;
    } else if (c == '&') {
      static constexpr std::string_view kEntities[][2] = {{"&amp;", "&"},   {"&lt;", "<"},   {"&gt;", ">"},
                                                          {"&quot;", "\""}, {"&#123;", "{"}, {"&#125;", "}"}};
      bool known = false;
      for (const auto& [entity, character] : kEntities) {
        if (markup.substr(k, entity.size()) == entity) {
          text += character;
          k += entity.size() - 1;
          known = true;
          break;
        }
      }
      Check(known);
    } else {
      text += c;
    }
  }
  return text;
}

/** The text of a figure's markup: its tags checked (a name, then name="escaped value" pairs), entities decoded. */
inline std::string TextOfFigureMarkup(const std::string_view markup) {
  std::string text;
  for (size_t k = 0; k < markup.size(); ++k) {
    const char c = markup[k];
    Check(c != '{' && c != '}' && c != '"' && c != '>');
    if (c == '<') {
      const size_t end = markup.find('>', k);
      Check(end != std::string_view::npos);
      std::string_view tag = markup.substr(k + 1, end - k - 1);
      if (!tag.empty() && tag.front() == '/') {
        tag.remove_prefix(1);
      }
      size_t at = 0;
      bool name = true;
      while (at < tag.size()) {
        const size_t name_end = tag.find_first_of(" =", at);
        const std::string_view word = tag.substr(at, name_end == std::string_view::npos ? tag.npos : name_end - at);
        Check(!word.empty());
        Check((word[0] >= 'a' && word[0] <= 'z') || (word[0] >= 'A' && word[0] <= 'Z'));
        for (const char w : word) {
          Check((w >= 'a' && w <= 'z') || (w >= 'A' && w <= 'Z') || (w >= '0' && w <= '9') || w == '-');
        }
        at += word.size();
        if (name) {
          name = false;
        } else {
          Check(tag.substr(at, 2) == "=\"");
          const size_t close = tag.find('"', at + 2);
          Check(close != std::string_view::npos);
          for (const char v : tag.substr(at + 2, close - at - 2)) {
            Check(v != '<' && v != '>' && v != '{' && v != '}');
          }
          at = close + 1;
        }
        if (at < tag.size()) {
          Check(tag[at] == ' ');
          ++at;
        }
      }
      k = end;
    } else if (c == '&') {
      static constexpr std::string_view kEntities[][2] = {{"&amp;", "&"},   {"&lt;", "<"},   {"&gt;", ">"},
                                                          {"&quot;", "\""}, {"&#123;", "{"}, {"&#125;", "}"}};
      bool known = false;
      for (const auto& [entity, character] : kEntities) {
        if (markup.substr(k, entity.size()) == entity) {
          text += character;
          k += entity.size() - 1;
          known = true;
          break;
        }
      }
      Check(known);
    } else {
      text += c;
    }
  }
  return text;
}

inline view::Figure ViewFigure(const DocumentFigure& figure) {
  view::Figure out{figure.view_box, figure.preserve_aspect_ratio, figure.width, figure.height, {}};
  for (const DocumentFigureNode& node : figure.nodes) {
    out.nodes.push_back({node.name, node.depth, node.attributes, node.text});
  }
  return out;
}

inline void CheckFigure(const DocumentFigure& figure) {
  static constexpr std::string_view kNames[] = {
      "g",    "defs",  "path",           "rect",           "circle", "ellipse", "line",    "polyline",
      "text", "tspan", "linearGradient", "radialGradient", "stop",   "marker",  "pattern", "polygon"};
  Check(!figure.nodes.empty() && figure.nodes.size() <= kSvgFigureMaxNodes);
  Check(figure.width >= 1 && figure.width <= kSvgFigureMaxSide && figure.height >= 1 &&
        figure.height <= kSvgFigureMaxSide);
  size_t text_bytes = 0;
  std::string texts;
  for (const DocumentFigureNode& node : figure.nodes) {
    Check(node.depth <= kSvgFigureMaxDepth);
    if (node.name.empty()) {
      Check(node.attributes.empty());
      text_bytes += node.text.size();
      texts += node.text;
      continue;
    }
    Check(node.text.empty());
    bool known = false;
    for (const std::string_view name : kNames) {
      known = known || node.name == name;
    }
    Check(known);
    for (const auto& [name, value] : node.attributes) {
      Check(name != "href" && name != "style" && name != "class" && name != "font-family" && name.substr(0, 2) != "on");
      for (size_t at = value.find("url("); at != std::string::npos; at = value.find("url(", at + 1)) {
        Check(value.size() > at + 4 && value[at + 4] == '#');
      }
    }
  }
  Check(text_bytes <= kSvgFigureMaxTextBytes);
  const std::string markup = view::FigureMarkup(ViewFigure(figure));
  Check(!markup.empty());
  Check(TextOfFigureMarkup(markup) == texts);
}

inline void CheckBlock(const DocumentBlock& block) {
  CheckRuns(block.styles, block.text);
  if (!block.styles.empty()) {
    Check(TextOfMarkup(view::StyledTextMarkup(block.text, ViewRuns(block.styles))) == block.text);
  }
  Check(block.rows.empty() || block.kind == DocumentBlock::Kind::Table);
  Check(block.figure.nodes.empty() == (block.kind != DocumentBlock::Kind::Figure));
  if (block.kind == DocumentBlock::Kind::Figure) {
    CheckFigure(block.figure);
    Check(block.text == FigureWords(block.figure));
  }
  size_t cells = 0;
  std::vector<std::vector<view::TableCell>> table;
  std::string texts;
  for (const std::vector<DocumentCell>& row : block.rows) {
    std::vector<view::TableCell>& out = table.emplace_back();
    for (const DocumentCell& cell : row) {
      ++cells;
      Check(cell.colspan >= 1 && cell.colspan <= kDocumentMaxCellSpan);
      Check(cell.rowspan >= 1 && cell.rowspan <= kDocumentMaxCellSpan);
      CheckRuns(cell.styles, cell.text);
      out.push_back({cell.text, ViewRuns(cell.styles), cell.header, cell.colspan, cell.rowspan});
      texts += cell.text;
    }
  }
  Check(cells <= kDocumentMaxTableCells);
  if (!table.empty()) {
    Check(TextOfMarkup(view::TableMarkup(table)) == texts);
  }
}

/** The reader's blocks, then the page's: SplitLongBlocks of them. */
inline void CheckBlocks(std::vector<DocumentBlock> blocks) {
  for (const DocumentBlock& block : blocks) {
    CheckBlock(block);
  }
  for (const DocumentBlock& block : SplitLongBlocks(std::move(blocks))) {
    CheckBlock(block);
    Check(DocumentBlockBytes(block) <= kDocumentBlockMaxBytes); // at most 256 cells a block
  }
}

} // namespace pp::dude::present::fuzz
