#include "present/chat/MessageFolds.h"

#include "present/ThreadSearch.h"
#include "view/chat/TextFold.h"

namespace pp::dude::present {

TextFolding MessageFolds::Folding(const bool people_chat) const {
  TextFolding folding;
  folding.on = people_chat;
  if (people_chat) {
    folding.expanded = [this](const std::string& message_id) { return Expanded(message_id); };
  }
  return folding;
}

bool MessageFolds::Toggle(const std::string& message_id) {
  if (expanded_.erase(message_id) > 0) {
    return false;
  }
  expanded_.insert(message_id);
  return true;
}

std::optional<size_t> FirstSearchMatch(const TranscriptTextBubble& bubble, const std::string& folded_query) {
  if (folded_query.empty()) {
    return std::nullopt;
  }
  // FoldForSearch also trims the ends: the trimmed start is added back, so the offset is one into `bubble.text`.
  const size_t lead = bubble.text.find_first_not_of(" \t\n\r\f\v");
  if (lead == std::string::npos) {
    return std::nullopt;
  }
  const size_t at = FoldForSearch(bubble.text).find(folded_query);
  if (at == std::string::npos) {
    return std::nullopt;
  }
  return lead + at;
}

bool MessageFolds::RevealSearchHit(const ThreadMessage& message, const std::optional<MentionRoster>& mentions,
                                   const std::string& folded_query) {
  if (Expanded(message.id)) {
    return false;
  }
  const std::optional<TranscriptTextBubble> bubble = TextBubbleFor(message, mentions);
  if (!bubble) {
    return false;
  }
  const std::optional<size_t> cut = view::TextFoldCut(bubble->text, bubble->marks);
  const std::optional<size_t> match = FirstSearchMatch(*bubble, folded_query);
  // A match that runs past the cut is not drawn whole (the folded text ends at the cut), so it opens too.
  if (!cut || !match || *match + folded_query.size() <= *cut) {
    return false;
  }
  expanded_.insert(message.id);
  return true;
}

bool MessageFolds::RevealJumpTarget(const ThreadMessage& message, const std::optional<MentionRoster>& mentions) {
  if (Expanded(message.id)) {
    return false;
  }
  const std::optional<TranscriptTextBubble> bubble = TextBubbleFor(message, mentions);
  if (!bubble || !view::TextFoldCut(bubble->text, bubble->marks)) {
    return false;
  }
  expanded_.insert(message.id);
  return true;
}

} // namespace pp::dude::present
