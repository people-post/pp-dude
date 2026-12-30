#include "view/chat/TextFold.h"

#include "view/chat/EmojiOnlyScale.h"

#include <ui/base/StringUtilities.h>

#include <cstdint>

namespace pp::dude::view {
namespace {

// Drawn two columns wide: Hangul jamo and syllables, CJK and its punctuation, kana, full-width forms, and emoji.
bool Wide(const uint32_t cp) {
  return (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
         (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
         (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1FAFF) || (cp >= 0x20000 && cp <= 0x3FFFD);
}

// A mark that belongs to the letter before it (an accent typed apart from its letter).
bool Combining(const uint32_t cp) {
  return (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) ||
         (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE20 && cp <= 0xFE2F);
}

bool Space(const uint32_t cp) {
  return cp == ' ' || cp == '\t' || cp == '\n' || cp == 0x3000;
}

// The end of the character a reader sees at `at` (a whole emoji sequence, a letter with its marks), and its first code
// point. A byte that is not UTF-8 counts as a character of its own (shown as a replacement mark).
size_t NextCharacter(const std::string& text, const size_t at, uint32_t& first) {
  size_t end = at;
  if (!emoji_only_detail::DecodeUtf8(text, end, first)) {
    first = 0xFFFD;
    return at + 1;
  }
  const char* begin = text.data();
  const size_t cluster =
      static_cast<size_t>(ui::StringUtilities::SeekForwardGraphemeCluster(begin + at, begin + text.size()) - begin);
  if (cluster > end && cluster <= text.size()) {
    end = cluster;
  }
  while (end < text.size()) {
    size_t next = end;
    uint32_t cp = 0;
    if (!emoji_only_detail::DecodeUtf8(text, next, cp) || !Combining(cp)) {
      break;
    }
    end = next;
  }
  return end;
}

// `cut` moved back to the start of a mark it falls inside; to the mark's end when the mark starts the text.
size_t OutsideMarks(size_t cut, const std::vector<TranscriptTextMark>& marks) {
  for (bool moved = true; moved;) {
    moved = false;
    for (const TranscriptTextMark& mark : marks) {
      if (mark.begin < cut && cut < mark.end) {
        cut = mark.begin > 0 ? mark.begin : mark.end;
        moved = true;
      }
    }
  }
  return cut;
}

} // namespace

std::optional<size_t> TextFoldCut(const std::string& text, const std::vector<TranscriptTextMark>& marks) {
  size_t lines = 1;
  size_t column = 0;
  size_t keep_end = std::string::npos; // the first character past the lines a folded message keeps
  size_t word_end = std::string::npos; // the last space before keep_end
  for (size_t at = 0; at < text.size();) {
    uint32_t cp = 0;
    const size_t next = NextCharacter(text, at, cp);
    if (cp == '\n') {
      ++lines;
      column = 0;
    } else {
      const size_t width = Wide(cp) ? 2 : 1;
      if (column + width > kFoldLineColumns) {
        ++lines;
        column = 0;
      }
      column += width;
    }
    if (keep_end == std::string::npos) {
      if (Space(cp)) {
        word_end = at; // a line break or a space that ends the kept part is itself the word end
      }
      if (lines > kFoldKeepLines) {
        keep_end = at;
      }
    }
    if (lines > kFoldOverLines) {
      break; // long: the rest need not be read
    }
    at = next;
  }
  if (lines <= kFoldOverLines) {
    return std::nullopt;
  }
  // A word end in the last kept line or so; else the character itself (a long word, or a script without spaces).
  size_t cut = keep_end;
  if (word_end != std::string::npos && keep_end - word_end <= 4 * kFoldLineColumns) {
    cut = word_end;
  }
  cut = OutsideMarks(cut, marks);
  size_t trimmed = cut;
  while (trimmed > 0 && (text[trimmed - 1] == ' ' || text[trimmed - 1] == '\t' || text[trimmed - 1] == '\n' ||
                         text[trimmed - 1] == '\r')) {
    --trimmed;
  }
  if (trimmed > 0) {
    cut = OutsideMarks(trimmed, marks); // a mark never ends in a space, so this only guards
  }
  if (cut == 0 || cut >= text.size()) {
    return std::nullopt; // one link or mention longer than the kept part, to the end: drawn whole
  }
  return cut;
}

} // namespace pp::dude::view
