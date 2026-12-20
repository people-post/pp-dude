#include "present/document/PdfFonts.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace pp::dude::present {
namespace {

constexpr size_t kMaxCMapItems = 1u << 16;   // values in one CMap block or array
constexpr uint32_t kMaxRangeSpan = 1u << 16; // codes one bfrange may cover
constexpr size_t kMaxCMapEntries = 1u << 18; // bfchar entries and expanded array ranges, in all
constexpr size_t kMaxCodespaces = 32;        // codespace ranges (a real CMap has a handful); one bit each
static_assert(kMaxCodespaces <= 32);
constexpr size_t kMaxWidthEntries = 1u << 17; // a composite font's widths

enum class BaseEncoding { Standard, WinAnsi, MacRoman };

// The text of codes 128 to 255 in each base encoding (PDF 32000 annex D); 0 where the encoding has no glyph. Codes
// below 128 are ASCII in all three, except Standard's 39 and 96 (quoteright, quoteleft).
constexpr uint16_t kWinAnsiHigh[128] = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152,
    0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122,
    0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178, 0x0020, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6,
    0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x002D, 0x00AE, 0x00AF, 0x00B0, 0x00B1, 0x00B2, 0x00B3,
    0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF, 0x00C0,
    0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD,
    0x00CE, 0x00CF, 0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA,
    0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF, 0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7,
    0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF, 0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4,
    0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
};

constexpr uint16_t kMacRomanHigh[128] = {
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1, 0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5,
    0x00E7, 0x00E9, 0x00E8, 0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3, 0x00F2, 0x00F4,
    0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC, 0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6,
    0x00DF, 0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8, 0x221E, 0x00B1, 0x2264, 0x2265,
    0x00A5, 0x00B5, 0x2202, 0x2211, 0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8, 0x00BF,
    0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB, 0x00BB, 0x2026, 0x0020, 0x00C0, 0x00C3, 0x00D5,
    0x0152, 0x0153, 0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA, 0x00FF, 0x0178, 0x2044,
    0x00A4, 0x2039, 0x203A, 0xFB01, 0xFB02, 0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,
    0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4, 0,      0x00D2, 0x00DA, 0x00DB, 0x00D9,
    0x0131, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
};

constexpr uint16_t kStandardHigh[128] = {
    0,      0,      0,      0,      0,      0,      0,      0,      0,      0,      0,      0,      0,
    0,      0,      0,      0,      0,      0,      0,      0,      0,      0,      0,      0,      0,
    0,      0,      0,      0,      0,      0,      0,      0x00A1, 0x00A2, 0x00A3, 0x2044, 0x00A5, 0x0192,
    0x00A7, 0x00A4, 0x0027, 0x201C, 0x00AB, 0x2039, 0x203A, 0xFB01, 0xFB02, 0,      0x2013, 0x2020, 0x2021,
    0x00B7, 0,      0x00B6, 0x2022, 0x201A, 0x201E, 0x201D, 0x00BB, 0x2026, 0x2030, 0,      0x00BF, 0,
    0x0060, 0x00B4, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x00A8, 0,      0x02DA, 0x00B8, 0,      0x02DD,
    0x02DB, 0x02C7, 0x2014, 0,      0,      0,      0,      0,      0,      0,      0,      0,      0,
    0,      0,      0,      0,      0,      0,      0,      0,      0x00C6, 0,      0x00AA, 0,      0,
    0,      0,      0x0141, 0x00D8, 0x0152, 0x00BA, 0,      0,      0,      0,      0,      0x00E6, 0,
    0,      0,      0x0131, 0,      0,      0x0142, 0x00F8, 0x0153, 0x00DF, 0,      0,
};

