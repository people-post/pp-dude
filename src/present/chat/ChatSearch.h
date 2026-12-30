#pragma once

#include "common/Module.h"
#include "present/ThreadSearchSession.h"
#include "present/chat/ChatTranscriptScroller.h"
#include "present/types/Names.h"
#include "view/chat/ChatScreenState.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace pp::dude::present {

/** What search inside a chat needs from the chat screen (ChatController). UI thread. */
class ChatSearchHost {
public:
  virtual ~ChatSearchHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  virtual bool MessagingIsReady() const = 0;
  /** The rows shown are marked again: a new query or a step changes the tint, not the rows. */
  virtual void SearchRedecorate() = 0;
  /** Shows `message_id` of the open chat (ChatTranscriptScroller::JumpToMessage). */
  virtual ChatTranscriptScroller::JumpResult SearchJumpTo(const std::string& message_id) = 0;
};

/**
 * Search inside the open chat (DEV/PLAN-chat-search.md; the decisions are ThreadSearchSession's): the box's query (applied once typing settles), the index of the chat's text (built on a
 * worker, rebuilt when its messages change, dropped when the search closes), the hits and the step between them, and
 * where the focus goes next. The only writer of the chat screen's search_* fields.
 *
 * UI thread.
 */
class ChatSearch : public Module {
public:
  ChatSearch(ChatSearchHost& host, ChatScreenState& chat);

  bool IsOpen() const { return session_.view().open; }
  /** The chat it was opened on (empty: closed). */
  const std::string& Thread() const { return thread_; }
  /** Already open on `thread_id`. */
  bool OpenOn(const std::string& thread_id) const { return IsOpen() && thread_ == thread_id; }
  /** Opens on `thread_id` (the caller checked it may) and starts reading its index. */
  void Open(const std::string& thread_id);
  /**
   * The one way the search ends (Cancel, Esc, another chat, background, profile reset): the index is dropped.
   * `refocus_composer`: the user closed it, so typing goes on in the composer.
   */
  void Close(bool refocus_composer = false);
  /** The box takes the focus after the next layout. */
  void FocusInput() { focus_ = Focus::Input; }

  // --- the search bar -----------------------------------------------------------------------------
  void OnQueryChanged();
  /** Enter in the search box: searches what was just typed, else steps to the next older hit. */
  void OnEnter();
  void Older();
  void Newer();

  /** Per frame: a settled query is applied; an index rebuild that waited is started. */
  void Tick();
  /**
   * The open chat's rows were drawn again (SyncDisplayFromThread): another chat closes the search; messages added or
   * removed (in the rows shown, or at the chat's end when the rows shown are older history) rebuild the index.
   */
  void OnRowsSynced(bool thread_changed, const std::string& thread_id, const std::string& prev_tail_id,
                    size_t prev_count, bool rows_end_at_chat_end);
  /** A message was deleted here: its hit goes at once; the view stays where the user is. */
  void OnMessageDeleted(const std::string& message_id);
  /** Messages of the searched chat were added or removed: rebuild the index (at most every 2 s, one at a time). */
  void OnMessagesChanged();

  /** The query the rows are marked with (FoldForSearch; empty while closed). */
  const std::string& FoldedQuery() const { return folded_query_; }
  /** The rows drawn now: the hits tinted, the query marked in their text (while open). */
  void MarkRows(std::vector<MessageDisplayRow>& rows) const;
  /** The element to focus after the next layout ("search-input" / "draft-input"), and that it was moved. */
  std::optional<std::string> FocusTarget() const;
  void FocusMoved() { focus_ = Focus::None; }

private:
  /** Copies the session's view into the data model and marks the shown rows again (no rows rebuilt). */
  void ApplyView();
  /** Scrolls to the session's pending jump; a hit whose message is gone is dropped and the next one taken. */
  void JumpToHit();
  /** Reads and decrypts the chat on a worker, indexes it there; the UI thread gets the index for `generation`. */
  void StartIndex(uint64_t generation);

  ChatSearchHost& host_;
  ChatScreenState& chat_;
  ThreadSearchSession session_;             // its index lives only while open
  std::string thread_;                      // the chat it was opened on
  std::string thread_tail_;                 // that chat's newest message id when last checked
  std::unordered_set<std::string> hit_ids_; // the rows whose matching text the decorator marks
  std::string current_id_;
  std::string folded_query_;
  /** Typing settles for kSearchDebounce before the query is applied. */
  std::optional<std::chrono::steady_clock::time_point> query_due_;
  enum class Focus { None, Input, Composer };
  Focus focus_ = Focus::None; // moved after the next layout (data-if shows the element first)
};

} // namespace pp::dude::present
