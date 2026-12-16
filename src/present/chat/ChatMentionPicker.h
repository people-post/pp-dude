#pragma once

#include "present/AtAiPickerRows.h"
#include "present/ChatPresenter.h"
#include "messaging/GroupMentions.h"
#include "present/chat/ChatMenus.h"
#include "view/chat/ChatScreenState.h"
#include "view/chat/DraftInput.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * The composer's `@` picker in a group chat (group-chat G015). Typing `@` at the start or after a space opens
 * a menu of the group's other members by public nickname (`@everyone` too for the owner); typing on filters
 * it, a finished word or Escape closes it. The query runs from the `@` to the caret, so an `@` typed in front of a
 * word leaves the word alone. Choosing puts `@<nickname> ` in the draft and records the mention;
 * at send, SpansFor() finds the recorded tokens in the final text. Recorded mentions are kept per chat, like
 * its draft. The lists and the span rules are GroupMentions' (feature layer).
 *
 * An `@` that opens the message, in a 1:1 chat or a group, also offers the fixed rows `@ai`, `@ai+` and `@ai++`
 * (AtAiPickerRows.h) before the members. Choosing one writes the literal and a space and records no mention.
 *
 * UI thread.
 */
class ChatMentionPicker {
public:
  ChatMentionPicker(ChatMenusHost& host, ChatPresenter& presenter, ChatScreenState& chat, ui::Context*& context);

  /**
   * The open chat or its group may have changed (a chat opened, messaging refreshed): keeps the group's lines
   * ready — read once on a worker when a group chat opens, again when the group changes, dropped on another chat.
   */
  void SyncThread();
  /** A chat was just opened (even one opened before): the next SyncThread takes its draft as the baseline. */
  void OnChatOpened() { last_thread_.clear(); }
  /** The composer's text changed (typing, or the app setting it): opens, filters or closes the picker. */
  void OnDraftChanged();
  bool IsOpen() const;
  void Close();
  /** Enter / Tab while open: choose the first line. False when nothing was chosen. */
  bool ChooseFirst();
  /** The spans to send `text` (the draft as sent, before any quote) with in `thread_id`. */
  std::vector<TextSpan> SpansFor(const std::string& thread_id, const std::string& text) const;
  /** The chat's draft went out (or was dropped): its recorded mentions go too. */
  void ForgetThread(const std::string& thread_id);
  /** A new profile: nothing recorded for the old one stays. */
  void Reset();

private:
  /** The draft's text as the input holds it now. */
  std::string CurrentDraft() const;
  /** The caret in `text`, as a byte offset (the input counts code points). */
  size_t CaretByte(const std::string& text) const;
  /** Query and show the lines for the draft as it is now (the picker is open on `at_`). */
  void RefreshLines();
  void Show(const std::vector<AtAiRow>& ai_rows, const std::vector<MentionCandidate>& lines, bool ai_first);
  /** Forget the open picker (no menu call): the `@`, its lines, the waiting for members, whether it was shown. */
  void ForgetOpen();
  void Choose(const MentionCandidate& line);
  /** A fixed `@ai` row: its literal replaces the typed `@…`; nothing is recorded for it. */
  void ChooseAtAi(const AtAiRow& row);
  /** Put `inserted` into the draft and the input, the caret after it (a choice made; the change is ours). */
  void ApplyInserted(const std::string& thread_id, const MentionInsert& inserted);
  AtAiPickerChat PickerChat() const;

  ChatMenusHost& host_;
  ChatPresenter& presenter_;
  ChatScreenState& chat_;
  DraftInput draft_input_;
  /** The draft at the last change, and whose it was (a switch of chats is not an edit). */
  std::string last_text_;
  std::string last_thread_;
  /** While open: the byte offset of its `@`, the caret when the lines were made, and the lines shown. */
  std::optional<size_t> at_;
  size_t caret_ = 0;
  std::vector<MentionCandidate> lines_;
  /** The fixed `@ai` rows shown above the members. */
  std::vector<AtAiRow> ai_rows_;
  /** Which kind is the first line shown (AtAiRowsFirst), and whether the menu has been shown for this `@`. */
  bool ai_first_ = true;
  bool shown_ = false;
  /** All the open group's lines, read ahead on a worker; the picker filters them. */
  MentionCandidatePreload preload_;
  /** `@` typed before the lines were there: the picker opens when they arrive. */
  bool waiting_ = false;
  std::map<std::string, std::vector<ComposerMention>> recorded_;
};

} // namespace pp::dude::present