uint32_t BaseText(const BaseEncoding base, const int code) {
  if (code < 128) {
    if (code < 32 || code == 127) {
      return 0;
    }
    if (base == BaseEncoding::Standard && code == 39) {
      return 0x2019;
    }
    if (base == BaseEncoding::Standard && code == 96) {
      return 0x2018;
    }
    return static_cast<uint32_t>(code);
  }
  switch (base) {
    case BaseEncoding::WinAnsi:
      return kWinAnsiHigh[code - 128];
    case BaseEncoding::MacRoman:
      return kMacRomanHigh[code - 128];
    case BaseEncoding::Standard:
      return kStandardHigh[code - 128];
  }
  return 0;
}

// Glyph names a Differences array uses, by their text (the Adobe Glyph List's, for the Latin names the base encodings
// hold and a few more). uniXXXX, uXXXX[XX] and ligatures joined by '_' are read from the name itself.
constexpr const char* kAsciiNames[95] = {
    "space",       "exclam",
    "quotedbl",    "numbersign",
    "dollar",      "percent",
    "ampersand",   "quotesingle",
    "parenleft",   "parenright",
    "asterisk",    "plus",
    "comma",       "hyphen",
    "period",      "slash",
    "zero",        "one",
    "two",         "three",
    "four",        "five",
    "six",         "seven",
    "eight",       "nine",
    "colon",       "semicolon",
    "less",        "equal",
    "greater",     "question",
    "at",          "A",
    "B",           "C",
    "D",           "E",
    "F",           "G",
    "H",           "I",
    "J",           "K",
    "L",           "M",
    "N",           "O",
    "P",           "Q",
    "R",           "S",
    "T",           "U",
    "V",           "W",
    "X",           "Y",
    "Z",           "bracketleft",
    "backslash",   "bracketright",
    "asciicircum", "underscore",
    "grave",       "a",
    "b",           "c",
    "d",           "e",
    "f",           "g",
    "h",           "i",
    "j",           "k",
    "l",           "m",
    "n",           "o",
    "p",           "q",
    "r",           "s",
    "t",           "u",
    "v",           "w",
    "x",           "y",
    "z",           "braceleft",
    "bar",         "braceright",
    "asciitilde",
};

constexpr const char* kLatin1Names[96] = {
    "nbspace",     "exclamdown",  "cent",           "sterling",     "currency",      "yen",           "brokenbar",
    "section",     "dieresis",    "copyright",      "ordfeminine",  "guillemotleft", "logicalnot",    "sfthyphen",
    "registered",  "macron",      "degree",         "plusminus",    "twosuperior",   "threesuperior", "acute",
    "mu",          "paragraph",   "periodcentered", "cedilla",      "onesuperior",   "ordmasculine",  "guillemotright",
    "onequarter",  "onehalf",     "threequarters",  "questiondown", "Agrave",        "Aacute",        "Acircumflex",
    "Atilde",      "Adieresis",   "Aring",          "AE",           "Ccedilla",      "Egrave",        "Eacute",
    "Ecircumflex", "Edieresis",   "Igrave",         "Iacute",       "Icircumflex",   "Idieresis",     "Eth",
    "Ntilde",      "Ograve",      "Oacute",         "Ocircumflex",  "Otilde",        "Odieresis",     "multiply",
    "Oslash",      "Ugrave",      "Uacute",         "Ucircumflex",  "Udieresis",     "Yacute",        "Thorn",
    "germandbls",  "agrave",      "aacute",         "acircumflex",  "atilde",        "adieresis",     "aring",
    "ae",          "ccedilla",    "egrave",         "eacute",       "ecircumflex",   "edieresis",     "igrave",
    "iacute",      "icircumflex", "idieresis",      "eth",          "ntilde",        "ograve",        "oacute",
    "ocircumflex", "otilde",      "odieresis",      "divide",       "oslash",        "ugrave",        "uacute",
    "ucircumflex", "udieresis",   "yacute",         "thorn",        "ydieresis",
};

struct NamedGlyph {
  const char* name;
  uint32_t code;
};

