#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "present/UpdateCard.h"
#include "present/UpdatePrefs.h"
#include "present/types/Names.h"
#include "view/chat/ChatScreenState.h"

#include <optional>
#include <string>

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace pp::dude::present {

/** What the chats list's cards need from the chat screen (ChatController). UI thread. */
class ChatListCardsHost {
public:
  virtual ~ChatListCardsHost() = default;
  /** The profile's store; none before a profile is open. */
  virtual const SessionStore* ProfileStore() const = 0;
  virtual SessionStore* ProfileStore() = 0;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual bool MessagingIsReady() const = 0;
};

/**
 * The cards over the chats list: "save your recovery phrase" (RecoveryReminder.h; "Later" counts toward its one
 * repeat) and, under it, "a new version is available" (UpdateCard.h; Update opens the link when there is a usable one,
 * "Later" hides it on the recovery card's rhythm). The only writer of the shell's recovery_reminder and update_card_*
 * fields.
 *
 * UI thread.
 */
class ChatListCards : public Module {
public:
  ChatListCards(ChatListCardsHost& host, ChatShellState& shell);

  /** Both cards as the chats list is drawn anew (the caller dirties the shell). */
  void Refresh() {
    shell_.recovery_reminder = ReminderShows();
    RefreshUpdate();
  }

  // --- the recovery-phrase card -------------------------------------------------------------------
  bool ReminderShows();
  void OnReminderLater();
  /** The account state (AccountGate): the card shows only for a registered identity. */
  void SetAccountRegistered(bool registered);
  /** Whether this device holds a phrase is read again (a new messaging session, a restore or link). */
  void ForgetRecoveryPhrase() { phrase_present_.reset(); }

  // --- the update card ----------------------------------------------------------------------------
  void BindUpdateCard(UpdateCardPorts ports);
  bool UpdateShows();
  /** Draws it anew (the advice changed). */
  void RefreshUpdate();
  void OnUpdateOpen();
  void OnUpdateLater();

private:
  ChatListCardsHost& host_;
  ChatShellState& shell_;
  bool registered_ = false; // AccountGate's state (SetAccountRegistered)
  /** Whether this device holds a recovery phrase: one vault read per messaging session / identity change. */
  std::optional<bool> phrase_present_;
  UpdateCardPorts ports_;
  /** machine.json's memory of "Later", read when the announced version changes (not on every list refresh). */
  UpdateCardState state_;
  std::optional<std::string> state_for_;
};

} // namespace pp::dude::present
