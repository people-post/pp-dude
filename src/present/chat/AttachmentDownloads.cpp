#include "present/chat/AttachmentDownloads.h"

#include "common/runtime/AppRuntime.h"
#include "delivery/ChatPayloadCodec.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/AttachmentRetryNote.h"
#include "present/chat/TranscriptRml.h"
#include "view/UserFeedback.h"

#include <utility>

namespace pp::dude::present {

AttachmentDownloads::AttachmentDownloads(AttachmentDownloadsHost& host) : host_(host) {
  redirectLogger("ChatController"); // its lines stay where they were before the cards were their own part
}

void AttachmentDownloads::Retry(const std::string& message_id) {
  ConversationsFacade* facade = host_.Facade();
  if (!host_.MessagingIsReady() || !facade || message_id.empty()) {
    return;
  }
  retried_.insert(message_id);
  log().info << "attachment retry: tapped";
  facade->RetryAttachmentDownload(host_.ActiveThreadId(), message_id);
  ShowCard(message_id);
}

void AttachmentDownloads::AskForFile(const std::string& message_id) {
  ConversationsFacade* facade = host_.Facade();
  if (!host_.MessagingIsReady() || !facade || message_id.empty()) {
    return;
  }
  log().info << "file ask: tapped";
  AppRuntime::PostWorkerNormal(
      [facade, thread_id = host_.ActiveThreadId(), message_id, alive = std::weak_ptr<int>(alive_)]() {
        if (!alive.lock()) {
          return;
        }
        const Roe<void> asked = facade->AskForFile(thread_id, message_id); // a lane send: blocks briefly
        if (asked) {
          return; // the hub tells the change: the card redraws to "asked"
        }
        const std::string why = FileAskErrorText(asked.error().code);
        AppRuntime::PostUI([alive, why]() {
          if (!alive.lock()) {
            return;
          }
          UserFeedback::Fail(why); // nothing changed: the card stays as it was
        });
      });
}

void AttachmentDownloads::Download(const std::string& message_id) {
  ConversationsFacade* facade = host_.Facade();
  if (!host_.MessagingIsReady() || !facade || message_id.empty()) {
    return;
  }
  facade->RequestAttachmentDownload(host_.ActiveThreadId(), message_id);
  ShowCard(message_id);
}

void AttachmentDownloads::Cancel(const std::string& message_id) {
  ConversationsFacade* facade = host_.Facade();
  if (!host_.MessagingIsReady() || !facade || message_id.empty()) {
    return;
  }
  facade->CancelAttachmentDownload(host_.ActiveThreadId(), message_id);
  ShowCard(message_id);
}

std::optional<DownloadRings::CardState> AttachmentDownloads::CardState(const std::string& message_id) {
  ConversationsFacade* facade = host_.Facade();
  if (!facade) {
    return std::nullopt;
  }
  auto message = facade->GetMessage(host_.ActiveThreadId(), message_id); // the one message, not the transcript
  const TranscriptFacts facts = facade->TranscriptFactsFor();
  if (!message || !*message || !facts.attachment) {
    return std::nullopt;
  }
  const TranscriptAttachmentView view = facts.attachment(**message);
  const std::optional<AttachmentFetch> fetch = NotReadyCardFetch(view.state);
  DownloadRings::CardState card{fetch.value_or(AttachmentFetch::Failed), view.download_percent};
  if (view.state == AttachmentDownloadState::Ready) {
    retried_.erase(message_id);
  } else if (retried_.count(message_id) != 0) {
    // After a Retry a failed card says why, so it never looks as it did before the tap.
    RetryFacts retry;
    retry.retried = true;
    retry.failed = view.state == AttachmentDownloadState::Failed;
    retry.device_offline = facade->DeviceOffline();
    const auto fields = ChatPayloadCodec::DecodeAttachmentJson((*message)->payload_json);
    retry.has_server_copy = !fields || !fields->url.empty(); // undecodable: no claim about the sender
    const RetryNote note = DecideRetryNote(retry);
    if (const char* key = RetryNoteKey(note)) {
      card.note_key = key;
      log().info << "attachment retry: not downloaded, reason=" << RetryNoteWord(note);
    }
  }
  if (view.state == AttachmentDownloadState::Failed) {
    // The file ask's line (the sender's answer, or that we asked) comes before a retry's.
    const FileAskNote ask = DecideFileAskNote(view.ask);
    if (ask.note_key != nullptr) {
      card.note_key = ask.note_key;
    }
    card.offer_ask = ask.offer_ask;
  }
  if (!fetch) {
    return std::nullopt; // no not-ready card shows this state
  }
  return card;
}

void AttachmentDownloads::ShowCard(const std::string& message_id) {
  // Called from a tap handler, i.e. inside the click's dispatch, and the tapped button lives in the markup the redraw
  // replaces: drawing here frees the button's data-event controller while it still runs (a use-after-free). So only
  // note the tap; the posted task runs in the same loop turn once ProcessEvents has returned (Application::Run:
  // ProcessEvents, RunUITasks, then layout and the frame), so the card still changes before the next frame is drawn.
  if (!rings_.NoteTapped(message_id)) {
    return; // a draw is already posted for this dispatch
  }
  AppRuntime::PostUI([this, alive = std::weak_ptr<int>(alive_)]() {
    if (!alive.lock()) {
      return; // the controller is gone
    }
    // Not showing (or no document): the notes are dropped, the rows are drawn from the true state when the chat is shown.
    // A tap shows its result on its own card(s) now, whatever the full sync does and whenever it comes (the state change
    // still reaches it: it draws the rows from the true state and RedrawCards then makes sure of this card).
    (void)rings_.ShowNoted(host_.ShownChatRoot(), [this](const std::string& id) { return CardState(id); });
  });
}

void AttachmentDownloads::DrawProgress(const std::map<std::string, int>& percents) {
  ui::Element* root = host_.ShownChatRoot();
  if (!root) {
    return; // not showing: the rows are drawn from the true state when the chat is shown
  }
  (void)rings_.Apply(root, percents);
}

void AttachmentDownloads::AfterLayout(ui::Element* root) {
  ConversationsFacade* facade = host_.Facade();
  if (!rings_.RedrawDue() || !facade || !root) {
    return;
  }
  // The rows of the sync before this layout are on the screen: the rings drawn directly show the true value again.
  rings_.Redraw(root, [facade](const std::string& key) { return facade->AttachmentProgressForKey(key); });
  rings_.RedrawCards(root, [this](const std::string& message_id) { return CardState(message_id); });
}

} // namespace pp::dude::present
