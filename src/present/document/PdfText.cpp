#include "present/document/PdfText.h"

#include "present/document/CjkRadicals.h"
#include "present/document/PdfFonts.h"
#include "present/document/PdfObjects.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

constexpr size_t kMaxPages = 100000;
constexpr int kMaxTreeDepth = 64;
constexpr int kMaxFormDepth = 8;
constexpr size_t kMaxOperands = 16;
constexpr size_t kMaxContentArray = 4096; // a TJ array's parts kept
// Content read over the whole file: each stream the first time it is read, what the filters may write and as much
// again stored unfiltered; then what is read again (a form drawn again, a part two pages list), a little, as the lexer
// is the cost: a file of 2 KB that draws a form 100 times in a form nested 8 deep re-read 40 MB. A 2 KB header drawn
// on 2000 pages fits.
constexpr size_t kMaxContentBytes = 2 * kPdfMaxInflatedBytes;
constexpr size_t kMaxContentBytesAgain = 4u << 20;
constexpr size_t kMaxContentValues = 64u << 20; // operands and operators read over the whole file
constexpr size_t kMaxTextBytes = 32u << 20;     // text written over the whole file
constexpr size_t kMaxGlyphsPerString = 1u << 16;
constexpr size_t kMaxFormDraws = 1u << 16;     // forms drawn over the whole file (a form drawing a form 3000 times)
constexpr size_t kMaxFonts = 1024;             // fonts built over the whole file
constexpr size_t kMaxValueBytes = 128u << 20;  // the memory the file's values may take, estimated
constexpr size_t kMaxFontEntries = 1u << 20;   // CMap and width entries over all fonts
constexpr size_t kMaxRejoinedLines = 1u << 14; // a page with more lines keeps them as drawn (Rejoined)

/** A string's bytes with no font to read them by: UTF-16BE after its byte order mark, else one byte a character. */
std::string PlainString(const std::string& bytes) {
  if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFE &&
      static_cast<unsigned char>(bytes[1]) == 0xFF) {
    std::u16string units;
    for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
      units +=
          static_cast<char16_t>((static_cast<unsigned char>(bytes[i]) << 8) | static_cast<unsigned char>(bytes[i + 1]));
    }
    return PdfUtf16ToUtf8(units);
  }
  if (bytes.find('\0') != std::string::npos) {
    return {}; // a font's own two-byte codes: nothing to read them with
  }
  std::string out;
  for (const char c : bytes) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x20 || byte == '\t') {
      PdfAppendUtf8(out, byte);
    }
  }
  return out;
}

/** The text's lines trimmed, runs of blank lines as one. */
std::string Tidy(const std::string& text) {
  std::string out;
  size_t start = 0;
  bool blank = false;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string_view line(text.data() + start, end - start);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) {
      line.remove_suffix(1);
    }
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
      line.remove_prefix(1);
    }
    if (line.empty()) {
      blank = !out.empty();
    } else {
      if (!out.empty()) {
        out += blank ? "\n\n" : "\n";
      }
      out += line;
      blank = false;
    }
    if (end == text.size()) {
      break;
    }
    start = end + 1;
  }
  return out;
}

/** The code point a UTF-8 text starts with (0 when empty or not UTF-8 there). */
uint32_t FirstCodePoint(const std::string_view text) {
  if (text.empty()) {
    return 0;
  }
  const auto byte = [&](const size_t i) { return static_cast<uint32_t>(static_cast<unsigned char>(text[i])); };
  const uint32_t lead = byte(0);
  const size_t length = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 0;
  if (length == 0 || length > text.size()) {
    return 0;
  }
  uint32_t code = length == 1 ? lead : lead & (0x7Fu >> length);
  for (size_t i = 1; i < length; ++i) {
    code = (code << 6) | (byte(i) & 0x3F);
  }
  return code;
}

/** The code point a UTF-8 text ends with (0 when empty or not UTF-8 there). */
uint32_t LastCodePoint(const std::string_view text) {
  size_t start = text.size();
  while (start > 0 && text.size() - start < 4) {
    --start;
    if ((static_cast<unsigned char>(text[start]) & 0xC0) != 0x80) {
      break;
    }
  }
  return FirstCodePoint(text.substr(start));
}

