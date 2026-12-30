#pragma once

#include "messaging/GroupMentions.h"
#include "present/chat/TranscriptRml.h"

#include <optional>
#include <string>
#include <unordered_set>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The long text messages shown whole in a chat with people (view/chat/TextFold.h: a long one folds behind Show more):
 * Show more / Show less flips one, and a search hit or a quote's jump that lands in a folded part opens it. Kept in
 * memory for the session, by message id, so a message stays open when the transcript's window drops it and draws it
 * again; never saved. UI thread.
 */
class MessageFolds {
public:
  /** How RenderTranscript folds: `people_chat` (the chat view of a 1:1 or a group) folds long texts; else none. */
  TextFolding Folding(bool people_chat) const;
  bool Expanded(const std::string& message_id) const { return expanded_.contains(message_id); }
  /** Show more / Show less: true when the message is shown whole now. */
  bool Toggle(const std::string& message_id);
  /**
   * Search makes `message` its current hit for `folded_query` (FoldForSearch): when the first match in the words its
   * bubble shows does not end before the fold's cut, the message is shown whole, so the match is drawn and marked.
   * True when it was folded and is shown whole now (its row is to be drawn again).
   */
  bool RevealSearchHit(const ThreadMessage& message, const std::optional<MentionRoster>& mentions,
                       const std::string& folded_query);
  /**
   * A quote's jump lands on `message`: shown whole when it folds (the quoted words may run into its hidden part). True
   * when it was folded and is shown whole now.
   */
  bool RevealJumpTarget(const ThreadMessage& message, const std::optional<MentionRoster>& mentions);
  /** The session ended (sign-out, profile reset): nothing stays open. */
  void Clear() { expanded_.clear(); }

private:
  std::unordered_set<std::string> expanded_;
};

/** Long texts fold in a chat of `kind`: a 1:1 or a group, people writing to people; an AI thread's answers stay whole. */
inline bool LongTextsFold(const ThreadKind kind) {
  return kind != ThreadKind::Ai;
}

/**
 * Where a search for `folded_query` first matches the words `bubble` shows (its reply's own words, not the quote),
 * folded as the search folds them (FoldForSearch); none when it does not match there.
 */
std::optional<size_t> FirstSearchMatch(const TranscriptTextBubble& bubble, const std::string& folded_query);

} // namespace pp::dude::present
