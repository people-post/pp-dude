#include "present/document/PdfText.h"

#include <zlib.h>

#include <cctype>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

bool IsPdfSpace(const char c) {
  return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
}

bool IsDelimiter(const char c) {
  return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' ||
         c == '%';
}

/** Inflates a zlib stream into `out`, at most `budget` bytes; what came before an error is kept. */
void Inflate(const std::string_view in, std::string& out, size_t& budget) {
  z_stream z{};
  if (in.size() > UINT_MAX || inflateInit(&z) != Z_OK) {
    return;
  }
  z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
  z.avail_in = static_cast<uInt>(in.size());
  char chunk[16384];
  int result = Z_OK;
  while (result == Z_OK && budget > 0) {
    z.next_out = reinterpret_cast<Bytef*>(chunk);
    z.avail_out = sizeof(chunk);
    result = inflate(&z, Z_NO_FLUSH);
    const size_t produced = sizeof(chunk) - z.avail_out;
    const size_t kept = produced < budget ? produced : budget;
    out.append(chunk, kept);
    budget -= kept;
    if (produced == 0 && result == Z_OK && z.avail_in == 0) {
      break; // the data ended before the stream did
    }
  }
  inflateEnd(&z);
}

void AppendUtf8(std::string& out, uint32_t code) {
  if ((code >= 0xD800 && code < 0xE000) || code > 0x10FFFF) {
    code = 0xFFFD; // a lone surrogate, or past Unicode: the replacement character
  }
  if (code < 0x80) {
    out += static_cast<char>(code);
  } else if (code < 0x800) {
    out += static_cast<char>(0xC0 | (code >> 6));
    out += static_cast<char>(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    out += static_cast<char>(0xE0 | (code >> 12));
    out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (code >> 18));
    out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  }
}

/**
 * A string's bytes as text: UTF-16BE after its byte order mark, else one byte a character (PDFDocEncoding is Latin-1
 * where it matters here). A string with zero bytes is a font's own two-byte codes: "" (nothing to read it with).
 */
std::string DecodeString(const std::string& bytes) {
  std::string out;
  if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFE &&
      static_cast<unsigned char>(bytes[1]) == 0xFF) {
    for (size_t i = 2; i + 1 < bytes.size(); i += 2) {
      uint32_t code = (static_cast<unsigned char>(bytes[i]) << 8) | static_cast<unsigned char>(bytes[i + 1]);
      if (code >= 0xD800 && code < 0xDC00 && i + 3 < bytes.size()) {
        const uint32_t low = (static_cast<unsigned char>(bytes[i + 2]) << 8) | static_cast<unsigned char>(bytes[i + 3]);
        if (low >= 0xDC00 && low < 0xE000) {
          code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
          i += 2;
        }
      }
      AppendUtf8(out, code); // an unpaired surrogate comes out as U+FFFD
    }
    return out;
  }
  if (bytes.find('\0') != std::string::npos) {
    return {};
  }
  for (const char c : bytes) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x20 || byte == '\t') {
      AppendUtf8(out, byte);
    }
  }
  return out;
}

/**
 * One content stream's text: its strings in drawing order, a line break where the text moves down. Operators take at
 * most 6 operands, so only the last few are kept, and a TJ array keeps its first kMaxArray parts: a stream of operands
 * with no operator stays small.
 */
class ContentText {
public:
  explicit ContentText(const std::string_view stream) : s_(stream) {}

  std::string Read() {
    while (pos_ < s_.size()) {
      const char c = s_[pos_];
      if (IsPdfSpace(c)) {
        ++pos_;
      } else if (c == '%') {
        SkipLine();
      } else if (c == '(') {
        Push(Operand{Operand::Kind::String, LiteralString(), 0});
      } else if ((c == '<' && Peek(1) == '<') || (c == '>' && Peek(1) == '>')) {
        pos_ += 2; // a dictionary's edges (marked content's properties): its names and numbers go with the operator
      } else if (c == '<') {
        Push(Operand{Operand::Kind::String, HexString(), 0});
      } else if (c == '[') {
        ++pos_;
        array_.clear();
        in_array_ = true;
      } else if (c == ']') {
        ++pos_;
        in_array_ = false;
        Push(Operand{Operand::Kind::Array, {}, 0});
      } else if (c == '/') {
        ++pos_;
        Word(); // a name
      } else if (std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.') {
        const std::string word(Word());
        const Operand number{Operand::Kind::Number, {}, std::strtod(word.c_str(), nullptr)};
        PushToArray(number); // a kern between a TJ's strings
        Push(number);
      } else {
        const std::string_view op = Word();
        if (op.empty()) {
          ++pos_; // a stray delimiter
        } else {
          Operator(op);
        }
      }
    }
    return std::move(text_);
  }

private:
  struct Operand {
    enum class Kind { Number, String, Array };
    Kind kind;
    std::string bytes;
    double number;
  };

