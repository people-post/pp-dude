#include "present/chat/AskAiThreads.h"

#include "common/Utilities.h"
#include "config/SessionStore.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/AccountGate.h"
#include "present/NewsReader.h"
#include "present/PaymentFeedback.h"
#include "view/ViewSystem.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <utility>

namespace pp::dude::present {

AskAiThreads::AskAiThreads(AskAiThreadsHost& host) : host_(host) {
  redirectLogger("ChatController"); // its lines stay where they were before these were their own part
}

std::string AskAiThreads::SharedThread(const bool create) {
  if (!host_.MessagingIsReady() || !host_.Facade()) {
    return {};
  }
  // The AI chat used last is the conversation Home, the panel and "AI chat" continue.
  std::string best;
  int64_t best_at = std::numeric_limits<int64_t>::min();
  if (auto threads = host_.Facade()->ListThreads()) {
    for (const Thread& thread : *threads) {
      if (thread.kind == ThreadKind::Ai && thread.listed && thread.updated_at > best_at) {
        best = thread.id;
        best_at = thread.updated_at;
      }
    }
  }
  if (best.empty() && create) {
    // Not opened: the page under the panel (maybe a chat with a person) stays as it is.
    if (auto created = host_.Facade()->CreateAiThread()) {
      best = created->id;
      host_.SyncShellSessions();
    } else {
      log().warning << "Ask AI: could not create the AI chat: " << created.error().message;
    }
  }
  return best;
}

std::string AskAiThreads::NewThread() {
  if (!host_.MessagingIsReady() || !host_.Facade()) {
    return {};
  }
  // Not opened: the page under the panel stays as it is.
  auto created = host_.Facade()->CreateAiThread();
  if (!created) {
    log().warning << "Ask AI: could not create the AI chat: " << created.error().message;
    return {};
  }
  host_.SyncShellSessions();
  return created->id;
}

bool AskAiThreads::LastIsQuestion(const std::string& thread_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || thread_id.empty()) {
    return false;
  }
  // A news read's hidden request is no question left unanswered: the newest message shown decides.
  constexpr size_t kLookBack = 20;
  auto newest = host_.Facade()->GetMessagesPage(thread_id, std::nullopt, kLookBack);
  const ThreadMessage* shown = newest ? NewestShownMessage(*newest) : nullptr;
  return shown && shown->sender_contact_id == kLocalSelfContactId;
}

std::string AskAiThreads::StoreQuestion(const std::string& thread_id, const std::string& text) {
  if (!host_.MessagingIsReady() || !host_.Facade()) {
    return {};
  }
  ThreadMessage message;
  message.id = util::GenerateUuid();
  message.thread_id = thread_id;
  message.sender_contact_id = kLocalSelfContactId;
  message.text = text;
  message.timestamp = util::NowUnixMs();
  message.transport = MessageTransport::Local;
  auto stored = host_.Facade()->AppendMessage(message);
  if (!stored) {
    log().warning << "Ask AI: could not store the question: " << stored.error().message;
    return {};
  }
  (void)host_.Facade()->NameAiThreadFromFirstMessage(thread_id, text);
  (void)host_.Facade()->UpdatePreview(thread_id, text);
  host_.SyncShellSessions();
  return stored->id.empty() ? message.id : stored->id;
}

bool AskAiThreads::IntroSeen() const {
  return host_.ProfileStore() && host_.ProfileStore()->Snapshot().profile_prefs.ai_panel_intro_seen;
}

void AskAiThreads::MarkIntroSeen() {
  if (!host_.ProfileStore()) {
    return;
  }
  ProfilePreferences prefs = host_.ProfileStore()->Snapshot().profile_prefs;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  prefs.ai_panel_intro_seen = true;
  if (auto saved = host_.ProfileStore()->SaveProfilePrefs(prefs); !saved) {
    log().warning << "Ask AI: could not remember the privacy card: " << saved.error().message;
  }
}

Roe<std::string> AskAiThreads::EnsureSupport() {
  if (!ensure_support_) {
    return Error("Support is not available").WithUser(ViewText("settings.support.unavailable"));
  }
  return ensure_support_();
}

Roe<void> AskAiThreads::SendToSupport(const std::string& thread_id, const std::string& text) {
  if (!AccountRegistered()) {
    // The relay refuses a sender it does not know (401 sender_key_required): say so here, before anything is stored.
    return Error("An account is needed to reach PP Support").WithUser(ViewText("account.choice.message"));
  }
  if (!host_.MessagingIsReady() || !host_.Facade() || thread_id.empty()) {
    return Error("Messaging is not ready").WithUser(ViewText("ask_ai.support.try_later"));
  }
  // A plain message, as typed in that chat (stored and sent now, or queued with its clock when offline).
  if (auto routed = host_.Facade()->RouteMessage(thread_id, text, std::nullopt); !routed) {
    log().warning << "PP Support panel: the message was not sent: " << routed.error().message;
    Error error = routed.error();
    if (error.user.empty()) {
      error.user = PaymentErrorUserMessage(routed.error());
    }
    return error;
  }
  host_.SyncShellSessions(); // the chats list shows it as the newest message there
  return {};
}

std::vector<SupportMessage> AskAiThreads::SupportMessages(const std::string& thread_id, const size_t limit) {
  std::vector<SupportMessage> out;
  if (!host_.MessagingIsReady() || !host_.Facade() || thread_id.empty()) {
    return out;
  }
  auto page = host_.Facade()->GetMessagesPage(thread_id, std::nullopt, static_cast<int>(limit));
  if (!page) {
    return out;
  }
  std::vector<ThreadMessage> messages = std::move(*page);
  std::stable_sort(messages.begin(), messages.end(),
                   [](const ThreadMessage& a, const ThreadMessage& b) { return a.display_order < b.display_order; });
  const int64_t now_ms = util::NowUnixMs();
  std::optional<int64_t> next_mark_change; // the panel reads the marks again with the next change
  for (const ThreadMessage& message : messages) {
    if (std::optional<SupportMessage> read =
            SupportMessageOf(message, host_.AskAiSendMarkOf(message, now_ms, next_mark_change))) {
      out.push_back(std::move(*read));
    }
  }
  return out;
}

void AskAiThreads::SyncInbox() {
  if (host_.MessagingIsReady() && host_.Facade()) {
    host_.Facade()->SyncInboxFromWake(/*force=*/false); // the preferred relay; the fetch itself runs on a worker
  }
}

} // namespace pp::dude::present