/** Chinese or Japanese: written with no spaces between words, so lines run on with none (Rejoined). */
bool IsCjk(const uint32_t code) {
  return (code >= 0x2E80 && code <= 0x2FDF) || // radicals, as Chrome's PDFs have them (CjkRadicals)
         (code >= 0x3000 && code <= 0x30FF) || // CJK punctuation, kana
         (code >= 0x3190 && code <= 0x31FF) || // kanbun, strokes, kana extensions
         (code >= 0x3400 && code <= 0x4DBF) || // extension A
         (code >= 0x4E00 && code <= 0x9FFF) || // unified ideographs
         (code >= 0xF900 && code <= 0xFAFF) || // compatibility ideographs
         (code >= 0xFF00 && code <= 0xFFEF) || // full-width forms
         (code >= 0x20000 && code <= 0x3FFFF); // extensions B and on
}

/** Full-width punctuation (CJK symbols and punctuation, full-width forms): never a space beside it. */
bool IsFullWidthPunctuation(const uint32_t code) {
  return (code >= 0x3000 && code <= 0x303F) || (code >= 0xFF00 && code <= 0xFF0F) ||
         (code >= 0xFF1A && code <= 0xFF20) || (code >= 0xFF3B && code <= 0xFF40) || (code >= 0xFF5B && code <= 0xFF65);
}

/**
 * Where a line broke between `before` and `after`, the text runs on with no space: Chinese or Japanese on both sides,
 * or full-width punctuation on either. Between Chinese and a Latin word or a number a space stays (documents that
 * space them lose it at the break; those that do not gain one).
 */
bool RunsOnWithNoSpace(const uint32_t before, const uint32_t after) {
  return (IsCjk(before) && IsCjk(after)) || IsFullWidthPunctuation(before) || IsFullWidthPunctuation(after);
}

/** A line of a page as drawn (TextReader), for rejoining a paragraph's lines (Rejoined). */
struct DrawnLine {
  size_t begin = 0; ///< its text in the page's text: [begin, end)
  size_t end = 0;
  bool drawn = false;          ///< a glyph was drawn on it
  double x = 0, y = 0;         ///< where its first glyph starts
  double end_x = 0, end_y = 0; ///< where its last glyph ends
  double ux = 1, uy = 0;       ///< its direction
  double vx = 0, vy = 1;       ///< up its glyphs (DirectionsOf)
  double em = 0;
  double first_word = 0; ///< along it, its first word's length: to the first space, or one CJK character
  bool first_word_done = false;
  double widest_gap = 0; ///< its widest gap between glyphs, in em (a table's columns are far apart)
};

/**
 * A page's text with each paragraph's lines rejoined (projects/in-app-reader, design § PDF): a line runs on into the
 * next when the next is drawn at the usual step below it (its column's, else the page's), in the same size and
 * direction, starts no further in than it, and begins with a word that would not have fitted at its end. The edge a
 * line reaches is its column's (the farthest end of the lines that start where the next does, when half of them reach
 * it), else the page's (the farthest end of any line, when two of three or more reach it). Joined with a space, or with
 * none after a hyphen or within Chinese or Japanese (RunsOnWithNoSpace). A line with a gap of more than two em in it (a
 * table's columns) stays as drawn, and so do the lines across a paragraph's gap.
 */
