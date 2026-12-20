#include "present/document/PdfObjects.h"

#include "present/document/PdfFilters.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace pp::dude::present {
namespace {

constexpr int kMaxDepth = 64;    // arrays and dictionaries inside each other
constexpr int kMaxResolve = 16;  // references followed to reach a value
constexpr int kMaxSections = 64; // cross-reference sections in a /Prev chain
constexpr int kMaxFilters = 8;   // filters on one stream
constexpr uint32_t kMaxObjectNumber = 1u << 24;
constexpr size_t kMaxStreamObjects = 1u << 20;  // objects in one object stream
constexpr int kMaxLoadDepth = 32;               // objects loaded while loading another (a /Length in another stream)
constexpr size_t kMaxStringBytes = 1u << 20;    // a string's bytes kept (the rest is read past)
constexpr size_t kMaxSpaceBeforeEndstream = 64; // whitespace between a stream's data and its "endstream"
constexpr size_t kSharedStringBytes = sizeof(std::string) + 32; // a PdfBytes' block beyond its bytes (estimated)

bool IsSpace(const char c) {
  return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
}

bool IsDelimiter(const char c) {
  return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' ||
         c == '%';
}

bool IsRegular(const char c) {
  return !IsSpace(c) && !IsDelimiter(c);
}

int HexValue(const char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

bool IsDigits(const std::string_view word) {
  return !word.empty() && std::all_of(word.begin(), word.end(), [](const char c) { return c >= '0' && c <= '9'; });
}

const PdfObject& NullObject() {
  static const PdfObject null;
  return null;
}

const std::vector<PdfObject>& NoItems() {
  static const std::vector<PdfObject> none;
  return none;
}

} // namespace

// --- PdfObject --------------------------------------------------------------------------------------------------

const PdfObject& PdfObject::Get(const std::string_view key) const {
  if (!IsDict() || !items) {
    return NullObject();
  }
  for (size_t i = 0; i < items->keys.size(); ++i) {
    if (items->keys[i] == key) {
      return items->values[i];
    }
  }
  return NullObject();
}

const std::vector<PdfObject>& PdfObject::Array() const {
  return type == Type::Array && items ? items->values : NoItems();
}

int64_t PdfObject::Int(const int64_t fallback) const {
  if (type != Type::Number || std::isnan(number)) {
    return fallback;
  }
  constexpr double kLimit = 9.0e18;
  return static_cast<int64_t>(std::clamp(number, -kLimit, kLimit));
}

std::optional<double> PdfNumber(const std::string_view word) {
  size_t i = 0;
  bool negative = false;
  // Some writers put two signs ("--5"): the last one counts.
  while (i < word.size() && (word[i] == '-' || word[i] == '+')) {
    negative = word[i] == '-';
    ++i;
  }
  double value = 0;
  bool digits = false;
  for (; i < word.size() && word[i] >= '0' && word[i] <= '9'; ++i) {
    value = value * 10 + (word[i] - '0');
    digits = true;
  }
  if (i < word.size() && word[i] == '.') {
    ++i;
    double scale = 0.1;
    for (; i < word.size() && word[i] >= '0' && word[i] <= '9'; ++i) {
      value += (word[i] - '0') * scale;
      scale /= 10;
      digits = true;
    }
  }
  if (!digits || i != word.size() || !std::isfinite(value)) {
    return std::nullopt;
  }
  return negative ? -value : value;
}

// --- PdfLexer ---------------------------------------------------------------------------------------------------

PdfLexer::PdfLexer(const std::string_view bytes, PdfBudget& budget, const size_t max_items, const int kept_depth)
    : bytes_(bytes), budget_(budget), max_items_(max_items), kept_depth_(kept_depth) {}

void PdfLexer::Stop() {
  spent_ = true;
  pos_ = bytes_.size(); // nothing more is read: every loop over this lexer ends
}

bool PdfLexer::Walked(const size_t from) {
  const size_t walked = pos_ - from;
  if (walked > budget_.lexed_bytes) {
    budget_.lexed_bytes = 0;
    Stop();
    return false;
  }
  budget_.lexed_bytes -= walked;
  return true;
}

bool PdfLexer::Kept(const size_t size) {
  // A kept string's bytes are shared (PdfBytes): their own block on the heap.
  const size_t bytes = size == 0 ? 0 : size + kSharedStringBytes;
  if (bytes > budget_.value_bytes) {
    budget_.value_bytes = 0;
    Stop();
    return false;
  }
  budget_.value_bytes -= bytes;
  return true;
}

bool PdfLexer::AtEnd() {
  if (budget_.lexed_bytes == 0 && pos_ < bytes_.size()) {
    Stop();
    return true;
  }
  const size_t from = pos_;
  while (pos_ < bytes_.size()) {
    const char c = bytes_[pos_];
    if (IsSpace(c)) {
      ++pos_;
    } else if (c == '%') {
      while (pos_ < bytes_.size() && bytes_[pos_] != '\n' && bytes_[pos_] != '\r') {
        ++pos_;
      }
    } else {
      break;
    }
  }
  return !Walked(from) || pos_ >= bytes_.size();
}

bool PdfLexer::Count() {
  if (spent_ || budget_.values == 0 || budget_.value_bytes < sizeof(PdfObject)) {
    Stop();
    return false;
  }
  --budget_.values;
  budget_.value_bytes -= sizeof(PdfObject);
  return true;
}

std::string_view PdfLexer::Word() {
  const size_t start = pos_;
  while (pos_ < bytes_.size() && IsRegular(bytes_[pos_])) {
    ++pos_;
  }
  if (!Walked(start)) {
    return {};
  }
  return bytes_.substr(start, pos_ - start);
}

std::string_view PdfLexer::Keyword() {
  if (AtEnd() || !IsRegular(bytes_[pos_])) {
    return {};
  }
  const size_t start = pos_;
  const std::string_view word = Word();
  if (spent_) {
    return {};
  }
  if (PdfNumber(word) || word == "true" || word == "false" || word == "null") {
    pos_ = start;
    return {};
  }
  return word;
}

PdfObject PdfLexer::Next(std::string* keyword, const bool refs) {
  if (keyword) {
    keyword->clear();
  }
  return Value(0, keyword, refs);
}

PdfObject PdfLexer::Value(const int depth, std::string* keyword, const bool refs) {
  PdfObject object;
  if (AtEnd() || !Count()) {
    return object;
  }
  if (depth > kMaxDepth) {
    Stop();
    return object;
  }
  const bool keep = depth < kept_depth_; // this value's items are kept
  const char c = bytes_[pos_];
  if (c == '/') {
    ++pos_;
    object.type = PdfObject::Type::Name;
    object.text = Name();
    return object;
  }
  if (c == '(') {
    ++pos_;
    object.type = PdfObject::Type::String;
    object.text = LiteralString();
    return object;
  }
  if (c == '<' && pos_ + 1 < bytes_.size() && bytes_[pos_ + 1] == '<') {
    pos_ += 2;
    auto items = std::make_shared<PdfContainer>();
    while (!AtEnd()) {
      if (bytes_[pos_] == '>') {
        pos_ += pos_ + 1 < bytes_.size() && bytes_[pos_ + 1] == '>' ? 2 : 1;
        break;
      }
      if (bytes_[pos_] != '/') {
        // Not a key: a value where a key should be, or a keyword (a dictionary never closed). Step over a value; stop
        // at a keyword, which is the caller's.
        const size_t before = pos_;
        std::string word;
        (void)Value(depth + 1, &word, refs);
        if (!word.empty()) {
          break;
        }
        if (pos_ == before) {
          ++pos_;
        }
        continue;
      }
      ++pos_;
      std::string key = Name();
      std::string word;
      PdfObject value = Value(depth + 1, &word, refs);
      if (!word.empty()) {
        break; // `/Key endobj`: the dictionary was never closed
      }
      if (keep && items->keys.size() < max_items_) {
        items->keys.push_back(std::move(key));
        items->values.push_back(std::move(value));
      }
    }
    object.type = PdfObject::Type::Dict;
    object.items = std::move(items);
    return object;
  }
  if (c == '<') {
    ++pos_;
    object.type = PdfObject::Type::String;
    object.text = HexString();
    return object;
  }
  if (c == '[') {
    ++pos_;
    auto items = std::make_shared<PdfContainer>();
    while (!AtEnd()) {
      if (bytes_[pos_] == ']') {
        ++pos_;
        break;
      }
      const size_t before = pos_;
      std::string word;
      PdfObject value = Value(depth + 1, &word, refs);
      if (!word.empty()) {
        break; // a keyword: the array was never closed
      }
      if (pos_ == before) {
        ++pos_; // a stray delimiter
        continue;
      }
      if (keep && items->values.size() < max_items_) {
        items->values.push_back(std::move(value));
      }
    }
    object.type = PdfObject::Type::Array;
    object.items = std::move(items);
    return object;
  }
  if (!IsRegular(c)) {
    ++pos_; // a stray ')', '>', ']', '{' or '}': nothing
    return object;
  }
  const size_t start = pos_;
  const std::string_view word = Word();
  if (spent_) {
    return object;
  }
  if (const std::optional<double> number = PdfNumber(word)) {
    object.type = PdfObject::Type::Number;
    object.number = *number;
    if (refs && IsDigits(word)) {
      // `n g R`: a reference.
      const size_t after = pos_;
      if (!AtEnd()) {
        const std::string_view generation = Word();
        if (spent_) {
          return object;
        }
        if (IsDigits(generation) && !AtEnd() && bytes_[pos_] == 'R' &&
            (pos_ + 1 == bytes_.size() || !IsRegular(bytes_[pos_ + 1])) && word.size() <= 10 &&
            generation.size() <= 10) {
          ++pos_;
          object.type = PdfObject::Type::Ref;
          object.ref_number = static_cast<uint32_t>(std::min(*number, 4294967295.0));
          object.ref_generation = static_cast<uint32_t>(std::min(*PdfNumber(generation), 4294967295.0));
          return object;
        }
      }
      if (spent_) {
        return object;
      }
      pos_ = after;
    }
    return object;
  }
  if (word == "true" || word == "false") {
    object.type = PdfObject::Type::Bool;
    object.boolean = word == "true";
    return object;
  }
  if (word == "null") {
    return object;
  }
  pos_ = start; // a keyword: the caller's
  if (keyword) {
    *keyword = std::string(word);
  } else {
    pos_ += word.size(); // no one takes it: step over
  }
  return object;
}

std::string PdfLexer::Name() {
  const size_t start = pos_;
  std::string name;
  while (pos_ < bytes_.size() && IsRegular(bytes_[pos_])) {
    char c = bytes_[pos_++];
    if (c == '#' && pos_ + 1 < bytes_.size() && HexValue(bytes_[pos_]) >= 0 && HexValue(bytes_[pos_ + 1]) >= 0) {
      c = static_cast<char>((HexValue(bytes_[pos_]) << 4) | HexValue(bytes_[pos_ + 1]));
      pos_ += 2;
    }
    if (name.size() < kMaxStringBytes) {
      name += c;
    }
  }
  if (!Walked(start) || !Kept(name.size())) {
    return {};
  }
  return name;
}

std::string PdfLexer::LiteralString() {
  const size_t start = pos_;
  std::string out;
  const auto put = [&out](const char c) {
    if (out.size() < kMaxStringBytes) {
      out += c;
    }
  };
  int depth = 1;
  while (pos_ < bytes_.size()) {
    const char c = bytes_[pos_++];
    if (c == '\\' && pos_ < bytes_.size()) {
      const char e = bytes_[pos_++];
      switch (e) {
        case 'n':
          put('\n');
          break;
        case 'r':
          put('\r');
          break;
        case 't':
          put('\t');
          break;
        case 'b':
          put('\b');
          break;
        case 'f':
          put('\f');
          break;
        case '\r':
          if (pos_ < bytes_.size() && bytes_[pos_] == '\n') {
            ++pos_;
          }
          break;
        case '\n':
          break;
        default:
          if (e >= '0' && e <= '7') {
            int value = e - '0';
            for (int digits = 1; digits < 3 && pos_ < bytes_.size() && bytes_[pos_] >= '0' && bytes_[pos_] <= '7';
                 ++digits) {
              value = value * 8 + (bytes_[pos_++] - '0');
            }
            put(static_cast<char>(value & 0xFF));
          } else {
            put(e); // \( \) \\ and any other: the character itself
          }
      }
      continue;
    }
    if (c == '(') {
      ++depth;
    } else if (c == ')' && --depth == 0) {
      break;
    }
    put(c);
  }
  if (!Walked(start) || !Kept(out.size())) {
    return {};
  }
  return out;
}

std::string PdfLexer::HexString() {
  const size_t start = pos_;
  std::string out;
  int high = -1;
  while (pos_ < bytes_.size() && bytes_[pos_] != '>') {
    const int value = HexValue(bytes_[pos_++]);
    if (value < 0) {
      continue;
    }
    if (high < 0) {
      high = value;
    } else {
      if (out.size() < kMaxStringBytes) {
        out += static_cast<char>((high << 4) | value);
      }
      high = -1;
    }
  }
  if (high >= 0 && out.size() < kMaxStringBytes) {
    out += static_cast<char>(high << 4);
  }
  if (pos_ < bytes_.size()) {
    ++pos_; // >
  }
  if (!Walked(start) || !Kept(out.size())) {
    return {};
  }
  return out;
}

// --- PdfDocument ------------------------------------------------------------------------------------------------

PdfDocument::PdfDocument(const std::string_view bytes, PdfBudget& budget) : bytes_(bytes), budget_(budget) {
  const bool read = ReadCrossReferences();
  if (!read || !Resolve(trailer_.Get("Root")).IsDict()) {
    Scan(); // no usable cross-reference: the objects as the file has them
  }
}

bool PdfDocument::ReadCrossReferences() {
  const size_t at = bytes_.rfind("startxref");
  if (at == std::string_view::npos) {
    return false;
  }
  PdfLexer lexer(bytes_.substr(at + 9), budget_);
  const PdfObject offset = lexer.Next(nullptr, false);
  if (!offset.Is(PdfObject::Type::Number) || offset.number < 0 || offset.number >= static_cast<double>(bytes_.size())) {
    return false;
  }
  std::unordered_set<size_t> seen;
  return ReadSection(static_cast<size_t>(offset.number), seen, 0);
}

bool PdfDocument::ReadSection(const size_t offset, std::unordered_set<size_t>& seen, const int depth) {
  if (offset >= bytes_.size() || depth >= kMaxSections || !seen.insert(offset).second) {
    return false;
  }
  PdfLexer lexer(bytes_, budget_);
  lexer.Seek(offset);
  PdfObject dictionary;
  if (lexer.Keyword() == "xref") {
    if (!ReadTable(lexer)) {
      return false;
    }
    dictionary = lexer.Next();
    if (!dictionary.IsDict()) {
      return false;
    }
    // A hybrid file's table names a cross-reference stream for the objects in object streams.
    const PdfObject& xref_stream = dictionary.Get("XRefStm");
    if (xref_stream.Is(PdfObject::Type::Number) && xref_stream.number >= 0 &&
        xref_stream.number < static_cast<double>(bytes_.size())) {
      (void)ReadSection(static_cast<size_t>(xref_stream.number), seen, depth + 1);
    }
  } else {
    bool header = false;
    dictionary = ParseAt(offset, std::nullopt, &header);
    if (!header || !dictionary.Is(PdfObject::Type::Stream) || !dictionary.Get("Type").IsName("XRef") ||
        !ReadXrefStream(dictionary)) {
      return false;
    }
  }
  if (trailer_.type == PdfObject::Type::Null) {
    trailer_ = dictionary; // the newest section's
  }
  const PdfObject& previous = dictionary.Get("Prev");
  if (previous.Is(PdfObject::Type::Number) && previous.number >= 0 &&
      previous.number < static_cast<double>(bytes_.size())) {
    (void)ReadSection(static_cast<size_t>(previous.number), seen, depth + 1);
  }
  return true;
}

bool PdfDocument::ReadTable(PdfLexer& lexer) {
  while (!lexer.AtEnd()) {
    if (lexer.Keyword() == "trailer") {
      return true;
    }
    const PdfObject first = lexer.Next(nullptr, false);
    const PdfObject count = lexer.Next(nullptr, false);
    if (!first.Is(PdfObject::Type::Number) || !count.Is(PdfObject::Type::Number) || first.number < 0 ||
        count.number < 0 || count.number > static_cast<double>(bytes_.size() / 18 + 1)) {
      return false;
    }
    // A first number past every object's (300 digits, say): its entries are read past, none kept.
    const auto start = static_cast<uint64_t>(std::min(first.number, static_cast<double>(kMaxObjectNumber)));
    for (uint64_t i = 0; i < static_cast<uint64_t>(count.number); ++i) {
      const PdfObject offset = lexer.Next(nullptr, false);
      (void)lexer.Next(nullptr, false); // the generation
      const std::string_view kind = lexer.Keyword();
      if (!offset.Is(PdfObject::Type::Number) || (kind != "n" && kind != "f")) {
        return false;
      }
      const uint64_t number = start + i;
      if (number >= kMaxObjectNumber) {
        continue;
      }
      Entry entry;
      entry.kind = kind == "n" ? Entry::Kind::InFile : Entry::Kind::Free;
      entry.offset = static_cast<size_t>(std::clamp(offset.number, 0.0, static_cast<double>(bytes_.size())));
      (void)entries_.emplace(static_cast<uint32_t>(number), entry); // a newer section's entry stays
    }
  }
  return false;
}

bool PdfDocument::ReadXrefStream(const PdfObject& stream) {
  const std::vector<PdfObject>& widths = stream.Get("W").Array();
  if (widths.size() < 3) {
    return false;
  }
  int w[3];
  int row = 0;
  for (int i = 0; i < 3; ++i) {
    w[i] = static_cast<int>(widths[i].Int(-1));
    if (w[i] < 0 || w[i] > 8) {
      return false;
    }
    row += w[i];
  }
  if (row == 0) {
    return false;
  }
  const std::shared_ptr<const PdfStreamBytes> stored = StreamData(stream);
  if (!stored) {
    return false;
  }
  const std::string_view data = stored->View();
  std::vector<std::pair<int64_t, int64_t>> ranges;
  const std::vector<PdfObject>& index = stream.Get("Index").Array();
  for (size_t i = 0; i + 1 < index.size(); i += 2) {
    ranges.emplace_back(index[i].Int(-1), index[i + 1].Int(-1));
  }
  if (ranges.empty()) {
    ranges.emplace_back(0, stream.Get("Size").Int(-1));
  }
  const auto field = [data](size_t at, const int width) {
    uint64_t value = 0;
    for (int i = 0; i < width; ++i) {
      value = (value << 8) | static_cast<unsigned char>(data[at + i]);
    }
    return value;
  };
  size_t at = 0;
  for (const auto& [first, count] : ranges) {
    if (first < 0 || count < 0) {
      return false;
    }
    for (int64_t i = 0; i < count && at + row <= data.size(); ++i, at += row) {
      const uint64_t type = w[0] == 0 ? 1 : field(at, w[0]);
      const uint64_t second = field(at + w[0], w[1]);
      const uint64_t third = field(at + w[0] + w[1], w[2]);
      const auto number = static_cast<uint64_t>(first) + static_cast<uint64_t>(i);
      if (number >= kMaxObjectNumber) {
        continue;
      }
      Entry entry;
      if (type == 0) {
        entry.kind = Entry::Kind::Free;
      } else if (type == 1) {
        entry.offset = static_cast<size_t>(std::min<uint64_t>(second, SIZE_MAX));
      } else if (type == 2) {
        entry.kind = Entry::Kind::InStream;
        entry.stream = static_cast<uint32_t>(std::min<uint64_t>(second, kMaxObjectNumber));
        entry.index = static_cast<uint32_t>(std::min<uint64_t>(third, kMaxStreamObjects));
      } else {
        continue; // a type a later version may define: as if absent
      }
      (void)entries_.emplace(static_cast<uint32_t>(number), entry);
    }
  }
  return true;
}

void PdfDocument::Scan() {
  if (scanned_) {
    return;
  }
  scanned_ = true;
  // Each `n g obj`, in one pass: "obj" found, the two numbers read backwards.
  for (size_t at = bytes_.find("obj"); at != std::string_view::npos; at = bytes_.find("obj", at + 3)) {
    if (at + 3 < bytes_.size() && IsRegular(bytes_[at + 3])) {
      continue; // "objstm", ...
    }
    size_t i = at;
    const auto digits_back = [this, &i]() {
      const size_t end = i;
      while (i > 0 && bytes_[i - 1] >= '0' && bytes_[i - 1] <= '9' && end - i < 10) {
        --i;
      }
      return end - i;
    };
    const auto spaces_back = [this, &i]() {
      const size_t end = i;
      while (i > 0 && IsSpace(bytes_[i - 1])) {
        --i;
      }
      return end - i;
    };
    if (spaces_back() == 0 || digits_back() == 0 || spaces_back() == 0) {
      continue;
    }
    const size_t number_end = i;
    if (digits_back() == 0 || (i > 0 && IsRegular(bytes_[i - 1]))) {
      continue;
    }
    const std::optional<double> number = PdfNumber(bytes_.substr(i, number_end - i));
    if (!number || *number >= kMaxObjectNumber) {
      continue;
    }
    Entry entry;
    entry.offset = i;
    scan_entries_[static_cast<uint32_t>(*number)] = entry; // a later definition wins, as an update would
    scan_order_.push_back(i);
  }
  // The trailer: the last `trailer` dictionary with a /Root; else a cross-reference stream's; else the catalog itself.
  PdfObject found;
  for (size_t at = bytes_.find("trailer"); at != std::string_view::npos; at = bytes_.find("trailer", at + 7)) {
    PdfLexer lexer(bytes_.substr(at + 7), budget_);
    PdfObject dictionary = lexer.Next();
    if (dictionary.IsDict() && dictionary.Get("Root").Is(PdfObject::Type::Ref)) {
      found = std::move(dictionary);
    }
  }
  const auto object_around = [this](const size_t at) -> std::optional<uint32_t> {
    const auto after = std::upper_bound(scan_order_.begin(), scan_order_.end(), at);
    if (after == scan_order_.begin()) {
      return std::nullopt;
    }
    PdfLexer lexer(bytes_.substr(*(after - 1)), budget_);
    const PdfObject number = lexer.Next(nullptr, false);
    if (!number.Is(PdfObject::Type::Number) || number.number < 0 || number.number >= kMaxObjectNumber) {
      return std::nullopt;
    }
    return static_cast<uint32_t>(number.number);
  };
  if (found.type == PdfObject::Type::Null) {
    for (size_t at = bytes_.find("/XRef"); at != std::string_view::npos; at = bytes_.find("/XRef", at + 5)) {
      if (const std::optional<uint32_t> number = object_around(at)) {
        PdfObject object = Get(*number);
        if (object.Get("Type").IsName("XRef") && object.Get("Root").Is(PdfObject::Type::Ref)) {
          found = std::move(object);
        }
      }
    }
  }
  if (found.type == PdfObject::Type::Null) {
    for (size_t at = bytes_.find("/Catalog"); at != std::string_view::npos; at = bytes_.find("/Catalog", at + 8)) {
      if (const std::optional<uint32_t> number = object_around(at);
          number && Get(*number).Get("Type").IsName("Catalog")) {
        auto items = std::make_shared<PdfContainer>();
        PdfObject root;
        root.type = PdfObject::Type::Ref;
        root.ref_number = *number;
        items->keys.emplace_back("Root");
        items->values.push_back(root);
        found.type = PdfObject::Type::Dict;
        found.items = std::move(items);
      }
    }
  }
  if (found.type != PdfObject::Type::Null && !Resolve(trailer_.Get("Root")).IsDict()) {
    trailer_ = std::move(found);
  }
  // Objects in object streams the scan found (an entry the file defines directly wins).
  for (size_t at = bytes_.find("/ObjStm"); at != std::string_view::npos; at = bytes_.find("/ObjStm", at + 7)) {
    const std::optional<uint32_t> number = object_around(at);
    const ObjectStream* stream = number ? LoadObjectStream(*number) : nullptr;
    if (!stream) {
      continue;
    }
    for (size_t index = 0; index < stream->objects.size(); ++index) {
      Entry entry;
      entry.kind = Entry::Kind::InStream;
      entry.stream = *number;
      entry.index = static_cast<uint32_t>(index);
      (void)scan_entries_.emplace(stream->objects[index].first, entry);
    }
  }
}

PdfObject PdfDocument::ParseAt(const size_t offset, const std::optional<uint32_t> expected, bool* header) {
  *header = false;
  PdfLexer lexer(bytes_, budget_);
  lexer.Seek(offset);
  const PdfObject number = lexer.Next(nullptr, false);
  const PdfObject generation = lexer.Next(nullptr, false);
  if (!number.Is(PdfObject::Type::Number) || !generation.Is(PdfObject::Type::Number) || lexer.Keyword() != "obj" ||
      (expected && number.number != static_cast<double>(*expected))) {
    return {};
  }
  *header = true;
  std::string keyword;
  PdfObject value = lexer.Next(&keyword);
  if (value.Is(PdfObject::Type::Dict) && lexer.Keyword() == "stream") {
    size_t start = lexer.Pos();
    if (start < bytes_.size() && bytes_[start] == '\r') {
      ++start;
    }
    if (start < bytes_.size() && bytes_[start] == '\n') {
      ++start;
    }
    value.stream = StreamBytes(value, start);
    value.type = PdfObject::Type::Stream;
  }
  return value;
}

std::string_view PdfDocument::StreamBytes(const PdfObject& dictionary, const size_t start) {
  const PdfObject length = Resolve(dictionary.Get("Length"));
  const bool length_fits = length.Is(PdfObject::Type::Number) && length.number >= 0 &&
                           length.number <= static_cast<double>(bytes_.size() - start);
  if (length_fits) {
    size_t after = start + static_cast<size_t>(length.number);
    // A line end or a few spaces; not a walk over a long run of them (each stream's /Length could point there).
    for (size_t k = 0; k < kMaxSpaceBeforeEndstream && after < bytes_.size() && IsSpace(bytes_[after]); ++k) {
      ++after;
    }
    if (bytes_.substr(after, 9) == "endstream") {
      return bytes_.substr(start, static_cast<size_t>(length.number));
    }
  }
  // A wrong length (often after an edit by hand): up to the next "endstream", its line end not counted.
  const size_t end = EndstreamAfter(start);
  if (end != std::string_view::npos) {
    size_t stop = end;
    if (stop > start && bytes_[stop - 1] == '\n') {
      --stop;
    }
    if (stop > start && bytes_[stop - 1] == '\r') {
      --stop;
    }
    return bytes_.substr(start, stop - start);
  }
  return length_fits ? bytes_.substr(start, static_cast<size_t>(length.number)) : std::string_view();
}

size_t PdfDocument::EndstreamAfter(const size_t from) {
  if (!endstreams_found_) {
    endstreams_found_ = true;
    for (size_t at = bytes_.find("endstream"); at != std::string_view::npos; at = bytes_.find("endstream", at + 9)) {
      endstreams_.push_back(at);
    }
  }
  const auto found = std::lower_bound(endstreams_.begin(), endstreams_.end(), from);
  return found == endstreams_.end() ? std::string_view::npos : *found;
}

PdfObject PdfDocument::Resolve(const PdfObject& object) {
  PdfObject current = object;
  for (int hops = 0; current.Is(PdfObject::Type::Ref); ++hops) {
    if (hops == kMaxResolve) {
      return {};
    }
    current = Get(current.ref_number);
  }
  return current;
}

PdfObject PdfDocument::Get(const uint32_t number) {
  if (const auto cached = cache_.find(number); cached != cache_.end()) {
    return cached->second;
  }
  if (number >= kMaxObjectNumber || !loading_.insert(number).second) {
    return {}; // an object that needs itself (a /Length in its own stream, an object stream inside itself)
  }
  if (load_depth_ >= kMaxLoadDepth) {
    loading_.erase(number);
    return {}; // a chain of loads (each stream's /Length in the next stream): not kept, so a shallower ask reads it
  }
  ++load_depth_;
  PdfObject object = Load(number);
  --load_depth_;
  loading_.erase(number);
  cache_[number] = object;
  return object;
}

PdfObject PdfDocument::Load(const uint32_t number) {
  const auto from = [this, number](const Entry& entry, bool* found) -> PdfObject {
    *found = false;
    if (entry.kind == Entry::Kind::InFile) {
      PdfObject object = ParseAt(entry.offset, number, found);
      return object;
    }
    if (entry.kind == Entry::Kind::InStream) {
      const ObjectStream* stream = LoadObjectStream(entry.stream);
      if (!stream) {
        return {};
      }
      size_t index = entry.index;
      if (index >= stream->objects.size() || stream->objects[index].first != number) {
        // The index is wrong: look the number up.
        const auto place = stream->index_of.find(number);
        if (place == stream->index_of.end()) {
          return {};
        }
        index = place->second;
      }
      *found = true;
      PdfLexer lexer(stream->data->View(), budget_);
      lexer.Seek(stream->objects[index].second);
      return lexer.Next(); // no streams in an object stream
    }
    return {};
  };
  bool found = false;
  if (const auto entry = entries_.find(number); entry != entries_.end()) {
    if (entry->second.kind == Entry::Kind::Free) {
      return {};
    }
    PdfObject object = from(entry->second, &found);
    if (found) {
      return object;
    }
  }
  // Not where the cross-reference says (or not in it): where the file has it.
  Scan();
  if (const auto entry = scan_entries_.find(number); entry != scan_entries_.end()) {
    return from(entry->second, &found);
  }
  return {};
}

const PdfDocument::ObjectStream* PdfDocument::LoadObjectStream(const uint32_t number) {
  if (const auto cached = object_streams_.find(number); cached != object_streams_.end()) {
    return cached->second.get();
  }
  object_streams_[number] = nullptr; // a stream reached again while it loads is none
  const PdfObject stream = Get(number);
  const int64_t count = stream.Get("N").Int(-1);
  const int64_t first = stream.Get("First").Int(-1);
  if (!stream.Is(PdfObject::Type::Stream) || count < 0 || static_cast<uint64_t>(count) > kMaxStreamObjects ||
      first < 0) {
    return nullptr;
  }
  std::shared_ptr<const PdfStreamBytes> data = StreamData(stream);
  if (!data || static_cast<uint64_t>(first) > data->View().size()) {
    return nullptr;
  }
  auto loaded = std::make_unique<ObjectStream>();
  loaded->data = std::move(data);
  const std::string_view bytes = loaded->data->View();
  PdfLexer header(bytes.substr(0, static_cast<size_t>(first)), budget_);
  for (int64_t i = 0; i < count; ++i) {
    const PdfObject object = header.Next(nullptr, false);
    const PdfObject offset = header.Next(nullptr, false);
    if (!object.Is(PdfObject::Type::Number) || !offset.Is(PdfObject::Type::Number) || object.number < 0 ||
        object.number >= kMaxObjectNumber || offset.number < 0 ||
        offset.number > static_cast<double>(bytes.size() - static_cast<size_t>(first))) {
      break;
    }
    const auto object_number = static_cast<uint32_t>(object.number);
    (void)loaded->index_of.emplace(object_number, static_cast<uint32_t>(loaded->objects.size()));
    loaded->objects.emplace_back(object_number, static_cast<size_t>(first) + static_cast<size_t>(offset.number));
  }
  const ObjectStream* kept = loaded.get();
  object_streams_[number] = std::move(loaded);
  return kept;
}

std::shared_ptr<const PdfStreamBytes> PdfDocument::StreamData(const PdfObject& stream) {
  if (!stream.Is(PdfObject::Type::Stream) || !stream.items) {
    return nullptr;
  }
  if (const auto kept = decoded_.find(stream.items.get()); kept != decoded_.end()) {
    return kept->second.data;
  }
  std::shared_ptr<const PdfStreamBytes> data = Decode(stream);
  decoded_[stream.items.get()] = {stream.items, data};
  return data;
}

std::shared_ptr<const PdfStreamBytes> PdfDocument::Decode(const PdfObject& stream) {
  std::vector<PdfObject> filters;
  std::vector<PdfObject> params;
  const PdfObject filter = Resolve(stream.Get("Filter"));
  const PdfObject parms = Resolve(stream.Get("DecodeParms"));
  if (filter.Is(PdfObject::Type::Name)) {
    filters.push_back(filter);
    params.push_back(parms.Is(PdfObject::Type::Array) ? (parms.Array().empty() ? PdfObject{} : parms.Array()[0])
                                                      : parms);
  } else if (filter.Is(PdfObject::Type::Array)) {
    for (size_t i = 0; i < filter.Array().size(); ++i) {
      filters.push_back(Resolve(filter.Array()[i]));
      params.push_back(i < parms.Array().size() ? Resolve(parms.Array()[i]) : PdfObject{});
    }
  }
  if (filters.size() > static_cast<size_t>(kMaxFilters)) {
    return nullptr;
  }
  auto data = std::make_shared<PdfStreamBytes>();
  data->stored = stream.stream;
  for (size_t i = 0; i < filters.size(); ++i) {
    if (!filters[i].Is(PdfObject::Type::Name)) {
      return nullptr;
    }
    // A filter walks its input even when it writes nothing (50 MiB of spaces through ASCIIHexDecode).
    const size_t input = data->View().size();
    if (input > budget_.lexed_bytes) {
      budget_.lexed_bytes = 0;
      return nullptr;
    }
    budget_.lexed_bytes -= input;
    std::string out; // charged to the budget as the filter writes it
    if (!PdfDecode(filters[i].text, params[i], data->View(), out, budget_)) {
      return nullptr;
    }
    data->decoded = std::move(out);
    data->filtered = true;
    // Decoded bytes may be lexed twice over too (an object stream, a CMap), as the file's own may.
    const size_t more = 2 * data->decoded.size();
    budget_.lexed_bytes = SIZE_MAX - budget_.lexed_bytes < more ? SIZE_MAX : budget_.lexed_bytes + more;
  }
  return data;
}

std::vector<PdfObject> PdfDocument::StreamsInFileOrder() {
  Scan();
  std::vector<PdfObject> streams;
  for (const size_t offset : scan_order_) {
    bool header = false;
    PdfObject object = ParseAt(offset, std::nullopt, &header);
    if (object.Is(PdfObject::Type::Stream)) {
      streams.push_back(std::move(object));
    }
    if (budget_.values == 0) {
      break;
    }
  }
  return streams;
}

} // namespace pp::dude::present
