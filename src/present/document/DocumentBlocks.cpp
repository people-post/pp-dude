#include "present/document/DocumentBlocks.h"

#include "present/document/HtmlText.h"
#include "present/document/PdfText.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

namespace pp::dude::present {
namespace {

std::vector<std::string_view> SplitLines(std::string_view text) {
  if (text.substr(0, 3) == "\xEF\xBB\xBF") {
    text.remove_prefix(3); // a UTF-8 byte order mark
  }
  std::vector<std::string_view> lines;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    std::string_view line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    lines.push_back(line);
    if (end == text.size()) {
      break;
    }
    start = end + 1;
  }
  return lines;
}

bool IsSpace(const char c) {
  return c == ' ' || c == '\t';
}

std::string_view TrimLeft(std::string_view s) {
  while (!s.empty() && IsSpace(s.front())) {
    s.remove_prefix(1);
  }
  return s;
}

std::string_view TrimRight(std::string_view s) {
  while (!s.empty() && IsSpace(s.back())) {
    s.remove_suffix(1);
  }
  return s;
}

std::string_view Trim(std::string_view s) {
  return TrimRight(TrimLeft(s));
}

bool IsBlank(const std::string_view s) {
  return Trim(s).empty();
}

/** The line's indent in columns (a tab counts 4). */
size_t Indent(const std::string_view s) {
  size_t columns = 0;
  for (const char c : s) {
    if (c == ' ') {
      ++columns;
    } else if (c == '\t') {
      columns += 4;
    } else {
      break;
    }
  }
  return columns;
}

/** The fence a line opens or closes (``` or ~~~, three or more), "" when it is not one. */
std::string_view FenceOf(const std::string_view line) {
  if (Indent(line) > 3) {
    return {};
  }
  const std::string_view s = TrimLeft(line);
  if (s.size() < 3 || (s[0] != '`' && s[0] != '~')) {
    return {};
  }
  size_t n = 0;
  while (n < s.size() && s[n] == s[0]) {
    ++n;
  }
  return n >= 3 ? s.substr(0, n) : std::string_view{};
}

bool IsRule(const std::string_view line) {
  if (Indent(line) > 3) {
    return false;
  }
  const std::string_view s = Trim(line);
  if (s.empty() || (s[0] != '-' && s[0] != '*' && s[0] != '_')) {
    return false;
  }
  size_t marks = 0;
  for (const char c : s) {
    if (c == s[0]) {
      ++marks;
    } else if (!IsSpace(c)) {
      return false;
    }
  }
  return marks >= 3;
}

/** "=" or "-" all along (a setext underline); 0 when not. */
int SetextLevel(const std::string_view line) {
  const std::string_view s = Trim(line);
  if (s.empty() || Indent(line) > 3) {
    return 0;
  }
  if (std::all_of(s.begin(), s.end(), [](const char c) { return c == '='; })) {
    return 1;
  }
  if (std::all_of(s.begin(), s.end(), [](const char c) { return c == '-'; })) {
    return 2;
  }
  return 0;
}

struct Heading {
  int level = 0;
  std::string_view text;
};

std::optional<Heading> HeadingOf(const std::string_view line) {
  if (Indent(line) > 3) {
    return std::nullopt;
  }
  std::string_view s = TrimLeft(line);
  int level = 0;
  while (level < static_cast<int>(s.size()) && s[static_cast<size_t>(level)] == '#') {
    ++level;
  }
  if (level < 1 || level > 6 || (static_cast<size_t>(level) < s.size() && !IsSpace(s[static_cast<size_t>(level)]))) {
    return std::nullopt;
  }
  s = Trim(s.substr(static_cast<size_t>(level)));
  // A closing run of #s goes with its space ("## Title ##").
  const size_t hashes = s.find_last_not_of('#');
  if (hashes == std::string_view::npos) {
    s = {};
  } else if (hashes + 1 < s.size() && IsSpace(s[hashes])) {
    s = TrimRight(s.substr(0, hashes));
  }
  return Heading{level, s};
}

struct Item {
  std::string marker;
  std::string_view text;
};

std::optional<Item> ItemOf(const std::string_view line) {
  const std::string_view s = TrimLeft(line);
  if (s.size() >= 2 && (s[0] == '-' || s[0] == '*' || s[0] == '+') && IsSpace(s[1])) {
    return Item{"\xE2\x80\xA2", Trim(s.substr(2))}; // •
  }
  size_t digits = 0;
  while (digits < s.size() && digits < 9 && std::isdigit(static_cast<unsigned char>(s[digits]))) {
    ++digits;
  }
  if (digits > 0 && digits + 1 < s.size() && (s[digits] == '.' || s[digits] == ')') && IsSpace(s[digits + 1])) {
    return Item{std::string(s.substr(0, digits)) + ".", Trim(s.substr(digits + 2))};
  }
  return std::nullopt;
}

std::optional<std::string_view> QuoteOf(const std::string_view line) {
  if (Indent(line) > 3) {
    return std::nullopt;
  }
  std::string_view s = TrimLeft(line);
  if (s.empty() || s[0] != '>') {
    return std::nullopt;
  }
  s.remove_prefix(1);
  return Trim(s);
}

bool IsTableLine(const std::string_view line) {
  const std::string_view s = Trim(line);
  return s.size() >= 2 && s.front() == '|';
}

/** A table's |---|:--:| row: only pipes, dashes, colons and spaces. */
bool IsTableDelimiter(const std::string_view line) {
  const std::string_view s = Trim(line);
  return s.find('-') != std::string_view::npos &&
         std::all_of(s.begin(), s.end(), [](const char c) { return c == '|' || c == '-' || c == ':' || IsSpace(c); });
}

std::string TableText(const std::vector<std::vector<DocumentCell>>& rows);

/** A text and where it is bold, italic or code. */
struct Styled {
  std::string text;
  std::vector<DocumentStyleRun> styles;
};

bool IsAsciiPunctuation(const char c) {
  return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

/** A letter or digit for `_`'s rule (no emphasis inside a word): ASCII ones, and each byte of a non-ASCII character. */
bool IsWordByte(const char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || static_cast<unsigned char>(c) >= 0x80;
}

/**
 * Markdown's inline marks (projects/in-app-reader IR010): `code`, **bold** and *italic* (or with `_`, never inside a
 * word; three of them both), links and images by their words, a backslash keeping the punctuation after it. An
 * emphasis that is never closed is its characters. Linear in the text: each search for a closing `]`, `)` or backtick
 * run goes on from where the last one ended, and each kind of emphasis pairs with the last of its kind still open.
 */
class InlineReader {
public:
  Styled Read(const std::string_view text) {
    Tokens(text);
    Pair();
    return Emit();
  }

private:
  /** A run of `*` or `_` that may open or close an emphasis, or text (code, or as it is). */
  struct Piece {
    std::string text;
    bool code = false;
    char mark = 0; ///< '*' or '_': a delimiter run of `length`
    int length = 0;
    bool can_open = false;
    bool can_close = false;
    int paired = 0; ///< +1 an opener, -1 a closer, 0 neither (its characters are text)
  };

  /** Where the next `c` at or after `from` is, the searches going forward: each part of the text is looked at once. */
  struct Next {
    size_t from = 0;
    size_t at = std::string_view::npos;
    bool valid = false;
  };
  static size_t Find(const std::string_view s, const char c, const size_t from, Next& next) {
    if (!next.valid || from > next.at || from < next.from) {
      next = {from, s.find(c, from), true};
    }
    return next.at;
  }

  void Text(const char c) {
    if (pieces_.empty() || pieces_.back().code || pieces_.back().mark != 0) {
      pieces_.emplace_back();
    }
    pieces_.back().text += c;
  }

  void Tokens(const std::string_view s) {
    Next bracket;
    Next paren;
    std::array<Next, kMaxTicks + 1> ticks;
    for (size_t i = 0; i < s.size();) {
      const char c = s[i];
      if (c == '\\' && i + 1 < s.size() && IsAsciiPunctuation(s[i + 1])) {
        Text(s[i + 1]);
        i += 2;
        continue;
      }
      if (c == '`') {
        size_t n = 1;
        while (i + n < s.size() && s[i + n] == '`') {
          ++n;
        }
        const size_t close = n <= kMaxTicks ? FindTicks(s, i + n, n, ticks[n]) : std::string_view::npos;
        if (close == std::string_view::npos) {
          for (size_t k = 0; k < n; ++k) {
            Text('`');
          }
        } else {
          std::string_view code = s.substr(i + n, close - i - n);
          if (code.size() >= 2 && code.front() == ' ' && code.back() == ' ' &&
              code.find_first_not_of(' ') != std::string_view::npos) {
            code = code.substr(1, code.size() - 2);
          }
          if (!code.empty()) {
            Piece piece;
            piece.text = std::string(code);
            piece.code = true;
            pieces_.push_back(std::move(piece));
          }
        }
        i += close == std::string_view::npos ? n : close - i + n;
        continue;
      }
      const bool image = c == '!' && i + 1 < s.size() && s[i + 1] == '[';
      if ((c == '[' || image) && !in_link_) {
        const size_t open = image ? i + 1 : i;
        const size_t close = Find(s, ']', open + 1, bracket);
        if (close != std::string_view::npos && close + 1 < s.size() && s[close + 1] == '(') {
          const size_t end = Find(s, ')', close + 2, paren);
          if (end != std::string_view::npos) {
            in_link_ = true; // its words hold no ']', so no link inside: one level
            Tokens(s.substr(open + 1, close - open - 1));
            in_link_ = false;
            i = end + 1;
            continue;
          }
        }
      }
      if (c == '*' || c == '_') {
        size_t n = 1;
        while (i + n < s.size() && s[i + n] == c) {
          ++n;
        }
        const char before = i > 0 ? s[i - 1] : ' ';
        const char after = i + n < s.size() ? s[i + n] : ' ';
        Piece piece;
        piece.mark = c;
        piece.length = static_cast<int>(n);
        piece.can_open = !IsSpace(after) && (c == '*' || !IsWordByte(before));
        piece.can_close = !IsSpace(before) && (c == '*' || !IsWordByte(after));
        pieces_.push_back(std::move(piece));
        i += n;
        continue;
      }
      Text(c);
      ++i;
    }
  }

  /** The next run of exactly `n` backticks at or after `from`. */
  static size_t FindTicks(const std::string_view s, const size_t from, const size_t n, Next& next) {
    if (next.valid && from >= next.from && (next.at == std::string_view::npos || from <= next.at)) {
      return next.at;
    }
    next = {from, std::string_view::npos, true};
    for (size_t k = s.find('`', from); k != std::string_view::npos; k = s.find('`', k)) {
      size_t run = 1;
      while (k + run < s.size() && s[k + run] == '`') {
        ++run;
      }
      if (run == n) {
        next.at = k;
        break;
      }
      k += run;
    }
    return next.at;
  }

  /** Each closer with the last opener of its kind (`*` or `_`, one, two or three) still open. */
  void Pair() {
    std::array<std::vector<size_t>, 6> open;
    for (size_t k = 0; k < pieces_.size(); ++k) {
      Piece& piece = pieces_[k];
      if (piece.mark == 0 || piece.length > 3) {
        continue;
      }
      std::vector<size_t>& stack = open[static_cast<size_t>((piece.mark == '*' ? 0 : 3) + piece.length - 1)];
      if (piece.can_close && !stack.empty()) {
        pieces_[stack.back()].paired = 1;
        piece.paired = -1;
        stack.pop_back();
      } else if (piece.can_open) {
        stack.push_back(k);
      }
    }
  }

  Styled Emit() {
    Styled out;
    int bold = 0;
    int italic = 0;
    for (const Piece& piece : pieces_) {
      if (piece.mark != 0 && piece.paired != 0) {
        bold += (piece.length >= 2 ? piece.paired : 0);
        italic += (piece.length != 2 ? piece.paired : 0);
        continue;
      }
      const std::string text =
          piece.mark != 0 ? std::string(static_cast<size_t>(piece.length), piece.mark) : piece.text;
      if (text.empty()) {
        continue;
      }
      const auto style = static_cast<uint8_t>((bold > 0 ? kDocumentBold : 0) | (italic > 0 ? kDocumentItalic : 0) |
                                              (piece.code ? kDocumentCode : 0));
      AppendStyleRun(out.styles, static_cast<uint32_t>(out.text.size()), style);
      out.text += text;
    }
    return out;
  }

  static constexpr size_t kMaxTicks = 16;

  std::vector<Piece> pieces_;
  bool in_link_ = false;
};

Styled Inline(const std::string_view text) {
  return InlineReader().Read(text);
}

/** A table line's cells: between its unescaped pipes, trimmed; `\|` is a pipe in a cell. */
std::vector<std::string> TableCells(std::string_view line) {
  line = Trim(line);
  if (!line.empty() && line.front() == '|') {
    line.remove_prefix(1);
  }
  if (!line.empty() && line.back() == '|' && (line.size() < 2 || line[line.size() - 2] != '\\')) {
    line.remove_suffix(1);
  }
  std::vector<std::string> cells(1);
  for (size_t k = 0; k < line.size(); ++k) {
    if (line[k] == '\\' && k + 1 < line.size() && line[k + 1] == '|') {
      cells.back() += '|';
      ++k;
    } else if (line[k] == '|') {
      cells.emplace_back();
    } else {
      cells.back() += line[k];
    }
  }
  for (std::string& cell : cells) {
    cell = std::string(Trim(cell));
  }
  return cells;
}

class MarkdownReader {
public:
  std::vector<DocumentBlock> Read(std::string_view text) {
    const std::vector<std::string_view> lines = SplitLines(text);
    for (size_t i = 0; i < lines.size(); ++i) {
      const std::string_view line = lines[i];
      if (in_comment_) {
        const size_t end = line.find("-->");
        if (end != std::string_view::npos) {
          in_comment_ = false;
          Line(line.substr(end + 3));
        }
        continue;
      }
      if (!fence_.empty()) {
        const std::string_view fence = FenceOf(line);
        if (fence.size() >= fence_.size() && fence[0] == fence_[0] && IsBlank(TrimLeft(line).substr(fence.size()))) {
          fence_ = {};
          Flush();
        } else {
          code_.push_back(line);
        }
        continue;
      }
      Line(line);
    }
    Flush();
    return std::move(blocks_);
  }

private:
  enum class Open { None, Paragraph, Item, Quote, Table };

  void Line(std::string_view line) {
    // An HTML comment outside code is dropped, across lines too.
    for (size_t start = line.find("<!--"); start != std::string_view::npos; start = line.find("<!--")) {
      const size_t end = line.find("-->", start + 4);
      std::string kept(line.substr(0, start));
      if (end == std::string_view::npos) {
        in_comment_ = true;
        if (!IsBlank(kept)) {
          Line(scratch_.emplace_back(std::move(kept)));
        }
        return;
      }
      kept += line.substr(end + 3);
      if (IsBlank(kept)) {
        return;
      }
      line = scratch_.emplace_back(std::move(kept));
    }
    if (IsBlank(line)) {
      Flush();
      return;
    }
    if (const std::string_view fence = FenceOf(line); !fence.empty()) {
      Flush();
      fence_ = std::string(fence);
      open_ = Open::None;
      code_.clear();
      code_open_ = true;
      return;
    }
    if (open_ == Open::Paragraph && parts_.size() == 1 && SetextLevel(line) > 0) {
      Styled title = Inline(parts_.front());
      parts_.clear();
      open_ = Open::None;
      blocks_.push_back(
          {DocumentBlock::Kind::Heading, SetextLevel(line), {}, std::move(title.text), std::move(title.styles)});
      return;
    }
    if (IsRule(line)) {
      Flush();
      blocks_.push_back({DocumentBlock::Kind::Rule, 0, {}, {}});
      return;
    }
    if (const auto heading = HeadingOf(line)) {
      Flush();
      Styled title = Inline(heading->text);
      blocks_.push_back({DocumentBlock::Kind::Heading,
                         std::min(heading->level, 3),
                         {},
                         std::move(title.text),
                         std::move(title.styles)});
      return;
    }
    if (const auto item = ItemOf(line)) {
      Flush();
      open_ = Open::Item;
      marker_ = item->marker;
      parts_.push_back(item->text);
      return;
    }
    if (const auto quote = QuoteOf(line)) {
      if (open_ != Open::Quote) {
        Flush();
        open_ = Open::Quote;
      }
      if (!quote->empty()) {
        parts_.push_back(*quote);
      }
      return;
    }
    if (IsTableLine(line)) {
      if (open_ != Open::Table) {
        Flush();
        open_ = Open::Table;
      }
      if (!IsTableDelimiter(line)) {
        parts_.push_back(Trim(line));
      } else if (parts_.size() == 1) {
        table_header_ = true; // a header row, then its |---| row: a table, not text
      }
      return;
    }
    if (open_ == Open::None || open_ == Open::Table) {
      Flush();
      open_ = Open::Paragraph;
    }
    parts_.push_back(Trim(line)); // a paragraph's next line, or an item's or a quote's going on
  }

  void Flush() {
    if (code_open_) {
      std::string text;
      for (size_t i = 0; i < code_.size(); ++i) {
        if (i > 0) {
          text += '\n';
        }
        text += TrimRight(code_[i]);
      }
      blocks_.push_back({DocumentBlock::Kind::Code, 0, {}, std::move(text)});
      code_.clear();
      code_open_ = false;
    }
    if (open_ == Open::None) {
      return;
    }
    if (open_ == Open::Table) {
      FlushTable();
    } else {
      std::string raw;
      for (const std::string_view part : parts_) {
        raw += raw.empty() ? "" : " ";
        raw += part;
      }
      Styled text = Inline(raw); // marks may run over a line's end
      const DocumentBlock::Kind kind = open_ == Open::Paragraph ? DocumentBlock::Kind::Paragraph
                                       : open_ == Open::Item    ? DocumentBlock::Kind::Item
                                                                : DocumentBlock::Kind::Quote;
      if (kind != DocumentBlock::Kind::Quote || !text.text.empty()) {
        blocks_.push_back({kind, 0, kind == DocumentBlock::Kind::Item ? marker_ : std::string(), std::move(text.text),
                           std::move(text.styles)});
      }
    }
    parts_.clear();
    marker_.clear();
    open_ = Open::None;
    table_header_ = false;
  }

  /**
   * A table (a header row, its |---| row, then rows): its cells with their marks, the header's marked; one of more than
   * kDocumentMaxTableCells cells, or lines with no |---| row after the first, are shown as their lines.
   */
  void FlushTable() {
    std::vector<std::vector<DocumentCell>> rows;
    size_t cells = 0;
    for (size_t r = 0; r < parts_.size() && table_header_; ++r) {
      std::vector<std::string> line = TableCells(parts_[r]);
      cells += line.size();
      if (cells > kDocumentMaxTableCells) {
        rows.clear();
        break;
      }
      std::vector<DocumentCell>& row = rows.emplace_back();
      for (const std::string& cell : line) {
        Styled text = Inline(cell);
        row.push_back({std::move(text.text), std::move(text.styles), r == 0});
      }
    }
    if (!rows.empty()) {
      std::string text = TableText(rows);
      if (!text.empty()) {
        DocumentBlock block{DocumentBlock::Kind::Table, 0, {}, std::move(text)};
        block.rows = std::move(rows);
        blocks_.push_back(std::move(block));
      }
      return;
    }
    std::string text;
    for (const std::string_view part : parts_) {
      text += text.empty() ? "" : "\n";
      text += part;
    }
    blocks_.push_back({DocumentBlock::Kind::Code, 0, {}, std::move(text)});
  }

  std::vector<DocumentBlock> blocks_;
  Open open_ = Open::None;
  std::vector<std::string_view> parts_;
  std::string marker_;
  std::string fence_;
  bool code_open_ = false;
  std::vector<std::string_view> code_;
  bool in_comment_ = false;
  bool table_header_ = false;
  std::deque<std::string> scratch_; // lines with a comment cut out: the views above point into them, so they never move
};

} // namespace

DocumentFormat DocumentFormatOfName(const std::string_view file_name) {
  const size_t dot = file_name.rfind('.');
  if (dot == std::string_view::npos) {
    return DocumentFormat::Text;
  }
  std::string extension(file_name.substr(dot + 1));
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (extension == "md" || extension == "markdown") {
    return DocumentFormat::Markdown;
  }
  if (extension == "pdf") {
    return DocumentFormat::Pdf;
  }
  if (extension == "html" || extension == "htm" || extension == "xhtml") {
    return DocumentFormat::Html;
  }
  return DocumentFormat::Text;
}

std::vector<DocumentBlock> TextBlocks(const std::string_view text) {
  std::vector<DocumentBlock> blocks;
  std::string paragraph;
  const auto flush = [&]() {
    if (!paragraph.empty()) {
      blocks.push_back({DocumentBlock::Kind::Lines, 0, {}, std::move(paragraph)});
      paragraph.clear();
    }
  };
  for (const std::string_view line : SplitLines(text)) {
    if (IsBlank(line)) {
      flush();
      continue;
    }
    if (!paragraph.empty()) {
      paragraph += '\n';
    }
    paragraph += TrimRight(line);
  }
  flush();
  return blocks;
}

std::vector<DocumentBlock> MarkdownBlocks(const std::string_view text) {
  return MarkdownReader().Read(text);
}

namespace {

bool IsContinuationByte(const char c) {
  return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

/** The code point starting at `text[at]` (a lead byte of well-formed UTF-8). */
uint32_t CodePointAt(const std::string_view text, const size_t at) {
  const auto lead = static_cast<unsigned char>(text[at]);
  const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
  uint32_t point = length == 1 ? lead : lead & (0xFF >> (length + 1));
  for (size_t k = 1; k < length && at + k < text.size(); ++k) {
    point = (point << 6) | (static_cast<unsigned char>(text[at + k]) & 0x3F);
  }
  return point;
}

/** In the Indic blocks (Devanagari to Malayalam), where their shared layout puts vowel signs, viramas and other marks. */
bool IsIndicMark(const uint32_t point) {
  if (point < 0x0900 || point > 0x0D7F) {
    return false;
  }
  const uint32_t offset = point & 0x7F;
  return offset <= 0x03 || offset == 0x3A || offset == 0x3B || offset == 0x3C || (offset >= 0x3E && offset <= 0x4F) ||
         (offset >= 0x51 && offset <= 0x57) || offset == 0x62 || offset == 0x63;
}

bool IsIndicVirama(const uint32_t point) {
  return point >= 0x0900 && point <= 0x0D7F && (point & 0x7F) == 0x4D;
}

bool IsRegionalIndicator(const uint32_t point) {
  return point >= 0x1F1E6 && point <= 0x1F1FF;
}

/**
 * A code point that belongs with the one before it: a combining mark (the generic ranges, Hebrew points, Arabic
 * vowel marks, Indic vowel signs and viramas, Thai and Lao marks), a variation selector, a joiner, a skin tone, an
 * emoji tag. Not the whole of the Unicode rules (UAX #29); enough that a cut keeps what it can see whole.
 */
bool JoinsTheOneBefore(const uint32_t point) {
  return (point >= 0x0300 && point <= 0x036F) || (point >= 0x0591 && point <= 0x05C7) ||
         (point >= 0x0610 && point <= 0x061A) || (point >= 0x064B && point <= 0x065F) || point == 0x0670 ||
         (point >= 0x06D6 && point <= 0x06ED) || IsIndicMark(point) || point == 0x0E31 ||
         (point >= 0x0E34 && point <= 0x0E3A) || (point >= 0x0E47 && point <= 0x0E4E) || point == 0x0EB1 ||
         (point >= 0x0EB4 && point <= 0x0EBC) || (point >= 0x0EC8 && point <= 0x0ECE) ||
         (point >= 0x1AB0 && point <= 0x1AFF) || (point >= 0x1DC0 && point <= 0x1DFF) ||
         (point >= 0x20D0 && point <= 0x20FF) || (point >= 0xFE00 && point <= 0xFE0F) ||
         (point >= 0xFE20 && point <= 0xFE2F) || point == 0x200D || (point >= 0x1F3FB && point <= 0x1F3FF) ||
         (point >= 0xE0020 && point <= 0xE007F) || (point >= 0xE0100 && point <= 0xE01EF);
}

/** The start of the code point that ends just before `end` (> `at`). */
size_t PreviousCodePoint(const std::string_view text, const size_t at, const size_t end) {
  size_t before = end - 1;
  while (before > at && IsContinuationByte(text[before])) {
    --before;
  }
  return before;
}

/** Regional indicators run back from `end` an odd number of times: `end` is inside a flag (they pair from the start). */
bool InsideAFlag(const std::string_view text, const size_t at, const size_t end) {
  constexpr int kLongestRun = 64;
  int run = 0;
  for (size_t cursor = end; cursor > at && run < kLongestRun; ++run) {
    const size_t before = PreviousCodePoint(text, at, cursor);
    if (!IsRegionalIndicator(CodePointAt(text, before))) {
      break;
    }
    cursor = before;
  }
  return run % 2 == 1;
}

/**
 * Where to cut `text` at or before `limit` (> `at`) with no line break or space to cut at: on a code point boundary,
 * and, looking back a few code points, not inside a character made of several (a letter and its marks, an Indic
 * conjunct, an emoji joined by U+200D, a flag).
 */
size_t CharacterCut(const std::string_view text, const size_t at, size_t limit) {
  while (limit > at + 1 && IsContinuationByte(text[limit])) {
    --limit;
  }
  constexpr int kLookBack = 32; // code points; a longer cluster is cut on a code point boundary
  size_t cut = limit;
  for (int k = 0; k < kLookBack && cut > at + 1; ++k) {
    const size_t before = PreviousCodePoint(text, at, cut);
    const uint32_t here = CodePointAt(text, cut);
    const uint32_t previous = CodePointAt(text, before);
    const bool joined = JoinsTheOneBefore(here) || previous == 0x200D || IsIndicVirama(previous) ||
                        (IsRegionalIndicator(here) && InsideAFlag(text, at, cut));
    if (!joined) {
      return cut;
    }
    cut = before;
  }
  return limit;
}

} // namespace

void AppendStyleRun(std::vector<DocumentStyleRun>& runs, const uint32_t at, const uint8_t style) {
  const uint8_t current = runs.empty() ? 0 : runs.back().style;
  if (style == current || runs.size() >= kDocumentMaxStyleRuns) {
    return;
  }
  if (!runs.empty() && runs.back().begin == at) {
    runs.pop_back(); // the run that started here had no bytes
    AppendStyleRun(runs, at, style);
    return;
  }
  if (runs.size() + 1 == kDocumentMaxStyleRuns && style != 0) {
    if (current != 0) {
      runs.push_back({at, 0}); // the last run there is room for: the rest is plain
    }
    return;
  }
  runs.push_back({at, style});
}

std::vector<DocumentStyleRun> StyleRunsIn(const std::vector<DocumentStyleRun>& runs, const size_t begin,
                                          const size_t end) {
  uint8_t first = 0; // the style at `begin`: the last run starting at or before it
  for (const DocumentStyleRun& run : runs) {
    if (run.begin > begin) {
      break;
    }
    first = run.style;
  }
  std::vector<DocumentStyleRun> out;
  AppendStyleRun(out, 0, first);
  for (const DocumentStyleRun& run : runs) {
    if (run.begin > begin && run.begin < end) {
      AppendStyleRun(out, static_cast<uint32_t>(run.begin - begin), run.style);
    }
  }
  return out;
}

namespace {

/** A table's rows as text: each row's cells that have text, split by " | ". */
std::string TableText(const std::vector<std::vector<DocumentCell>>& rows) {
  std::string text;
  for (const std::vector<DocumentCell>& row : rows) {
    std::string line;
    for (const DocumentCell& cell : row) {
      if (!cell.text.empty()) {
        line += line.empty() ? "" : " | ";
        line += cell.text;
      }
    }
    if (!line.empty()) {
      text += text.empty() ? "" : "\n";
      text += line;
    }
  }
  return text;
}

void SplitText(DocumentBlock& block, std::vector<DocumentBlock>& out) {
  const std::string_view text = block.text;
  size_t at = 0;
  bool first = true;
  while (at < text.size()) {
    size_t end = text.size();
    size_t next = end;
    if (end - at > kDocumentBlockMaxBytes) {
      const std::string_view window = text.substr(at, kDocumentBlockMaxBytes);
      size_t cut = window.rfind('\n');
      if (cut == std::string_view::npos || cut == 0) {
        cut = window.rfind(' ');
      }
      if (cut != std::string_view::npos && cut > 0) {
        end = at + cut;
        next = end + 1; // the break itself goes
      } else {
        end = CharacterCut(text, at, at + kDocumentBlockMaxBytes);
        next = end;
      }
    }
    DocumentBlock part;
    const bool continues =
        !first && (block.kind == DocumentBlock::Kind::Item || block.kind == DocumentBlock::Kind::Heading);
    part.kind = continues ? DocumentBlock::Kind::Paragraph : block.kind;
    part.level = continues ? 0 : block.level;
    part.marker = first ? block.marker : std::string();
    part.text = std::string(text.substr(at, end - at));
    part.styles = StyleRunsIn(block.styles, at, end);
    if (!part.text.empty()) {
      out.push_back(std::move(part));
    }
    first = false;
    at = next;
  }
}

/** A long table cut between rows; a row too long for a block alone goes as text (SplitText). */
void SplitTable(DocumentBlock& block, std::vector<DocumentBlock>& out) {
  std::vector<std::vector<DocumentCell>> part;
  size_t part_bytes = 0;
  const auto flush = [&]() {
    if (part.empty()) {
      return;
    }
    for (size_t r = 0; r < part.size(); ++r) {
      for (DocumentCell& cell : part[r]) {
        cell.rowspan = std::min(cell.rowspan, static_cast<int>(part.size() - r)); // stops at the part's end
      }
    }
    DocumentBlock table;
    table.kind = DocumentBlock::Kind::Table;
    table.text = TableText(part);
    table.rows = std::move(part);
    out.push_back(std::move(table));
    part.clear();
    part_bytes = 0;
  };
  for (std::vector<DocumentCell>& row : block.rows) {
    std::vector<std::vector<DocumentCell>> alone{row};
    const size_t bytes = TableText(alone).size() + 1 + row.size() * kDocumentCellBytes;
    if (bytes > kDocumentBlockMaxBytes) {
      flush();
      DocumentBlock text;
      text.kind = DocumentBlock::Kind::Code;
      text.text = TableText(alone);
      SplitText(text, out);
      continue;
    }
    if (part_bytes + bytes > kDocumentBlockMaxBytes) {
      flush();
    }
    part.push_back(std::move(row));
    part_bytes += bytes;
  }
  flush();
}

} // namespace

size_t DocumentBlockBytes(const DocumentBlock& block) {
  if (block.kind == DocumentBlock::Kind::Figure) {
    return kDocumentBlockMaxBytes;
  }
  size_t cells = 0;
  for (const std::vector<DocumentCell>& row : block.rows) {
    cells += row.size();
  }
  return block.text.size() + cells * kDocumentCellBytes;
}

std::vector<DocumentBlock> SplitLongBlocks(std::vector<DocumentBlock> blocks) {
  const bool any_long = std::any_of(blocks.begin(), blocks.end(), [](const DocumentBlock& block) {
    return DocumentBlockBytes(block) > kDocumentBlockMaxBytes;
  });
  if (!any_long) {
    return blocks;
  }
  std::vector<DocumentBlock> out;
  out.reserve(blocks.size());
  for (DocumentBlock& block : blocks) {
    if (DocumentBlockBytes(block) <= kDocumentBlockMaxBytes) {
      out.push_back(std::move(block));
    } else if (block.kind == DocumentBlock::Kind::Table && !block.rows.empty()) {
      SplitTable(block, out);
    } else {
      SplitText(block, out);
    }
  }
  return out;
}

std::vector<DocumentBlock> DocumentBlocksOf(const DocumentFormat format, const std::string_view bytes) {
  switch (format) {
    case DocumentFormat::Markdown:
      return SplitLongBlocks(MarkdownBlocks(bytes));
    case DocumentFormat::Pdf:
      return SplitLongBlocks(PdfBlocks(bytes));
    case DocumentFormat::Html:
      return SplitLongBlocks(HtmlBlocks(bytes));
    case DocumentFormat::Text:
      break;
  }
  return SplitLongBlocks(TextBlocks(bytes));
}

ReadDocument ReadDocumentOf(std::string title, const DocumentFormat format, const std::string_view bytes) {
  ReadDocument read;
  read.title = std::move(title);
  read.simple_view = format == DocumentFormat::Html || format == DocumentFormat::Pdf;
  if (format == DocumentFormat::Pdf) {
    PdfText pdf = PdfReadText(bytes);
    read.blocks = SplitLongBlocks(std::move(pdf.blocks));
    if (read.blocks.empty()) {
      // An encrypted file is one the app cannot read (design § PDF); another with bytes has no text it can find.
      read.note_key = pdf.encrypted   ? kDocumentUnreadableNote
                      : bytes.empty() ? kDocumentEmptyNote
                                      : kDocumentPdfNoTextNote;
    }
    return read;
  }
  read.blocks = DocumentBlocksOf(format, bytes);
  if (read.blocks.empty()) {
    read.note_key = format == DocumentFormat::Html && HtmlHasScript(bytes)
                        ? kDocumentHtmlNeedsScriptsNote // a page only its scripts fill (IR009)
                        : kDocumentEmptyNote;
  }
  return read;
}

} // namespace pp::dude::present