constexpr NamedGlyph kOtherNames[] = {
    {"Euro", 0x20AC},
    {"quotesinglbase", 0x201A},
    {"florin", 0x0192},
    {"quotedblbase", 0x201E},
    {"ellipsis", 0x2026},
    {"dagger", 0x2020},
    {"daggerdbl", 0x2021},
    {"circumflex", 0x02C6},
    {"perthousand", 0x2030},
    {"Scaron", 0x0160},
    {"guilsinglleft", 0x2039},
    {"OE", 0x0152},
    {"Zcaron", 0x017D},
    {"quoteleft", 0x2018},
    {"quoteright", 0x2019},
    {"quotedblleft", 0x201C},
    {"quotedblright", 0x201D},
    {"bullet", 0x2022},
    {"endash", 0x2013},
    {"emdash", 0x2014},
    {"tilde", 0x02DC},
    {"trademark", 0x2122},
    {"scaron", 0x0161},
    {"guilsinglright", 0x203A},
    {"oe", 0x0153},
    {"zcaron", 0x017E},
    {"Ydieresis", 0x0178},
    {"fraction", 0x2044},
    {"dotlessi", 0x0131},
    {"Lslash", 0x0141},
    {"lslash", 0x0142},
    {"ring", 0x02DA},
    {"hungarumlaut", 0x02DD},
    {"ogonek", 0x02DB},
    {"caron", 0x02C7},
    {"breve", 0x02D8},
    {"dotaccent", 0x02D9},
    {"minus", 0x2212},
    {"notequal", 0x2260},
    {"lessequal", 0x2264},
    {"greaterequal", 0x2265},
    {"infinity", 0x221E},
    {"partialdiff", 0x2202},
    {"summation", 0x2211},
    {"product", 0x220F},
    {"pi", 0x03C0},
    {"integral", 0x222B},
    {"Omega", 0x03A9},
    {"radical", 0x221A},
    {"approxequal", 0x2248},
    {"Delta", 0x2206},
    {"lozenge", 0x25CA},
    {"space", 0x0020},
    {"hyphen", 0x002D},
    {"middot", 0x00B7},
    {"arrowright", 0x2192},
    {"arrowleft", 0x2190},
    {"degree", 0x00B0},
    {"periodcentered", 0x00B7},
    {"Gamma", 0x0393},
    {"Theta", 0x0398},
    {"Lambda", 0x039B},
    {"Sigma", 0x03A3},
    {"Phi", 0x03A6},
    {"alpha", 0x03B1},
    {"beta", 0x03B2},
    {"gamma", 0x03B3},
    {"delta", 0x03B4},
    {"epsilon", 0x03B5},
    {"lambda", 0x03BB},
    {"mu", 0x03BC},
    {"sigma", 0x03C3},
    {"tau", 0x03C4},
    {"phi", 0x03C6},
    {"omega", 0x03C9},
    {"checkmark", 0x2713},
};

/** Ligatures as their letters (a reader searching or copying "fi" finds it). */
const char* LigatureLetters(const uint32_t code) {
  switch (code) {
    case 0xFB00:
      return "ff";
    case 0xFB01:
      return "fi";
    case 0xFB02:
      return "fl";
    case 0xFB03:
      return "ffi";
    case 0xFB04:
      return "ffl";
    default:
      return nullptr;
  }
}

std::optional<uint32_t> HexCode(const std::string_view hex) {
  if (hex.empty() || hex.size() > 6) {
    return std::nullopt;
  }
  uint32_t value = 0;
  for (const char c : hex) {
    int digit = -1;
    if (c >= '0' && c <= '9') {
      digit = c - '0';
    } else if (c >= 'A' && c <= 'F') {
      digit = c - 'A' + 10;
    } else if (c >= 'a' && c <= 'f') {
      digit = c - 'a' + 10;
    }
    if (digit < 0) {
      return std::nullopt;
    }
    value = value * 16 + static_cast<uint32_t>(digit);
  }
  return value;
}

