#include "present/document/CjkRadicals.h"

#include <algorithm>
#include <cctype>
#include <iterator>

namespace pp::dude::present {

namespace {

struct Equivalent {
  uint16_t from;
  uint32_t to;
};

// Unicode's EquivalentUnifiedIdeograph.txt, its ranges spelled out, sorted by `from` (Unicode License V3:
// EquivalentUnifiedIdeograph-LICENSE.txt).
constexpr Equivalent kEquivalents[] = {
#include "present/document/EquivalentUnifiedIdeograph.inc"
};

// Where Noto Sans CJK (and the system CJK fonts) draw a radical as another ideograph than Unicode's table names, by
// region: the glyph a PDF's text was drawn with, so the one the reader meant.
constexpr Equivalent kSimplifiedChinese[] = {{0x2E95, 0x5F50}, {0x2F3E, 0x6237}};
constexpr Equivalent kJapanese[] = {{0x2EAB, 0x7F52}, {0x2F3E, 0x6238}};
constexpr Equivalent kKorean[] = {{0x2EAB, 0x7F52}};

template <size_t N>
const Equivalent* Find(const Equivalent (&table)[N], const uint32_t code) {
  const auto found = std::lower_bound(std::begin(table), std::end(table), code,
                                      [](const Equivalent& entry, const uint32_t c) { return entry.from < c; });
  return found != std::end(table) && found->from == code ? found : nullptr;
}

bool StartsWithTag(const std::string_view tag, const std::string_view prefix) {
  if (tag.size() < prefix.size() || (tag.size() > prefix.size() && tag[prefix.size()] != '-')) {
    return false;
  }
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(tag[i])) != prefix[i]) {
      return false;
    }
  }
  return true;
}

bool HasSubtag(const std::string_view tag, const std::string_view subtag) {
  size_t start = 0;
  while (start <= tag.size()) {
    const size_t end = std::min(tag.find('-', start), tag.size());
    if (StartsWithTag(tag.substr(start, end - start), subtag)) {
      return true;
    }
    start = end + 1;
  }
  return false;
}

void AppendUtf8(std::string& out, const uint32_t code) {
  if (code < 0x10000) {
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

} // namespace

HanRegion HanRegionOfLanguage(const std::string_view tag) {
  if (StartsWithTag(tag, "zh")) {
    for (const std::string_view traditional : {"hant", "tw", "hk", "mo"}) {
      if (HasSubtag(tag, traditional)) {
        return HanRegion::Unicode;
      }
    }
    return HanRegion::SimplifiedChinese;
  }
  if (StartsWithTag(tag, "ja")) {
    return HanRegion::Japanese;
  }
  if (StartsWithTag(tag, "ko")) {
    return HanRegion::Korean;
  }
  return HanRegion::Unicode;
}

uint32_t EquivalentUnifiedIdeograph(const uint32_t code, const HanRegion region) {
  if (code < 0x2E80 || code > 0x31EF) {
    return code;
  }
  const Equivalent* regional = nullptr;
  switch (region) {
    case HanRegion::SimplifiedChinese:
      regional = Find(kSimplifiedChinese, code);
      break;
    case HanRegion::Japanese:
      regional = Find(kJapanese, code);
      break;
    case HanRegion::Korean:
      regional = Find(kKorean, code);
      break;
    case HanRegion::Unicode:
      break;
  }
  if (regional) {
    return regional->to;
  }
  const Equivalent* found = Find(kEquivalents, code);
  return found ? found->to : code;
}

std::string WithUnifiedIdeographs(const std::string_view utf8, const HanRegion region) {
  std::string out;
  out.reserve(utf8.size());
  for (size_t i = 0; i < utf8.size();) {
    const auto lead = static_cast<unsigned char>(utf8[i]);
    // U+2E80..U+31EF are three bytes, E2 BA 80 to E3 87 AF; anything else is copied as it is.
    if ((lead == 0xE2 || lead == 0xE3) && i + 2 < utf8.size()) {
      const auto second = static_cast<unsigned char>(utf8[i + 1]);
      const auto third = static_cast<unsigned char>(utf8[i + 2]);
      if ((second & 0xC0) == 0x80 && (third & 0xC0) == 0x80) {
        const uint32_t code = ((lead & 0x0Fu) << 12) | ((second & 0x3Fu) << 6) | (third & 0x3Fu);
        const uint32_t mapped = EquivalentUnifiedIdeograph(code, region);
        if (mapped != code) {
          AppendUtf8(out, mapped);
          i += 3;
          continue;
        }
      }
    }
    out += utf8[i];
    ++i;
  }
  return out;
}

} // namespace pp::dude::present
