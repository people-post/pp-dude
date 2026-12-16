#pragma once

#include "messaging/GroupMentions.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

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

/**
 * The draft as it was before this change, for TypedMentionTrigger. In the chat the picker last saw it is the last text.
 * In another chat (the first change after one was opened, when no baseline was taken) the draft that came in is not
 * something typed, so nothing is typed against it — except a lone "@", which can only be the first key typed into an
 * empty composer (without this the first `@` of a newly opened chat opened nothing; the second one did).
 */
inline std::string MentionTextBefore(const std::string& thread_id, const std::string& last_thread,
                                     const std::string& last_text, const std::string& text) {
  if (thread_id == last_thread) {
    return last_text;
  }
  return text == "@" ? std::string() : text;
}

/**
 * The order of the picker's lines. Nothing typed after the `@` yet: the three `@ai` rows come first (the message
 * starts with them). Once a character is typed and a member matches, the members come first and the `@ai` rows follow:
 * "@a" then Enter must pick Alice, not send the next words to the AI. No member matches (or a 1:1 chat has none): the
 * `@ai` rows are the list. Enter / Tab always picks the first line shown.
 */
inline bool AtAiRowsFirst(const std::string& query, size_t matching_members) {
  return query.empty() || matching_members == 0;
}

/**
 * The picker was open (its menu was shown) and is not any more, while the picker still thinks it is: the user dismissed
 * it from outside (a click elsewhere, Escape). It stays dismissed until a new `@` is typed, so a later key or the
 * members arriving must not show it again.
 */
inline bool MentionDismissedFromOutside(bool at_set, bool menu_was_shown, bool menu_open) {
  return at_set && menu_was_shown && !menu_open;
}

} // namespace pp::dude::present
