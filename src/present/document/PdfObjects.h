#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace pp::dude::present {

/**
 * A PDF's objects for reading its text (projects/in-app-reader, design § PDF). The bytes are untrusted (IR005): every
 * walk here is bounded (nesting depth, values parsed, references followed, bytes decoded), and a broken file reads as
 * far as it is whole.
 */

struct PdfContainer;

/**
 * A string's or a name's bytes, shared between copies: a value is copied out of the document's cache on every lookup,
 * and a crafted file can look a long string up a million times (IR005).
 */
class PdfBytes {
public:
  PdfBytes() = default;
  PdfBytes(std::string bytes) // NOLINT(google-explicit-constructor): assigned like the string it holds
      : bytes_(bytes.empty() ? nullptr : std::make_shared<const std::string>(std::move(bytes))) {}

  const std::string& str() const { return bytes_ ? *bytes_ : Empty(); }
  operator const std::string&() const { return str(); } // NOLINT(google-explicit-constructor)
  operator std::string_view() const { return str(); }   // NOLINT(google-explicit-constructor)
  size_t size() const { return str().size(); }
  bool empty() const { return str().empty(); }
  const char* data() const { return str().data(); }
  const char* c_str() const { return str().c_str(); }
  char operator[](size_t i) const { return str()[i]; }
  std::string::const_iterator begin() const { return str().begin(); }
  std::string::const_iterator end() const { return str().end(); }
  friend bool operator==(const PdfBytes& a, std::string_view b) { return std::string_view(a.str()) == b; }

private:
  static const std::string& Empty() {
    static const std::string empty;
    return empty;
  }
  std::shared_ptr<const std::string> bytes_;
};

/** One PDF value. Arrays, dictionaries and strings share their bytes and items (a copy is cheap). */
struct PdfObject {
  enum class Type { Null, Bool, Number, String, Name, Array, Dict, Ref, Stream };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  /** A string's bytes, or a name without its slash (#xx escapes read). */
  PdfBytes text;
  /** A reference's object and generation. */
  uint32_t ref_number = 0;
  uint32_t ref_generation = 0;
  /** An array's items, or a dictionary's (and a stream's) keys and values. */
  std::shared_ptr<const PdfContainer> items;
  /** A stream's bytes as stored (before its filters), a view into the file. */
  std::string_view stream;

  bool Is(const Type t) const { return type == t; }
  bool IsDict() const { return type == Type::Dict || type == Type::Stream; }
  bool IsName(std::string_view name) const { return type == Type::Name && text == name; }
  /** A dictionary's (or stream's) value for `key`; Null when absent or not a dictionary. Not resolved. */
  const PdfObject& Get(std::string_view key) const;
  /** An array's items; empty for anything else. */
  const std::vector<PdfObject>& Array() const;
  /** A number as an int, clamped; `fallback` when not a number. */
  int64_t Int(int64_t fallback = 0) const;
};

struct PdfContainer {
  std::vector<std::string> keys; ///< empty for an array
  std::vector<PdfObject> values;
};

/** What reading a file may spend in all (IR005). */
struct PdfBudget {
  /** Bytes the filters may write, over the whole file (a small file can inflate into a huge one). */
  size_t decoded_bytes = 64u * 1024u * 1024u;
  /** Values the parser may make, over the whole file. */
  size_t values = 8u * 1024u * 1024u;
  /**
   * Bytes the lexers may walk, comments, whitespace and strings included, over the whole file: a file that sends the
   * lexer over the same bytes again and again (an unclosed string, a comment to the end, offsets into one place)
   * stops here instead of going quadratic. What the filters decode adds twice its size.
   */
  size_t lexed_bytes = SIZE_MAX;
  /** The memory the values made may take, estimated: each value's own size and its string's or name's bytes. */
  size_t value_bytes = SIZE_MAX;
  /** Fonts' CMap and width entries, over all fonts (a font's own limits hold too). */
  size_t font_entries = SIZE_MAX;
};

/** A stream's bytes: the file's own when it has no filter (no copy), else what its filters wrote. */
struct PdfStreamBytes {
  std::string decoded;
  std::string_view stored;
  bool filtered = false;

  std::string_view View() const { return filtered ? std::string_view(decoded) : stored; }
};

/**
 * Reads values from bytes: the file's objects, an object stream's, a content stream's operands, a CMap's tokens. Ends
 * (Null) at the end, at a keyword it does not know (KeywordAt tells which), or when the budget is spent.
 */
class PdfLexer {
public:
  /**
   * `max_items`: an array's or dictionary's items kept. `kept_depth`: values nested deeper are read past but not kept
   * (a content stream's operands need one level, a TJ array's parts).
   */
  PdfLexer(std::string_view bytes, PdfBudget& budget, size_t max_items = SIZE_MAX, int kept_depth = 64);

  /** Whitespace and comments skipped; true at the end. */
  bool AtEnd();
  size_t Pos() const { return pos_; }
  void Seek(size_t pos) { pos_ = pos < bytes_.size() ? pos : bytes_.size(); }
  std::string_view Bytes() const { return bytes_; }