/** A glyph name's text ("" when unknown): the list above, uniXXXX[XXXX...], uXXXX[XX], parts joined by '_'. */
std::string GlyphNameText(std::string_view name) {
  const size_t dot = name.find('.');
  if (dot != std::string_view::npos && dot > 0) {
    name = name.substr(0, dot); // "a.sc", "one.oldstyle": the base glyph's text
  }
  if (name.find('_') != std::string_view::npos) {
    std::string joined;
    size_t start = 0;
    while (start <= name.size()) {
      const size_t end = std::min(name.find('_', start), name.size());
      joined += GlyphNameText(name.substr(start, end - start));
      start = end + 1;
    }
    return joined;
  }
  std::string out;
  if (name.size() >= 7 && name.substr(0, 3) == "uni" && (name.size() - 3) % 4 == 0) {
    for (size_t i = 3; i + 4 <= name.size(); i += 4) {
      const std::optional<uint32_t> code = HexCode(name.substr(i, 4));
      if (!code) {
        return {};
      }
      PdfAppendUtf8(out, *code);
    }
    return out;
  }
  if (name.size() >= 5 && name.size() <= 7 && name[0] == 'u') {
    if (const std::optional<uint32_t> code = HexCode(name.substr(1))) {
      PdfAppendUtf8(out, *code);
      return out;
    }
  }
  static const std::unordered_map<std::string_view, uint32_t> kNames = [] {
    std::unordered_map<std::string_view, uint32_t> names;
    for (int i = 0; i < 95; ++i) {
      names.emplace(kAsciiNames[i], static_cast<uint32_t>(32 + i));
    }
    for (int i = 0; i < 96; ++i) {
      names.emplace(kLatin1Names[i], static_cast<uint32_t>(0xA0 + i));
    }
    for (const NamedGlyph& glyph : kOtherNames) {
      names.emplace(glyph.name, glyph.code);
    }
    names.emplace("fi", 0xFB01);
    names.emplace("fl", 0xFB02);
    names.emplace("ff", 0xFB00);
    names.emplace("ffi", 0xFB03);
    names.emplace("ffl", 0xFB04);
    return names;
  }();
  if (const auto found = kNames.find(name); found != kNames.end()) {
    PdfAppendUtf8(out, found->second);
  }
  return out;
}

uint32_t BytesCode(const std::string_view bytes) {
  uint32_t code = 0;
  for (const char c : bytes.substr(0, 4)) {
    code = (code << 8) | static_cast<unsigned char>(c);
  }
  return code;
}

std::u16string Utf16Units(const std::string_view bytes) {
  std::u16string units;
  for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
    units +=
        static_cast<char16_t>((static_cast<unsigned char>(bytes[i]) << 8) | static_cast<unsigned char>(bytes[i + 1]));
  }
  return units;
}

} // namespace

