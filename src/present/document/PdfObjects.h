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

/** One PDF value. Arrays and dictionaries share their items (a copy is cheap). */
struct PdfObject {
  enum class Type { Null, Bool, Number, String, Name, Array, Dict, Ref, Stream };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  /** A string's bytes, or a name without its slash (#xx escapes read). */
  std::string text;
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
};

/**
 * Reads values from bytes: the file's objects, an object stream's, a content stream's operands, a CMap's tokens. Ends
 * (Null) at the end, at a keyword it does not know (KeywordAt tells which), or when the budget is spent.
 */
class PdfLexer {
public:
  PdfLexer(std::string_view bytes, PdfBudget& budget, size_t max_items = SIZE_MAX);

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

  std::string_view bytes_;
  size_t pos_ = 0;
  PdfBudget& budget_;
  size_t max_items_;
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
  /** A stream's bytes with its filters applied; nullopt when a filter is unknown, broken or over the budget. */
  std::optional<std::string> StreamData(const PdfObject& stream);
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
    std::string data;
    std::vector<std::pair<uint32_t, size_t>> objects; ///< number, offset from data's start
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

  std::string_view bytes_;
  PdfBudget& budget_;
  PdfObject trailer_;
  std::unordered_map<uint32_t, Entry> entries_;      ///< from the cross-references, the newest section's first
  std::unordered_map<uint32_t, Entry> scan_entries_; ///< from the scan, the last definition in the file
  std::vector<size_t> scan_order_;                   ///< each `n g obj` the scan found, in file order
  bool scanned_ = false;
  std::unordered_map<uint32_t, PdfObject> cache_;
  std::unordered_map<uint32_t, std::unique_ptr<ObjectStream>> object_streams_;
  std::unordered_set<uint32_t> loading_;
  std::vector<size_t> endstreams_; ///< every "endstream" in the file, found once when first needed
  bool endstreams_found_ = false;
};

} // namespace pp::dude::present
