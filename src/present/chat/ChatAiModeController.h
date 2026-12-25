#pragma once

#include "present/chat/ChatAiMode.h"

#include <functional>
#include <string>

namespace pp::dude::present {

/** What the chat's AI mode needs of the chat around it (ChatController wires them). */
struct ChatAiModePorts {
  /** The open chat ("" for none). */
  std::function<std::string()> active_thread;
  /** Whether the open chat has an AI mode now (ChatOffersAiMode). */
  std::function<bool()> offered;
  std::function<std::string()> draft;
  std::function<void(const std::string& text)> set_draft;
  /** No AI model is set up: the hint says where to set one up. */
  std::function<bool()> no_model;
  std::function<void()> show_model_setup;
  /** The composer is editing one of our messages; ending it gives back the draft from before. */
  std::function<bool()> editing;
  std::function<void()> cancel_edit;
  /** An answer runs, or a question waits, in the open chat: Escape is for that first. */
  std::function<bool()> answer_pending;
  /** The typed question with the quote being replied to, if any, under it. */
  std::function<std::string(const std::string& question)> with_quote;
  /**
   * Only me: `question` to this device's AI for `thread_id`, as AtAiMode::Local. It never goes through the chat's
   * `@ai` text, so nothing in it can make it a share. The port clears the draft once the question is taken.
   */
  std::function<void(const std::string& thread_id, const std::string& question)> ask_locally;
  /** A shared level: `text` ("@ai+ …" / "@ai++ …") goes out on the chat's `@ai` path, its confirm included. */
  std::function<void(const std::string& text)> send_shared;
  /** The mode, its level or its note changed: the view's fields follow. */
  std::function<void()> changed;
};

/**
 * The chat's AI mode in the composer: switching it on and off, a send at the lit level, and the field's two texts. The
 * mode's field is its own: switched on, the message typed for the chat's people is set aside and the field holds only
 * the question; whatever happens, nothing typed for people is lost and no question stays where Enter would send it to
 * them:
 * - switched off (the bar's ×, Escape, Ask AI again), the question is kept for Ask AI again in that chat and the
 *   people's message comes back;
 * - leaving the chat, a phone's Back to Chats or the chat losing its AI mode give the people's message back too; the
 *   question goes with the mode (kept only when the chat lost it);
 * - a profile reset drops both.
 * An edit and the mode do not mix: switching the mode on ends an edit (its draft from before is the one set aside),
 * and no edit starts while it is on.
 */
class ChatAiModeController {
public:
  explicit ChatAiModeController(ChatAiModePorts ports) : ports_(std::move(ports)) {}

  /** On in the open chat. */
  bool On() const;
  AiModeLevel Level() const { return mode_.Level(); }

  /** On in the open chat: the field's message for people is set aside, the question kept from before shows. */
  void Enter();
  /** The bar's ×, Escape, Ask AI again: off, the question kept for Ask AI again here, the people's message back. */
  void Leave();
  void Toggle();
  void SetLevel(AiModeLevel level);

  /** Escape leaves the mode only once no answer runs or waits in the chat: stopping that comes first. */
  bool EscapeLeaves() const;
  /** No edit starts while the mode is on. */
  bool OffersEdit() const { return !On(); }

  /**
   * The composer moves from `owner`'s chat to another: what `owner` keeps as its draft. With the mode on there, the
   * mode goes and its question with it; the chat keeps the message set aside for its people.
   */
  std::string DraftLeavingChat(const std::string& owner, const std::string& current);
  /** The open chat is no longer on screen (a phone's Back to Chats): the mode and its question go, the people's
   *  message comes back. */
  void ChatHidden();
  /** The open chat changed, or lost its AI mode: off unless it is still the chat the mode is on in. */
  void Follow();
  /** A new profile: nothing of the old one's mode stays. */
  void Reset();

  /**
   * A send from the composer: true when the mode took it. Without a model nothing is sent and the draft stays. A
   * leading `@ai` literal in the field is taken off: the lit level says who sees what.
   */
  bool Send(const std::string& typed);

  /** Text that goes back to `thread_id`'s field (a cancelled confirm, a full queue): without its `@ai` literal while
   *  the mode is on there, so the lit level applies when it is sent again. */
  std::string PutBack(const std::string& thread_id, const std::string& text) const;

private:
  ChatAiModePorts ports_;
  ChatAiMode mode_;
  /** The chat whose field still holds the question of a mode that went off when another chat opened. */
  std::string question_owner_;
  /** The message typed for the chat's people before the mode came on: back in the field when it goes. */
  std::string people_draft_;
};

} // namespace pp::dude::present
