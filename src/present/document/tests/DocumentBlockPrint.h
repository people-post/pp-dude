#pragma once

// gtest's printer for the reader's blocks (found by ADL): a failed comparison shows text, styles and cells, not bytes.

#include "present/document/DocumentBlocks.h"

#include <ostream>
#include <string>
#include <vector>

namespace pp::dude::present {

/** At most 80 bytes of a text, and its size when it is longer. */
inline void PrintText(const std::string& text, std::ostream* os) {
  *os << '"' << text.substr(0, 80) << '"';
  if (text.size() > 80) {
    *os << "... (" << text.size() << " bytes)";
  }
}

inline void PrintStyles(const std::vector<DocumentStyleRun>& styles, std::ostream* os) {
  if (styles.empty()) {
    return;
  }
  *os << " styles{";
  for (const DocumentStyleRun& run : styles) {
    *os << ' ' << run.begin << ':' << static_cast<int>(run.style);
  }
  *os << " }";
}

inline void PrintTo(const DocumentBlock& block, std::ostream* os) {
  *os << "{kind " << static_cast<int>(block.kind) << ", level " << block.level << ", \"" << block.marker << "\", ";
  PrintText(block.text, os);
  PrintStyles(block.styles, os);
  for (const std::vector<DocumentCell>& row : block.rows) {
    *os << "\n  row:";
    for (const DocumentCell& cell : row) {
      *os << " [" << (cell.header ? "th " : "") << cell.colspan << 'x' << cell.rowspan << ' ';
      PrintText(cell.text, os);
      PrintStyles(cell.styles, os);
      *os << ']';
    }
  }
  *os << '}';
}

} // namespace pp::dude::present