std::string Rejoined(const std::string& text, const std::vector<DrawnLine>& lines) {
  if (lines.size() < 2) {
    return text;
  }
  // Positions along and across the first line's direction. Only prose is joined, and only prose makes the edges and
  // the steps: a line in that direction, half an em long at least, with no gap of more than two em in it (a table's
  // row).
  const double ux = lines[0].ux;
  const double uy = lines[0].uy;
  const double vx = lines[0].vx;
  const double vy = lines[0].vy;
  const auto along = [&](const double x, const double y) { return x * ux + y * uy; };
  const auto across = [&](const double x, const double y) { return x * vx + y * vy; };
  const auto start_of = [&](const DrawnLine& line) { return along(line.x, line.y); };
  const auto end_of = [&](const DrawnLine& line) { return along(line.end_x, line.end_y); };
  const auto prose = [&](const DrawnLine& line) {
    return line.em > 0 && std::isfinite(line.em) && std::isfinite(line.x) && std::isfinite(line.y) &&
           std::isfinite(line.end_x) && std::isfinite(line.end_y) && line.ux * ux + line.uy * uy > 0.999 &&
           line.vx * vx + line.vy * vy > 0.999 && end_of(line) - start_of(line) >= 0.5 * line.em &&
           line.widest_gap <= 2;
  };
  const auto alike = [](const DrawnLine& a, const DrawnLine& b) {
    return std::abs(a.em - b.em) <= 0.1 * std::max(a.em, b.em);
  };

  // Columns: lines of a size (within 2%) that start within half an em of the column's first, each with the right
  // edge its lines reach.
  struct Column {
    double right = -INFINITY;
    size_t lines = 0;
    size_t reaching = 0;
    std::vector<double> steps;
    double usual = 0;
  };
  const auto size_of = [](const DrawnLine& line) { return std::llround(std::log(line.em) * 50); };
  std::vector<size_t> order;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (prose(lines[i])) {
      order.push_back(i);
    }
  }
  std::sort(order.begin(), order.end(), [&](const size_t a, const size_t b) {
    const auto size_a = size_of(lines[a]);
    const auto size_b = size_of(lines[b]);
    return size_a != size_b ? size_a < size_b : start_of(lines[a]) < start_of(lines[b]);
  });
  std::vector<Column> columns;
  std::vector<size_t> column_of(lines.size(), SIZE_MAX);
  for (size_t k = 0; k < order.size();) {
    const DrawnLine& first = lines[order[k]];
    size_t end = k;
    Column column;
    while (end < order.size() && size_of(lines[order[end]]) == size_of(first) &&
           start_of(lines[order[end]]) <= start_of(first) + 0.5 * first.em) {
      column.right = std::max(column.right, end_of(lines[order[end]]));
      column_of[order[end]] = columns.size();
      ++end;
    }
    for (size_t j = k; j < end; ++j) {
      column.reaching += end_of(lines[order[j]]) >= column.right - first.em ? 1 : 0;
    }
    column.lines = end - k;
    columns.push_back(column);
    k = end;
  }

  // The usual step between lines, the median of the steps of half an em to three between alike lines: the column's
  // (a box's lines may be closer than the page's), or the page's for a column with fewer than two.
  const auto median = [](std::vector<double>& values) {
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2), values.end());
    return values[values.size() / 2];
  };
  std::vector<double> steps;
  for (size_t i = 0; i + 1 < lines.size(); ++i) {
    const DrawnLine& a = lines[i];
    const DrawnLine& b = lines[i + 1];
    if (prose(a) && prose(b) && alike(a, b)) {
      const double step = across(a.x, a.y) - across(b.x, b.y);
      if (step >= 0.5 * a.em && step <= 3 * a.em) {
        steps.push_back(step);
        columns[column_of[i + 1]].steps.push_back(step);
      }
    }
  }
  if (steps.empty()) {
    return text;
  }
  const double page_usual = median(steps);
  for (Column& column : columns) {
    column.usual = column.steps.size() >= 2 ? median(column.steps) : page_usual;
  }

  // The page's right edge: the farthest a line ends, when another ends within an em of it, of three lines at least.
  double page_right = -INFINITY;
  for (const size_t i : order) {
    page_right = std::max(page_right, end_of(lines[i]));
  }
  size_t page_reaching = 0;
  for (const size_t i : order) {
    page_reaching += end_of(lines[i]) >= page_right - lines[i].em ? 1 : 0;
  }

  const auto runs_on = [&](const DrawnLine& a, const DrawnLine& b) {
    if (!prose(a) || !prose(b) || !alike(a, b) || text.compare(a.end, b.begin - a.end, "\n") != 0) {
      return false;
    }
    // The edge of the next line's column, where half its lines (two at least, of three) reach it; else the page's.
    const Column& column = columns[column_of[static_cast<size_t>(&b - lines.data())]];
    const double step = across(a.x, a.y) - across(b.x, b.y);
    if (std::abs(step - column.usual) > 0.15 * column.usual || start_of(b) > start_of(a) + 0.5 * a.em) {
      return false;
    }
    const bool column_edge = column.lines >= 3 && column.reaching >= 2 && column.reaching * 2 >= column.lines;
    if (!column_edge && (order.size() < 3 || page_reaching < 2)) {
      return false;
    }
    return (column_edge ? column.right : page_right) - end_of(a) <= b.first_word + 0.5 * b.em;
  };

  std::string out = text.substr(0, lines[0].begin);
  for (size_t i = 0; i < lines.size(); ++i) {
    size_t begin = lines[i].begin;
    if (i > 0 && runs_on(lines[i - 1], lines[i])) {
      while (!out.empty() && out.back() == ' ') {
        out.pop_back();
      }
      while (begin < lines[i].end && text[begin] == ' ') {
        ++begin;
      }
      const std::string_view next(text.data() + begin, lines[i].end - begin);
      if (out.size() >= 2 && out.compare(out.size() - 2, 2, "\xC2\xAD") == 0) {
        out.resize(out.size() - 2); // a soft hyphen: only where the line broke
      } else if (!out.empty() && out.back() != '-' && LastCodePoint(out) != 0x2010 &&
                 !RunsOnWithNoSpace(LastCodePoint(out), FirstCodePoint(next))) {
        out += ' ';
      }

    } else if (i > 0) {
      out.append(text, lines[i - 1].end, lines[i].begin - lines[i - 1].end);
    }
    out.append(text, begin, lines[i].end - begin);
  }
  out.append(text, lines.back().end, std::string::npos);
  return out;
}

