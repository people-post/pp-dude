#pragma once

#include "common/Module.h"
#include "present/ChatPresenter.h"
#include "present/SupportAsk.h"
#include "present/types/Names.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace pp::dude::present {

/** What the ask-AI panel's chats need from the chat screen (ChatController). UI thread. */
class AskAiThreadsHost {
public:
  virtual ~AskAiThreadsHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  virtual bool MessagingIsReady() const = 0;
  /** The profile's store; none before a profile is open. */
  virtual const SessionStore* ProfileStore() const = 0;
  virtual SessionStore* ProfileStore() = 0;
  /** The chats list is drawn again (a chat was made, a message stored or sent). */
  virtual void SyncShellSessions() = 0;
  /** The send mark a message shows now (ChatPresenter::SendMarkOf). */
  virtual SendMark AskAiSendMarkOf(const ThreadMessage& message, int64_t now_ms,
                                   std::optional<int64_t>& next_change) const = 0;
};

/**
 * The chats the ask-AI panel reads and writes (DEV/PLAN-ui-batch5-ask-ai.md): the AI chat Home, the panel and "AI
 * chat" continue, a new one, the questions stored in it, PP Support's chat (made on first use, its messages and what
 * is sent there), and whether the panel's privacy card was seen. Messaging and the profile store only; the panel and
 * the screen are elsewhere.
 *
 * UI thread.
 */
class AskAiThreads : public Module {
public:
  explicit AskAiThreads(AskAiThreadsHost& host);

  /** The AI chat used last; none yet and `create`: a new one (not opened). Empty: messaging is not up. */
  std::string SharedThread(bool create);
  /** A new AI chat (not opened); empty when it could not be made. */
  std::string NewThread();
  /** The newest message shown in `thread_id` is the user's: a question still waiting for its answer. */
  bool LastIsQuestion(const std::string& thread_id);
  /** Stores `text` as the user's question in `thread_id` (names a new chat after it); its message id, or empty. */
  std::string StoreQuestion(const std::string& thread_id, const std::string& text);
  bool IntroSeen() const;
  void MarkIntroSeen();

  // --- PP Support ---------------------------------------------------------------------------------
  /** Opens (or makes) PP Support's chat: the port Application binds; none bound: support is unavailable. */
  void BindEnsureSupport(std::function<Roe<std::string>()> ensure_support) {
    ensure_support_ = std::move(ensure_support);
  }
  Roe<std::string> EnsureSupport();
  /** Sends `text` to PP Support's chat as a plain message (an account is needed: the relay refuses others). */
  Roe<void> SendToSupport(const std::string& thread_id, const std::string& text);
  /** The newest `limit` messages there, oldest first, with their send marks. */
  std::vector<SupportMessage> SupportMessages(const std::string& thread_id, size_t limit);
  /** Asks the preferred relay for new messages (the fetch runs on a worker). */
  void SyncInbox();

private:
  AskAiThreadsHost& host_;
  std::function<Roe<std::string>()> ensure_support_;
};

} // namespace pp::dude::present
