#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "present/types/Names.h"
#include "view/chat/DownloadRings.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace pp::dude::present {

/** What a received attachment's download card needs from the chat screen (ChatController). UI thread. */
class AttachmentDownloadsHost {
public:
  virtual ~AttachmentDownloadsHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual bool MessagingIsReady() const = 0;
  virtual const std::string& ActiveThreadId() const = 0;
  /** The chat page's document while the chat is shown (messaging ready, the page has one); null otherwise. */
  virtual ui::Element* ShownChatRoot() const = 0;
};

/**
 * A received attachment's download card: Download, the ring (tap: cancel), Retry and "Ask for it", the card's state
 * read from the one message, and the rings drawn in place as progress comes (DownloadRings), redrawn from the true
 * values after a full sync. Remembers which downloads were retried in this run (their failed card says why).
 *
 * UI thread.
 */
class AttachmentDownloads : public Module {
public:
  explicit AttachmentDownloads(AttachmentDownloadsHost& host);

  void Download(const std::string& message_id);
  /** A tap on a download's ring (cancel_attachment_download): it stops and becomes a Download row. */
  void Cancel(const std::string& message_id);
  void Retry(const std::string& message_id);
  /**
   * "Ask for it" on a failed card of a received file (pp-cpp-comms projects/file-delivery § The file ask): asks the
   * sender on a worker; a refusal to ask says why. The card shows "asked" when the hub tells the change.
   */
  void AskForFile(const std::string& message_id);

  /** Download percents moved: only the rings of those downloads are redrawn (no rows built, no store read). */
  void DrawProgress(const std::map<std::string, int>& percents);
  /** A full sync built the rows: the rings drawn directly are drawn again after the layout. */
  void FullSyncDone() { rings_.FullSyncDone(); }
  /** After the layout: the rings and tapped cards drawn directly show the true state again (`root`: the page's
   *  document, null when it has none). */
  void AfterLayout(ui::Element* root);

private:
  /** The tapped card shows its result now (drawn in a posted task, after the click's dispatch). */
  void ShowCard(const std::string& message_id);
  /** What message `message_id`'s not-ready card shows (nullopt: none shows that state). */
  std::optional<DownloadRings::CardState> CardState(const std::string& message_id);

  AttachmentDownloadsHost& host_;
  /** The download rings of the open chat: progress redraws them in place; after a full sync the drawn ones are redrawn. */
  DownloadRings rings_;
  /** Messages whose Retry was tapped in this run and that are not ready yet: their failed card says why. */
  std::unordered_set<std::string> retried_;
  /** A posted draw or a worker's answer finds this part gone. */
  std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

} // namespace pp::dude::present