  static constexpr size_t kMaxOperands = 8;
  static constexpr size_t kMaxArray = 4096;

  void Push(Operand operand) {
    if (operands_.size() == kMaxOperands) {
      operands_.erase(operands_.begin());
    }
    operands_.push_back(std::move(operand));
  }

  void PushToArray(const Operand& operand) {
    if (in_array_ && array_.size() < kMaxArray) {
      array_.push_back(operand);
    }
  }

  char Peek(const size_t ahead) const { return pos_ + ahead < s_.size() ? s_[pos_ + ahead] : '\0'; }

  void SkipLine() {
    while (pos_ < s_.size() && s_[pos_] != '\n' && s_[pos_] != '\r') {
      ++pos_;
    }
  }

  std::string_view Word() {
    const size_t start = pos_;
    while (pos_ < s_.size() && !IsPdfSpace(s_[pos_]) && !IsDelimiter(s_[pos_])) {
      ++pos_;
    }
    return s_.substr(start, pos_ - start);
  }

  std::string LiteralString() {
    std::string out;
    ++pos_; // (
    int depth = 1;
    while (pos_ < s_.size()) {
      const char c = s_[pos_++];
      if (c == '\\' && pos_ < s_.size()) {
        const char e = s_[pos_++];
        switch (e) {
          case 'n':
            out += '\n';
            break;
          case 'r':
            out += '\r';
            break;
          case 't':
            out += '\t';
            break;
          case 'b':
          case 'f':
            break;
          case '\r':
            if (pos_ < s_.size() && s_[pos_] == '\n') {
              ++pos_;
            }
            break;
          case '\n':
            break;
          default:
            if (e >= '0' && e <= '7') {
              int value = e - '0';
              for (int digits = 1; digits < 3 && pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '7'; ++digits) {
                value = value * 8 + (s_[pos_++] - '0');
              }
              out += static_cast<char>(value & 0xFF);
            } else {
              out += e; // \( \) \\ and any other: the character itself
            }
        }
        continue;
      }
      if (c == '(') {
        ++depth;
      } else if (c == ')' && --depth == 0) {
        break;
      }
      out += c;
    }
    PushToArray(Operand{Operand::Kind::String, out, 0});
    return out;
  }

  std::string HexString() {
    std::string out;
    ++pos_; // <
    int high = -1;
    while (pos_ < s_.size() && s_[pos_] != '>') {
      const char c = s_[pos_++];
      int value = -1;
      if (c >= '0' && c <= '9') {
        value = c - '0';
      } else if (c >= 'a' && c <= 'f') {
        value = c - 'a' + 10;
      } else if (c >= 'A' && c <= 'F') {
        value = c - 'A' + 10;
      }
      if (value < 0) {
        continue;
      }
      if (high < 0) {
        high = value;
      } else {
        out += static_cast<char>((high << 4) | value);
        high = -1;
      }
    }
    if (high >= 0) {
      out += static_cast<char>(high << 4);
    }
    ++pos_; // >
    PushToArray(Operand{Operand::Kind::String, out, 0});
    return out;
  }

  void NewLine() {
    if (!text_.empty() && text_.back() != '\n') {
      text_ += '\n';
    }
  }

  void Show(const std::string& bytes) { text_ += DecodeString(bytes); }

