#pragma once

#include "messaging/GroupMentions.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace pbr {

/** The kind of chat the composer's `@` picker is open in, for its fixed `@ai` rows. */
enum class AtAiPickerChat {
  None,   // an AI thread (the text needs no prefix there), or no chat: no `@ai` rows
  Direct, // a 1:1 chat (private or public)
  Group,
};

inline AtAiPickerChat AtAiPickerChatOf(bool is_ai_thread, bool is_group, bool is_direct) {
  if (is_ai_thread) {
    return AtAiPickerChat::None;
  }
  return is_group ? AtAiPickerChat::Group : (is_direct ? AtAiPickerChat::Direct : AtAiPickerChat::None);
}

/** One fixed line of the picker: the literal that goes into the draft, and the locale key of its one-line hint. */
struct AtAiRow {
  std::string token;    // "@ai", "@ai+", "@ai++" (what pp::messaging::ParseAtAiPrefix reads)
  std::string hint_key; // locale key for the second line
  bool operator==(const AtAiRow&) const = default;
};

/**
 * The fixed `@ai` rows for the `@` at byte `at` of `text` with the caret at `caret`: `@ai` (the answer stays on this
 * device), `@ai+` (the answer is sent to the chat), `@ai++` (the question and the answer are). They are offered only
 * where typing them by hand works — a 1:1 chat and a group (MessageRouter::HandlesAtAi) — and only when the `@` opens
 * the message (nothing but whitespace before it), since anywhere else the text goes out as plain text. A row stays
 * while what was typed after the `@` is a prefix of its literal (ASCII case ignored).
 */
inline std::vector<AtAiRow> AtAiPickerRows(AtAiPickerChat chat, const std::string& text, size_t at, size_t caret) {
  if (chat == AtAiPickerChat::None) {
    return {};
  }
  const std::optional<std::string> query = pp::messaging::MentionQueryAt(text, at, caret);
  if (!query) {
    return {};
  }
  const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
  if (!std::all_of(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(std::min(at, text.size())),
                   [&](char c) { return is_space(static_cast<unsigned char>(c)); })) {
    return {};
  }
  std::string lowered = *query;
  std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  std::vector<AtAiRow> rows;
  for (const AtAiRow& row : {AtAiRow{"@ai", "chat.mention.ai.local"}, AtAiRow{"@ai+", "chat.mention.ai.reply"},
                             AtAiRow{"@ai++", "chat.mention.ai.full"}}) {
    if (row.token.compare(1, lowered.size(), lowered) == 0) { // a longer query cannot match the shorter literal
      rows.push_back(row);
    }
  }
  return rows;
}

} // namespace pbr
