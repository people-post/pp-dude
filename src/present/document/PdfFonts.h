#pragma once

#include "present/document/PdfObjects.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pp::dude::present {

/**
 * What a font says about the codes in its strings: the text each code stands for and how wide its glyph is. The text
 * comes from the font's ToUnicode map (bfchar, bfrange), else for a simple font from its encoding (Standard, WinAnsi,
 * MacRoman, and Differences by glyph name), else for a composite font on a Unicode CMap from the codes themselves.
 */
class PdfFont {
public:
  /** One code of a string, as the font reads it. */
  struct Glyph {
    std::string text;   ///< UTF-8; empty when the font does not say
    double width = 0;   ///< in text space units for a font size of 1
    bool space = false; ///< the single byte 32 (word spacing applies)
  };

  PdfFont() = default;
  /** `font` (a font dictionary) as `document` has it. */
  static PdfFont Load(PdfDocument& document, const PdfObject& font);

  /** `bytes` split into codes; at most `limit` glyphs. */
  void Read(std::string_view bytes, std::vector<Glyph>& glyphs, size_t limit) const;

private:
  struct Range {
    uint32_t low = 0;
    uint32_t high = 0;
    std::u16string first; ///< the text of `low`; each next code adds one to its last unit
  };
  struct WidthRange {
    uint32_t low = 0;
    uint32_t high = 0;
    double width = 0;
  };

  void ReadToUnicode(PdfDocument& document, const PdfObject& stream);
  std::string Text(uint32_t code) const;
  double Width(uint32_t code) const;
  int CodeLength(std::string_view bytes) const;

  bool composite_ = false;
  bool unicode_codes_ = false; ///< a composite font whose codes are UTF-16 (UniGB-UCS2-H, UniJIS-UTF16-H, ...)
  /**
   * The codespace ranges as bit masks, bit i for range i: which ranges allow byte value v at place b, and which are n
   * bytes long. A code's length is then a few lookups however many ranges there are (a glyph costs no more in a font
   * with 32 ranges than in one with 1).
   */
  int codespace_count_ = 0;
  std::array<std::array<uint32_t, 256>, 4> codespace_bytes_{};
  std::array<uint32_t, 5> codespace_lengths_{};
  std::unordered_map<uint32_t, std::string> chars_;
  std::vector<Range> ranges_;               ///< sorted by `low`
  std::array<std::string, 256> encoding_{}; ///< a simple font's text per code
  std::array<double, 256> simple_widths_{};
  std::unordered_map<uint32_t, double> widths_;
  std::vector<WidthRange> width_ranges_;
  double default_width_ = 0.5;
  double scale_ = 0.001; ///< glyph space to text space (a Type 3 font's matrix)
};

/** UTF-16 code units as UTF-8; lone surrogates become U+FFFD. */
std::string PdfUtf16ToUtf8(std::u16string_view units);
/** A code point as UTF-8; a surrogate or a code past Unicode becomes U+FFFD. */
void PdfAppendUtf8(std::string& out, uint32_t code);

} // namespace pp::dude::present