struct Matrix {
  double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;

  /** `this` after `m` (m × this). */
  Matrix After(const Matrix& m) const {
    return {m.a * a + m.b * c, m.a * b + m.b * d,     m.c * a + m.d * c,
            m.c * b + m.d * d, m.e * a + m.f * c + e, m.e * b + m.f * d + f};
  }
};

/**
 * The ways a text matrix writes: along its baseline (u) and up its glyphs (v), as unit vectors. Up is the glyphs' own
 * up, not the page's: a file that turns its page over (Chrome's do, y down) draws its text turned back.
 */
struct Directions {
  double ux = 1, uy = 0;
  double vx = 0, vy = 1;
};

Directions DirectionsOf(const Matrix& m) {
  Directions way;
  const double along = std::hypot(m.a, m.b);
  if (along > 0) {
    way.ux = m.a / along;
    way.uy = m.b / along;
  }
  const double up = std::hypot(m.c, m.d);
  if (up > 0) {
    way.vx = m.c / up;
    way.vy = m.d / up;
  } else {
    way.vx = -way.uy;
    way.vy = way.ux;
  }
  return way;
}

/** What reading the whole file may still spend (shared by every page and form). */
struct Spend {
  PdfBudget content = [] {
    PdfBudget budget;
    budget.decoded_bytes = SIZE_MAX; // content streams are decoded through the document's budget
    budget.values = kMaxContentValues;
    return budget;
  }();
  size_t content_bytes = kMaxContentBytes;
  size_t content_bytes_again = kMaxContentBytesAgain;
  size_t text_bytes = kMaxTextBytes;
  size_t form_draws = kMaxFormDraws;
  size_t fonts = kMaxFonts;
};

/** A resources dictionary's fonts and forms, looked up by name once each. */
struct Scope {
  PdfObject fonts;
  PdfObject xobjects;
  std::unordered_map<std::string, const PdfFont*> font_by_name;
};

class TextReader {
public:
  TextReader(PdfDocument& document, Spend& spend) : document_(document), spend_(spend) {}

  /** A page's (or a stream's) content: its text, lines as the text moves. */
  std::string Read(const std::vector<std::shared_ptr<const PdfStreamBytes>>& contents, const PdfObject& resources) {
    text_.clear();
    has_end_ = false;
    lines_.clear();
    line_ = {};
    too_many_lines_ = false;
    Scope scope = ScopeOf(resources);
    for (const std::shared_ptr<const PdfStreamBytes>& content : contents) {
      Interpret(*content, scope, 0);
    }
    EndLine();
    return Tidy(too_many_lines_ ? text_ : Rejoined(text_, lines_));
  }

private:
  Scope ScopeOf(const PdfObject& resources) {
    const PdfObject dictionary = document_.Resolve(resources);
    Scope scope;
    scope.fonts = document_.Resolve(dictionary.Get("Font"));
    scope.xobjects = document_.Resolve(dictionary.Get("XObject"));
    return scope;
  }

  const PdfFont* FontNamed(Scope& scope, const std::string& name) {
    if (const auto found = scope.font_by_name.find(name); found != scope.font_by_name.end()) {
      return found->second;
    }
    const PdfFont* font = nullptr;
    const PdfObject& entry = scope.fonts.Get(name);
    if (entry.Is(PdfObject::Type::Ref)) {
      const auto kept = fonts_by_object_.find(entry.ref_number);
      font = kept != fonts_by_object_.end() ? kept->second.get()
                                            : (fonts_by_object_[entry.ref_number] = Build(entry)).get();
    } else if (entry.IsDict() && entry.items) {
      // A font written into its resources: kept by its dictionary (held here, so no other takes its address), so a
      // form drawn again and again builds it once.
      const auto kept = direct_fonts_.find(entry.items.get());
      if (kept != direct_fonts_.end()) {
        font = kept->second.second.get();
      } else {
        auto& slot = direct_fonts_[entry.items.get()];
        slot.first = entry.items;
        slot.second = Build(entry);
        font = slot.second.get();
      }
    }
    scope.font_by_name[name] = font;
    return font;
  }

