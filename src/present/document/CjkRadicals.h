#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace pp::dude::present {

/**
 * Which forms a text's Han characters take, where a radical's glyph is a different ideograph by region (the door
 * radical is 户 in Simplified Chinese, 戶 in Traditional Chinese and Korean, 戸 in Japanese). Unicode: its own table's.
 */
enum class HanRegion { Unicode, SimplifiedChinese, Japanese, Korean };

/** By a language tag (a PDF's /Lang, BCP 47): zh (but Traditional: Hant, TW, HK, MO), ja, ko; else Unicode. */
HanRegion HanRegionOfLanguage(std::string_view tag);

/**
 * The unified ideograph a CJK radical or stroke code point stands for (a Kangxi radical U+2F00..U+2FD5, a CJK radical
 * supplement U+2E80..U+2EF3, a CJK stroke U+31C0..U+31E5), else `code` itself: Unicode's EquivalentUnifiedIdeograph,
 * with `region`'s form where the radical's glyph is another ideograph there (as the CJK fonts draw it).
 */
uint32_t EquivalentUnifiedIdeograph(uint32_t code, HanRegion region = HanRegion::Unicode);

/**
 * `utf8` with each CJK radical and stroke as its ideograph (EquivalentUnifiedIdeograph). A PDF's ToUnicode map often
 * names the radical's code point for a glyph that is the ideograph (Chrome's PDFs do, for about one Chinese character
 * in seven): read back, the text must be the ideograph, or search and copy miss it and some draw differently.
 */
std::string WithUnifiedIdeographs(std::string_view utf8, HanRegion region);

} // namespace pp::dude::present
