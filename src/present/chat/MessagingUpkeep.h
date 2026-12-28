#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "messaging/hub/ConversationsFacade.h" // RelayRegistrationSignal (the module's interface, CR030)
#include "present/chat/MessagingReadyTasks.h"
#include "present/chat/SendFailureFix.h"
#include "present/types/Names.h"
#include "view/chat/ChatScreenState.h"
#include "view/chat/RegistrationRecovery.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace pp::dude::present {

/** What messaging's upkeep needs from the chat screen (ChatController). UI thread. */
class MessagingUpkeepHost {
public:
  virtual ~MessagingUpkeepHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual bool MessagingIsReady() const = 0;
  /** The vault is open (false once it locks). */
  virtual bool MessagingReady() const = 0;
  virtual SessionStore& Store() = 0;
  /** One up each time messaging is wired or goes away: a task's result is stored only in the session it started in. */
  virtual uint64_t MessagingSession() const = 0;
  /** The Brief key's mint run, shared with the 401 renewal (AgentTurnController). */
  virtual const std::shared_ptr<CoalescedRun>& UpkeepBriefKeyRun() const = 0;
  /** A Brief key mint ended (AgentTurnController::OnBriefKeyMintEnded). */
  virtual void UpkeepBriefKeyMintEnded(const BriefKeyMintEnd& end) = 0;
  /** A renewal or a mint changed the identity: the recovery phrase card and the AI's key read it again. */
  virtual void UpkeepIdentityChanged() = 0;
  /** A failed message's "update their card": the contact page's refresh; false when one already runs for it. */
  virtual bool UpkeepRefreshContact(const std::string& contact_id,
                                    std::function<void(const ContactRefreshResult&)> done) = 0;
  /** A failed message is sent again once a card was updated. */
  virtual void UpkeepResend(const std::string& thread_id, const std::string& message_id) = 0;
  virtual void UpkeepToast(const std::string& text) = 0;
};

/**
 * What keeps messaging working after unlock: the push binding, the registration renewal and the Brief key mint off
 * the UI thread (MessagingReadyTasks), the recovery when the relay does not know this account (B216,
 * RegistrationRecovery: the reconnect row and alert), and the choice made on a failed message's red mark
 * (SendFailureFix). The only writer of the shell's show_reconnect_banner.
 *
 * UI thread.
 */
class MessagingUpkeep : public Module {
public:
  MessagingUpkeep(MessagingUpkeepHost& host, ChatShellState& shell);

  /** The facade was bound (or unbound): the send fix starts over and the tasks are made for it. */
  void OnFacadeBound();
  /** The reconnect row and alert register again through Me → Profile's action (SettingsController::ReconnectAccount). */
  void BindReconnectAccount(std::function<void(std::function<void(bool ok)> done)> reconnect) {
    reconnect_account_ = std::move(reconnect);
  }
  /** What the relay said about this account's registration (RelayAccess::SetOnRelayRegistrationSignal). */
  void OnRelaySignal(RelayRegistrationSignal signal);
  /** The reconnect row or alert was tapped. */
  void OnReconnectTapped();

  /** Binds this device's push tokens off the UI thread (one run at a time). */
  void SyncPushDevices();
  /** Renews the network registration if it is due (off the UI thread; the result is stored back on it). */
  void RenewRegistration();
  /** Mints a Brief guest key for `llm_base_url` when none is stored. */
  void MintBriefKey(const std::string& llm_base_url);
  /** A 401 renewal held the Brief key run while a mint was asked for: ask again (does nothing once a key is stored). */
  void RetryBriefKeyMint();
  /**
   * Runs `run` (a registration the user asked for) now, or, while the automatic renewal is out, once it ends
   * ("Reconnecting, please wait."), so the two never overlap. `run` holds the renewal's slot until it calls the
   * `release` it is given, once, on every way out.
   */
  void RunWhenRegistrationIdle(std::function<void(std::function<void()> release)> run);
  /** Messaging was torn down for a registration (reset): frees the renewal slot a registration still holds. */
  void OnMessagingTornDown();
  /** Messaging went away (sign-out, a profile reset): the tasks free their runs and the recovery starts over. */
  void OnMessagingGone();

  /** The choice made on a failed message's red mark: update their card or ours, then send it again. */
  SendFailureFix& SendFix() { return send_fix_; }

private:
  void MakeReadyTasks();
  void MakeSendFixPorts();
  /** A renewal ended (MessagingReadyTasks' renew_hint): tells the recovery how. */
  void OnRecoveryRenewal(const RenewResult& result, bool auto_renew);
  void ApplyRecovery(const RecoveryActions& actions);
  /** What each recovery action does here (the renewal: mark the registration expired, stored, then run the task). */
  RecoveryHooks MakeRecoveryHooks();
  /** After messaging went away: the recovery starts over (the row goes). */
  void ResetRecovery();

  MessagingUpkeepHost& host_;
  ChatShellState& shell_;
  /** Push binding, registration renewal and the Brief key mint off the UI thread. Made in OnFacadeBound. */
  std::unique_ptr<MessagingReadyTasks> ready_tasks_;
  /** B216: the relay does not know this account; register again, or ask the user. */
  RegistrationRecovery recovery_;
  std::function<void(std::function<void(bool ok)> done)> reconnect_account_;
  /** The choice made on a failed message's red mark: update their card or ours, then send it again (in memory only). */
  SendFailureFix send_fix_;
};

} // namespace pp::dude::present