  /** A font built, while the file may still build one (none past kMaxFonts: its strings read as plain bytes). */
  std::unique_ptr<PdfFont> Build(const PdfObject& entry) {
    if (spend_.fonts == 0) {
      return nullptr;
    }
    --spend_.fonts;
    return std::make_unique<PdfFont>(PdfFont::Load(document_, entry));
  }

  void Interpret(const PdfStreamBytes& stream, Scope& scope, const int depth) {
    // A stream read before (the document keeps each one's bytes, so its address is the same) is charged as read again.
    const std::string_view content = stream.View();
    size_t& left = read_.insert(&stream).second ? spend_.content_bytes : spend_.content_bytes_again;
    if (content.size() > left) {
      return;
    }
    left -= content.size();
    // Operands keep one level: a TJ array's strings and numbers; an array in an array is read past.
    PdfLexer lexer(content, spend_.content, kMaxContentArray, /*kept_depth=*/1);
    std::vector<PdfObject> operands;
    while (!lexer.AtEnd() && spend_.text_bytes > 0) {
      std::string keyword;
      PdfObject operand = lexer.Next(&keyword, false);
      if (keyword.empty()) {
        if (operands.size() == kMaxOperands) {
          operands.erase(operands.begin());
        }
        operands.push_back(std::move(operand));
        continue;
      }
      (void)lexer.Keyword();
      if (keyword == "BI") {
        SkipInlineImage(lexer, content);
      } else if (keyword == "Do") {
        if (!operands.empty() && operands.back().Is(PdfObject::Type::Name) && depth < kMaxFormDepth) {
          DrawForm(scope, operands.back().text, depth);
        }
      } else {
        Operator(keyword, operands, scope);
      }
      operands.clear();
    }
  }

  void SkipInlineImage(PdfLexer& lexer, const std::string_view content) {
    // The image's dictionary up to ID, then its bytes up to an EI between spaces.
    while (!lexer.AtEnd()) {
      std::string keyword;
      (void)lexer.Next(&keyword, false);
      if (!keyword.empty()) {
        (void)lexer.Keyword();
        if (keyword == "ID") {
          break;
        }
      }
    }
    size_t at = lexer.Pos() + 1;
    while (true) {
      at = content.find("EI", at);
      if (at == std::string_view::npos) {
        lexer.Seek(content.size());
        return;
      }
      const bool before = at > 0 && (content[at - 1] == ' ' || content[at - 1] == '\n' || content[at - 1] == '\r' ||
                                     content[at - 1] == '\t');
      const bool after = at + 2 >= content.size() || content[at + 2] == ' ' || content[at + 2] == '\n' ||
                         content[at + 2] == '\r' || content[at + 2] == '\t';
      if (before && after) {
        lexer.Seek(at + 2);
        return;
      }
      at += 2;
    }
  }

  void DrawForm(Scope& scope, const std::string& name, const int depth) {
    const PdfObject& named = scope.xobjects.Get(name);
    if (!named.Is(PdfObject::Type::Ref) || spend_.form_draws == 0) {
      return; // a stream is always an object of its own
    }
    --spend_.form_draws;
    const PdfObject form = document_.Resolve(named);
    if (!form.Is(PdfObject::Type::Stream) || !form.Get("Subtype").IsName("Form")) {
      return;
    }
    // Decoded once per form, however often it is drawn (PdfDocument::StreamData keeps it).
    const std::shared_ptr<const PdfStreamBytes> data = document_.StreamData(form);
    if (!data) {
      return;
    }
    const PdfObject& resources = form.Get("Resources");
    Scope inner = resources.type == PdfObject::Type::Null ? Scope{scope.fonts, scope.xobjects, {}} : ScopeOf(resources);
    const State saved = state_;
    state_ = State{};
    force_line_ = true; // a form is a block of its own (a header, a stamp, a box): its text starts a line
    Interpret(*data, inner, depth + 1);
    state_ = saved;
    force_line_ = true;
  }

  static double Number(const std::vector<PdfObject>& operands, const size_t from_end) {
    if (operands.size() < from_end) {
      return 0;
    }
    const PdfObject& operand = operands[operands.size() - from_end];
    return operand.Is(PdfObject::Type::Number) ? operand.number : 0;
  }