  void Operator(const std::string_view op) {
    if (op == "BI") {
      // An inline image: its bytes run from ID to EI.
      const size_t end = s_.find("EI", pos_);
      pos_ = end == std::string_view::npos ? s_.size() : end + 2;
    } else if (op == "Tj" && LastIs(Operand::Kind::String)) {
      Show(operands_.back().bytes);
    } else if (op == "TJ") {
      for (const Operand& part : array_) {
        if (part.kind == Operand::Kind::String) {
          Show(part.bytes);
        } else if (part.number < -250 && !text_.empty() && text_.back() != ' ' && text_.back() != '\n') {
          text_ += ' '; // a wide kern is a space between words
        }
      }
    } else if ((op == "'" || op == "\"") && LastIs(Operand::Kind::String)) {
      NewLine();
      Show(operands_.back().bytes);
    } else if (op == "T*" || op == "ET") {
      NewLine();
    } else if ((op == "Td" || op == "TD") && operands_.size() >= 2) {
      const double dx = operands_[operands_.size() - 2].number;
      const double dy = operands_.back().number;
      if (dy != 0) {
        NewLine();
      } else if (dx > 0 && !text_.empty() && text_.back() != ' ' && text_.back() != '\n') {
        text_ += ' ';
      }
    } else if (op == "Tm") {
      NewLine();
    }
    operands_.clear();
    array_.clear();
  }

  bool LastIs(const Operand::Kind kind) const { return !operands_.empty() && operands_.back().kind == kind; }

  std::string_view s_;
  size_t pos_ = 0;
  bool in_array_ = false;
  std::vector<Operand> array_;
  std::vector<Operand> operands_;
  std::string text_;
};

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
    std::string line = text.substr(start, end - start);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) {
      line.pop_back();
    }
    size_t lead = 0;
    while (lead < line.size() && (line[lead] == ' ' || line[lead] == '\t')) {
      ++lead;
    }
    line.erase(0, lead);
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

/** Flate is the stream's one filter, with no predictor (Flate after ASCII85, or an image's predictor, is not text). */
bool OnlyFlate(const std::string_view dictionary) {
  size_t decodes = 0;
  for (size_t at = dictionary.find("Decode"); at != std::string_view::npos; at = dictionary.find("Decode", at + 6)) {
    ++decodes;
  }
  return decodes == 1 && dictionary.find("/FlateDecode") != std::string_view::npos;
}

} // namespace

std::vector<DocumentBlock> PdfBlocks(const std::string_view bytes) {
  std::vector<DocumentBlock> blocks;
  if (bytes.substr(0, 1024).find("%PDF-") == std::string_view::npos) {
    return blocks;
  }
  size_t budget = kPdfMaxInflatedBytes;
  size_t at = 0;
  size_t previous_end = 0; // a stream's dictionary is looked for after the stream before it, so the scan stays linear
  while (budget > 0) {
    const size_t keyword = bytes.find("stream", at);
    if (keyword == std::string_view::npos) {
      break;
    }
    at = keyword + 6;
    if (keyword >= 3 && bytes.substr(keyword - 3, 3) == "end") {
      continue; // "endstream"
    }
    size_t start = at;
    if (start < bytes.size() && bytes[start] == '\r') {
      ++start;
    }
    if (start < bytes.size() && bytes[start] == '\n') {
      ++start;
    }
    const size_t end = bytes.find("endstream", start);
    if (end == std::string_view::npos) {
      break;
    }
    at = end + 9;
    // The stream's dictionary: from its object's start (or the stream before it) to the keyword.
    const std::string_view before = bytes.substr(previous_end, keyword - previous_end);
    previous_end = at;
    const size_t object = before.rfind(" obj");
    const std::string_view dictionary = object == std::string_view::npos ? before : before.substr(object);
    std::string_view data = bytes.substr(start, end - start);
    while (!data.empty() && (data.back() == '\n' || data.back() == '\r')) {
      data.remove_suffix(1);
    }
    std::string content;
    if (dictionary.find("/Filter") == std::string_view::npos) {
      const size_t take = data.size() < budget ? data.size() : budget;
      content.assign(data.substr(0, take));
      budget -= take;
    } else if (OnlyFlate(dictionary)) {
      Inflate(data, content, budget);
    } else {
      continue; // pictures, predictors and the other filters: no text to read here
    }
    if (content.find("BT") == std::string::npos) {
      continue; // fonts, pictures, object and cross-reference streams
    }
    const std::string text = Tidy(ContentText(content).Read());
    if (text.empty()) {
      continue;
    }
    if (!blocks.empty()) {
      blocks.push_back({DocumentBlock::Kind::Rule, 0, {}, {}});
    }
    blocks.push_back({DocumentBlock::Kind::Lines, 0, {}, text});
  }
  return blocks;
}

} // namespace pp::dude::present