void PdfAppendUtf8(std::string& out, uint32_t code) {
  if (const char* letters = LigatureLetters(code)) {
    out += letters;
    return;
  }
  if ((code >= 0xD800 && code < 0xE000) || code > 0x10FFFF) {
    code = 0xFFFD;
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

std::string PdfUtf16ToUtf8(const std::u16string_view units) {
  std::string out;
  for (size_t i = 0; i < units.size(); ++i) {
    uint32_t code = units[i];
    if (code >= 0xD800 && code < 0xDC00 && i + 1 < units.size() && units[i + 1] >= 0xDC00 && units[i + 1] < 0xE000) {
      code = 0x10000 + ((code - 0xD800) << 10) + (units[i + 1] - 0xDC00);
      ++i;
    }
    PdfAppendUtf8(out, code);
  }
  return out;
}

PdfFont PdfFont::Load(PdfDocument& document, const PdfObject& font_object) {
  PdfFont font;
  const PdfObject dictionary = document.Resolve(font_object);
  if (!dictionary.IsDict()) {
    return font;
  }
  const PdfObject subtype = document.Resolve(dictionary.Get("Subtype"));
  font.composite_ = subtype.IsName("Type0");
  const PdfObject encoding = document.Resolve(dictionary.Get("Encoding"));

  if (font.composite_) {
    if (encoding.Is(PdfObject::Type::Name)) {
      const std::string& cmap = encoding.text;
      font.unicode_codes_ = cmap.rfind("Uni", 0) == 0 &&
                            (cmap.find("UCS2") != std::string::npos || cmap.find("UTF16") != std::string::npos);
    }
    const PdfObject descendants = document.Resolve(dictionary.Get("DescendantFonts"));
    const PdfObject descendant =
        document.Resolve(descendants.Array().empty() ? PdfObject{} : descendants.Array().front());
    const PdfObject dw = document.Resolve(descendant.Get("DW"));
    font.default_width_ = dw.Is(PdfObject::Type::Number) ? dw.number / 1000.0 : 1.0;
    const PdfObject w = document.Resolve(descendant.Get("W"));
    const std::vector<PdfObject>& items = w.Array();
    // This font's limit, and what is left of all fonts' (PdfBudget::font_entries).
    const size_t most = std::min(kMaxWidthEntries, document.Budget().font_entries);
    size_t entries = 0;
    for (size_t i = 0; i < items.size() && entries < most;) {
      const PdfObject first = document.Resolve(items[i]);
      if (!first.Is(PdfObject::Type::Number) || first.number < 0) {
        break;
      }
      const auto low = static_cast<uint32_t>(std::min(first.number, 4294967295.0));
      const PdfObject next = i + 1 < items.size() ? document.Resolve(items[i + 1]) : PdfObject{};
      if (next.Is(PdfObject::Type::Array)) {
        uint32_t code = low;
        for (const PdfObject& width : next.Array()) {
          if (entries >= most) {
            break;
          }
          const PdfObject value = document.Resolve(width);
          if (value.Is(PdfObject::Type::Number)) {
            ++entries;
            font.widths_[code] = value.number / 1000.0;
          }
          ++code;
        }
        i += 2;
      } else if (next.Is(PdfObject::Type::Number) && i + 2 < items.size()) {
        const PdfObject value = document.Resolve(items[i + 2]);
        if (value.Is(PdfObject::Type::Number) && next.number >= first.number) {
          font.width_ranges_.push_back(
              {low, static_cast<uint32_t>(std::min(next.number, 4294967295.0)), value.number / 1000.0});
          ++entries;
        }
        i += 3;
      } else {
        break;
      }
    }
    document.Budget().font_entries -= entries;
    std::sort(font.width_ranges_.begin(), font.width_ranges_.end(),
              [](const WidthRange& a, const WidthRange& b) { return a.low < b.low; });
  } else {
    // A simple font: the base encoding, then Differences.
    BaseEncoding base = subtype.IsName("TrueType") ? BaseEncoding::WinAnsi : BaseEncoding::Standard;
    const PdfObject base_name = encoding.IsDict() ? document.Resolve(encoding.Get("BaseEncoding")) : encoding;
    if (base_name.IsName("WinAnsiEncoding")) {
      base = BaseEncoding::WinAnsi;
    } else if (base_name.IsName("MacRomanEncoding")) {
      base = BaseEncoding::MacRoman;
    } else if (base_name.IsName("StandardEncoding")) {
      base = BaseEncoding::Standard;
    }
    for (int code = 0; code < 256; ++code) {
      if (const uint32_t text = BaseText(base, code)) {
        PdfAppendUtf8(font.encoding_[static_cast<size_t>(code)], text);
      }
    }
    if (encoding.IsDict()) {
      int code = -1;
      const PdfObject differences = document.Resolve(encoding.Get("Differences"));
      for (const PdfObject& item : differences.Array()) {
        if (item.Is(PdfObject::Type::Number)) {
          code = static_cast<int>(item.Int(-1));
        } else if (item.Is(PdfObject::Type::Name) && code >= 0 && code < 256) {
          font.encoding_[static_cast<size_t>(code)] = GlyphNameText(item.text);
          ++code;
        }
      }
    }
    // Widths: FirstChar's on; a Type 3 font's glyph space is its matrix's.
    const PdfObject matrix = document.Resolve(dictionary.Get("FontMatrix"));
    if (subtype.IsName("Type3") && matrix.Array().size() == 6 && matrix.Array()[0].Is(PdfObject::Type::Number)) {
      font.scale_ = matrix.Array()[0].number;
    }
    const int64_t first_char = document.Resolve(dictionary.Get("FirstChar")).Int(0);
    const PdfObject widths = document.Resolve(dictionary.Get("Widths"));
    const PdfObject descriptor = document.Resolve(dictionary.Get("FontDescriptor"));
    const PdfObject missing = document.Resolve(descriptor.Get("MissingWidth"));
    const double missing_width = missing.Is(PdfObject::Type::Number) && missing.number > 0
                                     ? missing.number * font.scale_
                                     : 0.5; // no widths (the standard 14 fonts): an average glyph
    font.simple_widths_.fill(missing_width);
    const std::vector<PdfObject>& list = widths.Array();
    for (size_t i = 0; i < list.size(); ++i) {
      const int64_t code = first_char + static_cast<int64_t>(i);
      const PdfObject width = document.Resolve(list[i]);
      if (code >= 0 && code < 256 && width.Is(PdfObject::Type::Number)) {
        font.simple_widths_[static_cast<size_t>(code)] = width.number * font.scale_;
      }
    }
  }

  const PdfObject to_unicode = document.Resolve(dictionary.Get("ToUnicode"));
  if (to_unicode.Is(PdfObject::Type::Stream)) {
    font.ReadToUnicode(document, to_unicode);
  }
  return font;
}

void PdfFont::ReadToUnicode(PdfDocument& document, const PdfObject& stream) {
  const std::shared_ptr<const PdfStreamBytes> data = document.StreamData(stream);
  if (!data) {
    return;
  }
  PdfLexer lexer(data->View(), document.Budget(), kMaxCMapItems);
  // This font's limit, and what is left of all fonts' (PdfBudget::font_entries).
  const size_t most = std::min(kMaxCMapEntries, document.Budget().font_entries);
  std::vector<PdfObject> block;
  std::string section;
  size_t entries = 0;
  while (!lexer.AtEnd()) {
    std::string keyword;
    PdfObject value = lexer.Next(&keyword, false);
    if (keyword.empty()) {
      if (!section.empty() && block.size() < kMaxCMapItems) {
        block.push_back(std::move(value));
      }
      continue;
    }
    (void)lexer.Keyword();
    if (keyword == "begincodespacerange" || keyword == "beginbfchar" || keyword == "beginbfrange") {
      section = keyword;
      block.clear();
    } else if (keyword == "endcodespacerange" && section == "begincodespacerange") {
      for (size_t i = 0; i + 1 < block.size(); i += 2) {
        const std::string& low = block[i].text;
        const std::string& high = block[i + 1].text;
        if (low.empty() || low.size() > 4 || low.size() != high.size()) {
          continue;
        }
        if (static_cast<size_t>(codespace_count_) >= kMaxCodespaces) {
          continue;
        }
        const uint32_t bit = 1u << codespace_count_++;
        codespace_lengths_[low.size()] |= bit;
        for (size_t b = 0; b < low.size(); ++b) {
          const auto from = static_cast<unsigned char>(low[b]);
          const auto to = static_cast<unsigned char>(high[b]);
          for (unsigned v = from; v <= to; ++v) {
            codespace_bytes_[b][v] |= bit;
          }
        }
      }
      section.clear();
    } else if (keyword == "endbfchar" && section == "beginbfchar") {
      for (size_t i = 0; i + 1 < block.size() && entries < most; i += 2) {
        const PdfObject& destination = block[i + 1];
        std::string text = destination.Is(PdfObject::Type::Name) ? GlyphNameText(destination.text)
                                                                 : PdfUtf16ToUtf8(Utf16Units(destination.text));
        chars_[BytesCode(block[i].text)] = std::move(text);
        ++entries;
      }
      section.clear();
    } else if (keyword == "endbfrange" && section == "beginbfrange") {
      for (size_t i = 0; i + 2 < block.size() && entries < most; i += 3) {
        const uint32_t low = BytesCode(block[i].text);
        const uint32_t high = BytesCode(block[i + 1].text);
        if (high < low || high - low >= kMaxRangeSpan) {
          continue;
        }
        const PdfObject& destination = block[i + 2];
        if (destination.Is(PdfObject::Type::Array)) {
          uint32_t code = low;
          for (const PdfObject& item : destination.Array()) {
            if (code > high || entries >= most) {
              break;
            }
            chars_[code++] = PdfUtf16ToUtf8(Utf16Units(item.text));
            ++entries;
          }
        } else if (destination.Is(PdfObject::Type::String) && destination.text.size() >= 2) {
          ranges_.push_back({low, high, Utf16Units(destination.text)});
          ++entries;
        }
      }
      section.clear();
    }
  }
  document.Budget().font_entries -= entries;
  std::sort(ranges_.begin(), ranges_.end(), [](const Range& a, const Range& b) { return a.low < b.low; });
}

int PdfFont::CodeLength(const std::string_view bytes) const {
  if (!composite_) {
    return 1;
  }
  if (codespace_count_ == 0) {
    return 2; // Identity-H and most composite fonts
  }
  // The ranges that allow the bytes so far; the shortest range that ends there and allows them all wins.
  uint32_t allowed = ~0u;
  for (size_t length = 1; length <= 4 && length <= bytes.size(); ++length) {
    allowed &= codespace_bytes_[length - 1][static_cast<unsigned char>(bytes[length - 1])];
    if ((allowed & codespace_lengths_[length]) != 0) {
      return static_cast<int>(length);
    }
    if (allowed == 0) {
      break;
    }
  }
  return 1;
}

std::string PdfFont::Text(const uint32_t code) const {
  if (const auto found = chars_.find(code); found != chars_.end()) {
    return found->second;
  }
  if (!ranges_.empty()) {
    auto after = std::upper_bound(ranges_.begin(), ranges_.end(), code,
                                  [](const uint32_t c, const Range& range) { return c < range.low; });
    if (after != ranges_.begin()) {
      const Range& range = *(after - 1);
      if (code <= range.high && !range.first.empty()) {
        std::u16string units = range.first;
        units.back() = static_cast<char16_t>(units.back() + (code - range.low));
        return PdfUtf16ToUtf8(units);
      }
    }
  }
  if (!composite_) {
    return code < 256 ? encoding_[code] : std::string();
  }
  if (unicode_codes_) {
    std::string out;
    PdfAppendUtf8(out, code);
    return out;
  }
  return {}; // glyph ids with no map: nothing to read them with
}

double PdfFont::Width(const uint32_t code) const {
  if (!composite_) {
    return code < 256 ? simple_widths_[code] : default_width_;
  }
  if (const auto found = widths_.find(code); found != widths_.end()) {
    return found->second;
  }
  const auto after = std::upper_bound(width_ranges_.begin(), width_ranges_.end(), code,
                                      [](const uint32_t c, const WidthRange& range) { return c < range.low; });
  if (after != width_ranges_.begin() && code <= (after - 1)->high) {
    return (after - 1)->width;
  }
  return default_width_;
}

void PdfFont::Read(const std::string_view bytes, std::vector<Glyph>& glyphs, const size_t limit) const {
  size_t at = 0;
  while (at < bytes.size() && glyphs.size() < limit) {
    const auto length = static_cast<size_t>(CodeLength(bytes.substr(at)));
    const std::string_view code_bytes = bytes.substr(at, length);
    at += length;
    const uint32_t code = BytesCode(code_bytes);
    Glyph glyph;
    glyph.text = Text(code);
    glyph.width = Width(code);
    glyph.space = length == 1 && code == 32;
    glyphs.push_back(std::move(glyph));
  }
}

} // namespace pp::dude::present