  void Operator(const std::string& op, const std::vector<PdfObject>& operands, Scope& scope) {
    if (op == "BT") {
      state_.line = Matrix{};
      state_.text = Matrix{};
    } else if (op == "Tf") {
      if (operands.size() >= 2 && operands[operands.size() - 2].Is(PdfObject::Type::Name)) {
        state_.font = FontNamed(scope, operands[operands.size() - 2].text);
      }
      state_.size = Number(operands, 1);
    } else if (op == "Tc") {
      state_.char_spacing = Number(operands, 1);
    } else if (op == "Tw") {
      state_.word_spacing = Number(operands, 1);
    } else if (op == "Tz") {
      state_.scale = Number(operands, 1) / 100.0;
    } else if (op == "TL") {
      state_.leading = Number(operands, 1);
    } else if (op == "Td") {
      MoveLine(Number(operands, 2), Number(operands, 1));
    } else if (op == "TD") {
      state_.leading = -Number(operands, 1);
      MoveLine(Number(operands, 2), Number(operands, 1));
    } else if (op == "Tm" && operands.size() >= 6) {
      state_.line = {Number(operands, 6), Number(operands, 5), Number(operands, 4),
                     Number(operands, 3), Number(operands, 2), Number(operands, 1)};
      state_.text = state_.line;
    } else if (op == "T*") {
      NextLine();
    } else if (op == "Tj") {
      if (!operands.empty() && operands.back().Is(PdfObject::Type::String)) {
        Show(operands.back().text);
      }
    } else if (op == "'") {
      NextLine();
      if (!operands.empty() && operands.back().Is(PdfObject::Type::String)) {
        Show(operands.back().text);
      }
    } else if (op == "\"") {
      state_.word_spacing = Number(operands, 3);
      state_.char_spacing = Number(operands, 2);
      NextLine();
      if (!operands.empty() && operands.back().Is(PdfObject::Type::String)) {
        Show(operands.back().text);
      }
    } else if (op == "TJ") {
      if (operands.empty()) {
        return;
      }
      for (const PdfObject& part : operands.back().Array()) {
        if (part.Is(PdfObject::Type::String)) {
          Show(part.text);
        } else if (part.Is(PdfObject::Type::Number)) {
          Advance(-part.number / 1000.0 * state_.size * state_.scale);
        }
      }
    }
  }

  void MoveLine(const double tx, const double ty) {
    state_.line = state_.line.After(Matrix{1, 0, 0, 1, tx, ty});
    state_.text = state_.line;
  }

  void NextLine() {
    MoveLine(0, -state_.leading);
    force_line_ = true;
  }

  void Advance(const double tx) {
    state_.text.e += tx * state_.text.a;
    state_.text.f += tx * state_.text.b;
  }

  /** Where the next glyph goes against where the last one ended: a line break or a space before it. */
  void Place() {
    const double em = std::abs(state_.size) * std::hypot(state_.text.c, state_.text.d);
    const double x = state_.text.e;
    const double y = state_.text.f;
    if (has_end_) {
      // Along the text's direction (rotated text keeps its lines).
      const Directions way = DirectionsOf(state_.text);
      const double along = (x - end_x_) * way.ux + (y - end_y_) * way.uy;
      const double across = (x - end_x_) * way.vx + (y - end_y_) * way.vy;
      if (force_line_ || std::abs(across) > std::max(0.5 * em, 1e-6)) {
        EndLine();
        Write("\n");
        if (across < -1.8 * std::max(em, end_em_)) {
          Write("\n"); // a gap of more than a line: a new paragraph
        }
      } else if (along > std::max(0.15 * em, 0.0) && along > 0 && !text_.empty() && text_.back() != ' ' &&
                 text_.back() != '\n') {
        Write(" ");
        line_.first_word_done = true;
        line_.widest_gap = std::max(line_.widest_gap, em > 0 ? along / em : INFINITY);
      }
    } else if (force_line_) {
      EndLine();
      Write("\n");
    }
    force_line_ = false;
  }

