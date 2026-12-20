#pragma once

#include "ai/MarkdownToRml.h"
#include "ai/hub/AgentSession.h"
#include "common/Module.h"
#include "present/NewsReader.h"
#include "present/types/Names.h"
#include "view/ChatWidgetTypes.h"
#include "view/FlowCoordinatorPorts.h"
#include "view/chat/ChatScreenState.h"
#include "view/shell/ShellNavigationPorts.h"

#include <chrono>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace pp::dude::present {

/** What the news reader needs from the chat screen (ChatController). UI thread. */
class NewsReaderHost {
public:
  virtual ~NewsReaderHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  virtual bool MessagingIsReady() const = 0;
  /** The vault is open (false once it locks). */
  virtual bool MessagingReady() const = 0;
  virtual const std::string& ActiveThreadId() const = 0;
  /** The open chat's rows are built again. */
  virtual void SyncDisplayFromThread() = 0;
  /** A tapped item must wait: a turn runs in `thread_id`, or no turn may start now (AgentTurnController). */
  virtual bool NewsReadMustWait(const std::string& thread_id) const = 0;
  /** Starts reading an item in `thread_id` (AgentTurnController::StartNewsRead). */
  virtual SubmitOutcome NewsStartRead(const std::string& thread_id, const std::string& request_text,
                                      const std::string& title, bool retry) = 0;
  virtual void NewsToast(const std::string& text) = 0;
  /** "Open original": the item's own URL, a news item of the AI assistant's own answer (the trusted path). */
  virtual void NewsOpenTrustedUrl(const std::string& url) = 0;
};

/**
 * The news reader sheet (DEV/PLAN-news-inline-digest.md; view "news_reader"): the items of the answer it was opened on
 * and the one it shows, its layer (a modal page sheet), what each AI chat has read (read once from its hidden news
 * rows), the read that runs in each chat and the text it streamed so far (memory only). The only writer of the chat
 * screen's news_reader_* fields.
 *
 * UI thread.
 */
class NewsReaderSheet : public Module {
public:
  /** `chat_links`: message id -> the link table of an AI answer (ChatController's, read only). */
  NewsReaderSheet(NewsReaderHost& host, const ShellNavigationPorts& navigation, const FlowCoordinatorPorts& flow,
                  ChatScreenState& chat, const std::map<std::string, std::vector<MarkdownLink>>& chat_links);

  /** The sheet is up (its layer is pushed): Tab cycles through its buttons. */
  bool IsUp() const { return layer_ >= 0; }

  /** A tap on news item `tapped` of answer `entry_id` whose links are `links`, in AI thread `thread_id`. */
  void Open(const std::string& thread_id, const std::string& entry_id, const std::vector<MarkdownLink>& links,
            const MarkdownLink& tapped);
  /** Previous / Next under the reader (`step` -1 / +1); ignored while it is off. */
  void Step(int step);
  /** "Try again" under the failure line: the same item read again in place (ignored just after the failure showed). */
  void Retry();
  /** "Open original": the item's own URL in the system browser (the trusted path). */
  void OpenOriginal();
  /** Closes the sheet if it is open (lock, sign-out, the chat deleted or cleared). */
  void Close();

  /** Greys the news items already read in `rows` of `thread_id`; `news_texts`: message id -> stored text of the
   *  answers drawn with news items. */
  void MarkReadItems(std::vector<MessageDisplayRow>& rows, const std::string& thread_id,
                     const std::map<std::string, std::string>& news_texts);
  /** The running news read of `thread_id` streamed more text: kept in memory, drawn when a redraw is due. */
  void OnReadText(const std::string& thread_id, const std::string& text_so_far);
  /** Redraws the open reader with its read's streamed text when NewsStreamText says a redraw is due (per tick too). */
  void DrawStream();
  /** A news read of `thread_id` ended (digest, failure, error or stop): the reader and the list show what it left. */
  void OnReadEnded(const std::string& thread_id);

  /** Chat `thread_id` was deleted: its sheet closes; its read, reads and streamed text go. */
  void OnChatDeleted(const std::string& thread_id);
  /** The history of `thread_id` was cleared: its sheet closes; its reads are read again when next needed. */
  void OnChatCleared(const std::string& thread_id);
  /** The vault locked: the sheet closes (its digest is plaintext); what was read and streamed goes. */
  void OnLocked();
  /** Sign-out, a profile reset: the sheet closes and everything goes. */
  void ForgetAll();

private:
  struct OpenReader {
    std::string thread_id;
    std::vector<NewsItem> items;
    size_t index = 0;
  };

  /** Shows item `index` of the open reader's list: its stored digest, or reads it (NewsReader decides); `retry`: from
   *  "Try again" (the metrics line says so). */
  void ShowItem(size_t index, bool retry = false);
  /** The reader's state into the data model. */
  void Apply();
  /** The news items `thread_id` has read (read once, dropped when a read ends or the chat is cleared). */
  const NewsReads& ReadsOf(const std::string& thread_id);

  NewsReaderHost& host_;
  const ShellNavigationPorts& navigation_;
  const FlowCoordinatorPorts& flow_;
  ChatScreenState& chat_;
  const std::map<std::string, std::vector<MarkdownLink>>& chat_links_;

  std::optional<OpenReader> reader_;
  int layer_ = -1;
  std::optional<std::chrono::steady_clock::time_point> failed_since_; // the failure line appeared (retry guard)
  std::map<std::string, std::string> reading_url_;                    // AI thread -> the URL its running read reads
  std::map<std::string, NewsReads> reads_;                            // AI thread -> its read items (ReadsOf)
  std::map<std::string, NewsStreamText> streams_; // AI thread -> its running read's text so far (never stored)
};

} // namespace pp::dude::present