  /**
   * The next value. A keyword that is not a value (an operator, `obj`, `stream`) is not taken: `keyword` gets it and
   * the result is Null. `refs`: `n g R` reads as a reference (in a file; a content stream has none).
   */
  PdfObject Next(std::string* keyword = nullptr, bool refs = true);
  /** The next keyword when one is next (taken), else empty and nothing taken. */
  std::string_view Keyword();

  /** Whether the budget ran out (what was read since is not whole). */
  bool Spent() const { return spent_; }

private:
  PdfObject Value(int depth, std::string* keyword, bool refs);
  std::string LiteralString();
  std::string HexString();
  std::string Name();
  std::string_view Word();
  bool Count();
  /** The bytes walked since `from` charged; false (and the end) when the budget ran out. */
  bool Walked(size_t from);
  /** A kept value's string or name charged; false (and the end) when the budget ran out. */
  bool Kept(size_t bytes);
  void Stop();

  std::string_view bytes_;
  size_t pos_ = 0;
  PdfBudget& budget_;
  size_t max_items_;
  int kept_depth_;
  bool spent_ = false;
};

/** A number from PDF syntax (`-.5`, `+3`, `12.`); locale-free. */
std::optional<double> PdfNumber(std::string_view word);

/**
 * A PDF file's objects: found through its cross-reference tables and streams (with their /Prev chain and object
 * streams), or, where those are missing or wrong, by a scan of the file for `n g obj`. Objects are parsed when first
 * asked for and kept.
 */
class PdfDocument {
public:
  PdfDocument(std::string_view bytes, PdfBudget& budget);

  /** The trailer (or the newest cross-reference stream's dictionary); Null when none was found. */
  const PdfObject& Trailer() const { return trailer_; }
  bool Encrypted() const { return Trailer().Get("Encrypt").type != PdfObject::Type::Null; }

  /** `object` with references followed (a few deep); Null for a missing object or a loop. */
  PdfObject Resolve(const PdfObject& object);
  /** Object `number`; Null when there is none. */
  PdfObject Get(uint32_t number);
  /**
   * A stream's bytes with its filters applied (a view into the file when it has none); null when a filter is unknown,
   * broken or over the budget. Kept: a stream asked for again (a page's /Contents listing one stream many times, fonts
   * sharing a ToUnicode CMap) is not decoded again. The filters' input is charged to the lexed bytes, their output to
   * the decoded bytes.
   */
  std::shared_ptr<const PdfStreamBytes> StreamData(const PdfObject& stream);
  /** Every object that is a stream, in file order (for a file with no usable page tree). */
  std::vector<PdfObject> StreamsInFileOrder();

  PdfBudget& Budget() { return budget_; }
  std::string_view Bytes() const { return bytes_; }

private:
  struct Entry {
    enum class Kind { InFile, InStream, Free } kind = Kind::InFile;
    size_t offset = 0;   ///< InFile: where `n g obj` starts
    uint32_t stream = 0; ///< InStream: the object stream's number
    uint32_t index = 0;  ///< InStream: the object's place in it
  };
  struct ObjectStream {
    std::shared_ptr<const PdfStreamBytes> data;
    std::vector<std::pair<uint32_t, size_t>> objects; ///< number, offset from data's start
    std::unordered_map<uint32_t, uint32_t> index_of;  ///< number to its place in `objects` (the first, if twice)
  };

  bool ReadCrossReferences();
  bool ReadSection(size_t offset, std::unordered_set<size_t>& seen, int depth);
  bool ReadTable(PdfLexer& lexer);
  bool ReadXrefStream(const PdfObject& stream);
  void Scan();
  /** The object whose `n g obj` starts at `offset` (`header`: there is one, and it is `expected`'s). */
  PdfObject ParseAt(size_t offset, std::optional<uint32_t> expected, bool* header);
  PdfObject Load(uint32_t number);
  const ObjectStream* LoadObjectStream(uint32_t number);
  std::string_view StreamBytes(const PdfObject& dict, size_t data_start);
  size_t EndstreamAfter(size_t from);
  std::shared_ptr<const PdfStreamBytes> Decode(const PdfObject& stream);

  std::string_view bytes_;
  PdfBudget& budget_;
  PdfObject trailer_;
  std::unordered_map<uint32_t, Entry> entries_;      ///< from the cross-references, the newest section's first
  std::unordered_map<uint32_t, Entry> scan_entries_; ///< from the scan, the last definition in the file
  std::vector<size_t> scan_order_;                   ///< each `n g obj` the scan found, in file order
  bool scanned_ = false;
  std::unordered_map<uint32_t, PdfObject> cache_;
  std::unordered_map<uint32_t, std::unique_ptr<ObjectStream>> object_streams_;
  /** StreamData's results (null for a stream that did not decode), by the stream's parsed dictionary (held). */
  struct DecodedStream {
    std::shared_ptr<const PdfContainer> dictionary;
    std::shared_ptr<const PdfStreamBytes> data;
  };
  std::unordered_map<const PdfContainer*, DecodedStream> decoded_;
  std::unordered_set<uint32_t> loading_;
  /** Loads inside loads (a stream's /Length in another stream, whose /Length is in another...): bounded. */
  int load_depth_ = 0;
  std::vector<size_t> endstreams_; ///< every "endstream" in the file, found once when first needed
  bool endstreams_found_ = false;
};

} // namespace pp::dude::present