  void Show(const std::string& bytes) {
    Place();
    StartLine();
    const double size = state_.size;
    if (state_.font == nullptr) {
      Write(PlainString(bytes));
      for (const char c : bytes) {
        Advance(((0.5 * size) + state_.char_spacing + (c == ' ' ? state_.word_spacing : 0)) * state_.scale);
        Drawn(c == ' ', false);
      }
    } else {
      glyphs_.clear();
      state_.font->Read(bytes, glyphs_, kMaxGlyphsPerString);
      for (const PdfFont::Glyph& glyph : glyphs_) {
        Write(glyph.text);
        Advance(((glyph.width * size) + state_.char_spacing + (glyph.space ? state_.word_spacing : 0)) * state_.scale);
        Drawn(glyph.space || glyph.text == " ", IsCjk(FirstCodePoint(glyph.text)));
      }
    }
    end_x_ = state_.text.e;
    end_y_ = state_.text.f;
    end_em_ = std::abs(size) * std::hypot(state_.text.c, state_.text.d);
    has_end_ = true;
  }

  /** The line being drawn starts at the glyph about to be drawn, unless it has. */
  void StartLine() {
    if (line_.drawn) {
      return;
    }
    line_.drawn = true;
    line_.begin = text_.size();
    line_.x = state_.text.e;
    line_.y = state_.text.f;
    const Directions way = DirectionsOf(state_.text);
    line_.ux = way.ux;
    line_.uy = way.uy;
    line_.vx = way.vx;
    line_.vy = way.vy;
    line_.em = std::abs(state_.size) * std::hypot(state_.text.c, state_.text.d);
  }

  /** After a glyph is drawn: the line's first word ends at a space, or after one CJK character. */
  void Drawn(const bool space, const bool cjk) {
    if (line_.first_word_done) {
      return;
    }
    if (space) {
      line_.first_word_done = true;
      return;
    }
    line_.first_word = (state_.text.e - line_.x) * line_.ux + (state_.text.f - line_.y) * line_.uy;
    line_.first_word_done = cjk;
  }

  /** The line drawn ends: kept for Rejoined (a page's first kMaxRejoinedLines), and the next starts at a glyph. */
  void EndLine() {
    if (line_.drawn) {
      line_.end = text_.size();
      line_.end_x = end_x_;
      line_.end_y = end_y_;
      if (lines_.size() < kMaxRejoinedLines) {
        lines_.push_back(line_);
      } else {
        too_many_lines_ = true;
      }
    }
    line_ = {};
  }

  void Write(const std::string& text) {
    const size_t take = std::min(text.size(), spend_.text_bytes);
    text_.append(text, 0, take);
    spend_.text_bytes -= take;
  }

  struct State {
    Matrix line;
    Matrix text;
    const PdfFont* font = nullptr;
    double size = 0;
    double char_spacing = 0;
    double word_spacing = 0;
    double scale = 1;
    double leading = 0;
  };

  PdfDocument& document_;
  Spend& spend_;
  State state_;
  std::string text_;
  bool has_end_ = false;
  bool force_line_ = false;
  double end_x_ = 0;
  double end_y_ = 0;
  double end_em_ = 0;
  std::vector<DrawnLine> lines_; // the page's lines drawn so far
  DrawnLine line_;               // the line being drawn
  bool too_many_lines_ = false;
  std::vector<PdfFont::Glyph> glyphs_;
  std::unordered_map<uint32_t, std::unique_ptr<PdfFont>> fonts_by_object_;
  std::unordered_map<const PdfContainer*, std::pair<std::shared_ptr<const PdfContainer>, std::unique_ptr<PdfFont>>>
      direct_fonts_;
  /** The content streams read so far (each held by the document's StreamData). */
  std::unordered_set<const PdfStreamBytes*> read_;
};

struct Page {
  PdfObject page;
  PdfObject resources;
};

/** The page tree's leaves in order, each with the resources it has or inherits. */
std::vector<Page> PagesOf(PdfDocument& document) {
  std::vector<Page> pages;
  const PdfObject root = document.Resolve(document.Trailer().Get("Root"));
  struct Node {
    PdfObject object;
    PdfObject resources;
    int depth;
  };
  std::vector<Node> stack;
  std::unordered_set<uint32_t> seen;
  const PdfObject& top = root.Get("Pages");
  if (top.Is(PdfObject::Type::Ref)) {
    seen.insert(top.ref_number);
  }
  stack.push_back({document.Resolve(top), {}, 0});
  while (!stack.empty() && pages.size() < kMaxPages) {
    Node node = std::move(stack.back());
    stack.pop_back();
    if (!node.object.IsDict()) {
      continue;
    }
    const PdfObject& own = node.object.Get("Resources");
    PdfObject resources = own.type == PdfObject::Type::Null ? node.resources : own;
    const PdfObject kids = document.Resolve(node.object.Get("Kids"));
    if (kids.Is(PdfObject::Type::Array) && !node.object.Get("Type").IsName("Page")) {
      if (node.depth >= kMaxTreeDepth) {
        continue;
      }
      const std::vector<PdfObject>& items = kids.Array();
      for (auto kid = items.rbegin(); kid != items.rend(); ++kid) { // reversed: the first kid is read first
        if (kid->Is(PdfObject::Type::Ref) && !seen.insert(kid->ref_number).second) {
          continue; // a page or node reached twice (a loop)
        }
        stack.push_back({document.Resolve(*kid), resources, node.depth + 1});
      }
      continue;
    }
    pages.push_back({std::move(node.object), std::move(resources)});
  }
  return pages;
}

/** The document's language (the catalog's /Lang) as the forms its Han characters take. */
HanRegion RegionOf(PdfDocument& document) {
  const PdfObject root = document.Resolve(document.Trailer().Get("Root"));
  const PdfObject lang = document.Resolve(root.Get("Lang"));
  return lang.Is(PdfObject::Type::String) ? HanRegionOfLanguage(PlainString(lang.text.str())) : HanRegion::Unicode;
}

/**
 * A page's text as read, a Lines block a paragraph (the blank lines between them, as Tidy leaves them, are the
 * blocks' own gaps), its CJK radicals as the ideographs they were drawn as (WithUnifiedIdeographs).
 */
void AddPage(std::vector<DocumentBlock>& blocks, const std::string& text, const HanRegion region) {
  if (text.empty()) {
    return;
  }
  if (!blocks.empty()) {
    blocks.push_back({DocumentBlock::Kind::Rule, 0, {}, {}});
  }
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find("\n\n", start);
    if (end == std::string::npos) {
      end = text.size();
    }
    blocks.push_back(
        {DocumentBlock::Kind::Lines, 0, {}, WithUnifiedIdeographs(text.substr(start, end - start), region)});
    start = end + 2;
  }
}

} // namespace

PdfText PdfReadText(const std::string_view bytes) {
  PdfText read;
  if (bytes.substr(0, 1024).find("%PDF-") == std::string_view::npos) {
    return read;
  }
  PdfBudget budget;
  budget.decoded_bytes = kPdfMaxInflatedBytes;
  // The file read a few times over (the cross-references, a scan, a stream found again); what its filters decode adds
  // to it as they do (PdfDocument::StreamData).
  budget.lexed_bytes = 4 * bytes.size();
  budget.value_bytes = kMaxValueBytes;
  budget.font_entries = kMaxFontEntries;
  PdfDocument document(bytes, budget);
  if (document.Encrypted()) {
    read.encrypted = true;
    return read;
  }
  Spend spend;
  TextReader reader(document, spend);
  const HanRegion region = RegionOf(document);
  const std::vector<Page> pages = PagesOf(document);
  for (const Page& page : pages) {
    // Each part is decoded once (PdfDocument::StreamData keeps it), so a part listed 200000 times is shared, and
    // reading it again is charged as the lexer walks it.
    std::vector<std::shared_ptr<const PdfStreamBytes>> contents;
    const PdfObject content = document.Resolve(page.page.Get("Contents"));
    if (content.Is(PdfObject::Type::Stream)) {
      if (std::shared_ptr<const PdfStreamBytes> data = document.StreamData(content)) {
        contents.push_back(std::move(data));
      }
    } else {
      for (const PdfObject& part : content.Array()) {
        if (std::shared_ptr<const PdfStreamBytes> data = document.StreamData(document.Resolve(part))) {
          contents.push_back(std::move(data));
        }
      }
    }
    AddPage(read.blocks, reader.Read(contents, page.resources), region);
  }
  if (pages.empty()) {
    // No page tree: every stream that draws text, in file order, as a page of its own.
    for (const PdfObject& stream : document.StreamsInFileOrder()) {
      std::shared_ptr<const PdfStreamBytes> data = document.StreamData(stream);
      if (!data || data->View().find("BT") == std::string_view::npos) {
        continue;
      }
      std::vector<std::shared_ptr<const PdfStreamBytes>> contents;
      contents.push_back(std::move(data));
      AddPage(read.blocks, reader.Read(contents, PdfObject{}), region);
    }
  }
  return read;
}

std::vector<DocumentBlock> PdfBlocks(const std::string_view bytes) {
  return PdfReadText(bytes).blocks;
}

} // namespace pp::dude::present
