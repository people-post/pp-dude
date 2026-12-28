#include "present/chat/MessagingUpkeep.h"

#include "common/Metrics.h"
#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "config/SessionStore.h"
#include "core/net/BackendGuestLlmClient.h"
#include "core/net/BackendLlmKeyRenewal.h"
#include "core/net/RegistrationClient.h"
#include "core/people/RegistrationStatus.h"
#include "core/types/IPushDeviceRegistrar.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/chat/PushRegisterLogText.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"
#include "view/shell/DataModelHost.h"

#include <chrono>
#include <optional>
#include <utility>

namespace pp::dude::present {

namespace {

/** Milliseconds of a monotonic clock, for the recovery's attempt times. */
int64_t SteadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

MessagingUpkeep::MessagingUpkeep(MessagingUpkeepHost& host, ChatShellState& shell) : host_(host), shell_(shell) {
  redirectLogger("ChatController"); // its lines stay where they were before the upkeep was its own part
}

void MessagingUpkeep::OnFacadeBound() {
  send_fix_.Reset();
  MakeSendFixPorts();
  MakeReadyTasks();
}

void MessagingUpkeep::MakeReadyTasks() {
  ready_tasks_.reset();
  if (!host_.Facade()) {
    return;
  }
  // The three network ports run on a worker: they touch only the facade and the parts (their identity store and
  // clients lock themselves) and never this controller, the Store, preferences or UserFeedback. Everything else runs
  // on the UI.
  ConversationsFacade* const facade = host_.Facade();
  RelayAccess* const relays = host_.Parts().relays;
  ProviderRegistrations* const registrations = host_.Parts().registrations;
  MessagingReadyTasks::Ports ports;
  ports.run_worker_then_ui = [](std::function<void()> work, std::function<void()> on_ui) {
    AppRuntime::PostWorkerAndReplyOnUI<int>(
        WorkerLane::Normal,
        [work = std::move(work)]() {
          work();
          return 0;
        },
        [on_ui = std::move(on_ui)](int) { on_ui(); });
  };
  ports.session = [this]() { return host_.MessagingSession(); };
  ports.still_ready = [this](const uint64_t started) {
    return started == host_.MessagingSession() && host_.MessagingReady();
  };
  // Its result in the log (the controller's channel; this runs on a worker, so not through `this`): never the error's
  // text, which may carry an address or a token (PushRegisterLogText).
  ports.register_push = [relays]() {
    static logging::Logger push_log = logging::getLogger("ChatController");
    const Roe<void> result = relays->SyncPushDevices();
    if (result) {
      push_log.info << PushRegisterLogText(result);
    } else {
      push_log.warning << PushRegisterLogText(result);
    }
  };
  ports.auto_renew = [this]() { return host_.Store().Snapshot().profile_prefs.auto_renew_registration; };
  ports.renew_network = [facade, registrations](const bool auto_renew) {
    RenewResult out;
    // The account this renewal runs for, read before the network: its result is stored only into that one.
    const std::optional<LocalIdentity> identity = facade->GetIdentity();
    if (!identity || identity->account_id.empty()) {
      out.error = Error("Messaging is not ready");
      return out;
    }
    out.account_id = identity->account_id;
    auto renewed = registrations->MaybeAutoRenewRegistrationNetworkOnly(auto_renew);
    if (!renewed) {
      out.error = renewed.error();
    } else {
      out.registration = std::move(*renewed);
    }
    return out;
  };
  ports.renew_persist = [this](const RegistrationResult& registration, const std::string& account_id) -> Roe<void> {
    if (!host_.Facade()) {
      return Error("Messaging is not ready");
    }
    if (auto saved = host_.Parts().registrations->PersistRegistrationRenewal(registration, account_id); !saved) {
      return saved.error();
    }
    return {};
  };
  ports.renew_hint = [this](const RenewResult& result, const bool auto_renew) {
    OnRecoveryRenewal(result, auto_renew);
    if (result.error) {
      log().warning << "Auto-renew registration failed: " << result.error->message;
    } else if (result.registration) {
      log().info << "Network registration auto-renewed";
    } else {
      const std::optional<LocalIdentity> identity = host_.Facade() ? host_.Facade()->GetIdentity() : std::nullopt;
      // The reconnect row says it already when the relay does not know the account (B216).
      if (identity && ShouldRenewRegistration(*identity, 0, host_.Parts().registrations->RegistrationBackendUrl()) &&
          !auto_renew && !recovery_.BannerVisible()) {
        UserFeedback::NeedsSetup(ViewText("chat.hint.registration_expires"));
      }
    }
  };
  ports.brief_key_needed = [this]() {
    if (!host_.Facade() || !host_.MessagingReady()) {
      return false;
    }
    const std::optional<LocalIdentity> identity = host_.Facade()->GetIdentity();
    return identity && identity->backend_llm_api_key.empty() && identity->backend_llm_guest_api_key.empty();
  };
  ports.mint_brief_key_network = [](const std::string& llm_base_url) -> Roe<SecretText> {
    auto minted = MintBackendGuestLlmKey(llm_base_url);
    if (!minted) {
      return minted.error();
    }
    return std::move(minted->llm_api_key);
  };
  ports.account_id = [this]() {
    const std::optional<LocalIdentity> identity = host_.Facade() ? host_.Facade()->GetIdentity() : std::nullopt;
    return identity ? identity->account_id : std::string();
  };
  ports.brief_key_persist = [this](const SecretText& key, const std::string& account_id) -> Roe<void> {
    if (!host_.Facade()) {
      return Error("Messaging is not ready");
    }
    // One modify of the guest key field only, into the account it was minted for; a key that came meanwhile (a
    // renewal brought a registered one, a 401 renewal stored a guest one) is kept.
    ConversationsFacade& facade = *host_.Facade();
    const BackendLlmKeyStore store{
        .get = [&facade]() { return facade.GetIdentity(); },
        .modify = [&facade](const std::function<bool(LocalIdentity&)>& change) -> Roe<void> {
          if (auto changed = facade.ModifyLocalIdentity(change); !changed) {
            return changed.error();
          }
          return {};
        },
    };
    if (auto stored = StoreBackendGuestKeyIfNone(store, key, account_id); !stored) {
      return stored.error();
    }
    return {};
  };
  ports.brief_key_done = [this](const BriefKeyMintEnd& end) { host_.UpkeepBriefKeyMintEnded(end); };
  ports.after_identity_changed = [this]() { host_.UpkeepIdentityChanged(); };
  ready_tasks_ = std::make_unique<MessagingReadyTasks>(std::move(ports), host_.UpkeepBriefKeyRun());
}

void MessagingUpkeep::RunWhenRegistrationIdle(std::function<void(std::function<void()> release)> run) {
  if (!run) {
    return;
  }
  if (!ready_tasks_) {
    run([]() {});
    return;
  }
  if (ready_tasks_->RenewInFlight()) {
    log().info << "registration waits for the automatic renewal in flight";
    UserFeedback::Note(ViewText("chat.reconnect.please_wait"));
  }
  ready_tasks_->HoldRenewal(std::move(run));
}

void MessagingUpkeep::OnRelaySignal(const RelayRegistrationSignal signal) {
  const bool call_live = host_.Facade() && host_.Facade()->AnySessionLive();
  switch (signal) {
    case RelayRegistrationSignal::NotRegistered: {
      const bool locked = !host_.MessagingReady();
      const bool auto_renew = host_.Store().Snapshot().profile_prefs.auto_renew_registration;
      const int64_t now_ms =
          std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
              .count();
      HandleNotRegisteredSignal(recovery_, locked, auto_renew, call_live, now_ms, MakeRecoveryHooks());
      break;
    }
    case RelayRegistrationSignal::PollOk: {
      const bool recovering = recovery_.CurrentState() != RegistrationRecovery::State::Ok;
      const RecoveryActions actions = recovery_.OnPollOk();
      send_fix_.OnPollOk(); // the update a failed message asked for got through: it is sent again
      if (recovering) {
        log().info << "registration recovery: the relay answers again";
        // The push binding sent at unlock went to a relay that did not know us: bind again, or the phone is not
        // woken for messages and calls until the next start.
        SyncPushDevices();
      }
      ApplyRecovery(actions);
      break;
    }
  }
}

void MessagingUpkeep::OnRecoveryRenewal(const RenewResult& result, const bool auto_renew) {
  if (recovery_.CurrentState() == RegistrationRecovery::State::Ok) {
    // The routine renewal after unlock (also a backend switch, #602): not the recovery's, but it is an attempt.
    if (result.registration) {
      recovery_.OnRoutineRenewed(SteadyNowMs());
    }
    return;
  }
  RenewalOutcome outcome = RenewalOutcome::NothingDue;
  const char* result_name = "nothing_due";
  if (result.error) {
    const bool refused = IsRegistrationRefused(*result.error);
    outcome = refused ? RenewalOutcome::Refused : RenewalOutcome::Transient;
    result_name = refused ? "refused" : "transient";
  } else if (result.registration) {
    outcome = RenewalOutcome::Renewed;
    result_name = "ok";
  }
  log().info << "registration recovery: renewal result=" << result_name;
  switch (outcome) { // the metric takes words fixed at compile time only
    case RenewalOutcome::Renewed:
      logging::MetricsLine("registration.reregister").Add("result", "ok").Emit();
      break;
    case RenewalOutcome::Refused:
      logging::MetricsLine("registration.reregister").Add("result", "refused").Emit();
      break;
    case RenewalOutcome::Transient:
      logging::MetricsLine("registration.reregister").Add("result", "transient").Emit();
      break;
    case RenewalOutcome::NothingDue:
      break;
  }
  if (outcome == RenewalOutcome::Renewed && host_.Facade()) {
    host_.Parts()
        .account->PublishAccountLockerSoon(); // as Me → Profile's register does: the locker keeps the relay binding
  }
  ApplyRecovery(recovery_.OnRenewal(outcome, auto_renew, host_.Facade() && host_.Facade()->AnySessionLive()));
}

RecoveryHooks MessagingUpkeep::MakeRecoveryHooks() {
  RecoveryHooks hooks;
  hooks.needs_user = [this]() {
    log().info << "registration recovery: needs the user";
    logging::MetricsLine("registration.reregister").Add("result", "needs_user").Emit();
  };
  hooks.sync_banner = [this](const bool visible) {
    if (shell_.show_reconnect_banner != visible) {
      shell_.show_reconnect_banner = visible;
      DataModelHost::Instance().Dirty("shell", "show_reconnect_banner");
    }
  };
  hooks.mark_expired = [this]() {
    if (!host_.Facade() || !ready_tasks_) {
      return false;
    }
    log().info << "registration recovery: the relay does not know this account; registering again";
    // What a 403 from the key rotation does too: the renewal then finds the registration due and registers.
    auto marked = host_.Facade()->ModifyLocalIdentity([](LocalIdentity& identity) {
      MarkRegistrationExpired(identity);
      return true;
    });
    if (!marked) {
      log().warning << "registration recovery: could not mark the registration expired: " << marked.error().message;
      return false;
    }
    return true;
  };
  hooks.run_renewal = [this]() { ready_tasks_->RenewRegistration(); };
  hooks.show_alert = [this]() {
    UserFeedback::Confirm(
        ViewText("chat.reconnect.alert_title"), ViewText("chat.reconnect.alert_body"),
        [this](const bool ok) {
          if (ok) {
            OnReconnectTapped();
          }
        },
        ViewText("chat.reconnect.alert_ok"));
  };
  hooks.toast_reconnected = [this]() { host_.UpkeepToast(ViewText("chat.reconnect.done")); };
  return hooks;
}

void MessagingUpkeep::ApplyRecovery(const RecoveryActions& actions) {
  ApplyRecoveryActions(actions, recovery_, MakeRecoveryHooks());
}

void MessagingUpkeep::OnReconnectTapped() {
  if (!recovery_.OnUserTap()) {
    return; // connected again meanwhile
  }
  log().info << "registration recovery: the user asked to reconnect";
  if (reconnect_account_) {
    reconnect_account_({});
  }
}

void MessagingUpkeep::ResetRecovery() {
  send_fix_.Reset(); // a failed message's pending resends go with the session
  recovery_.ResetSession();
  if (shell_.show_reconnect_banner) {
    shell_.show_reconnect_banner = false;
    DataModelHost::Instance().Dirty("shell", "show_reconnect_banner");
  }
}

void MessagingUpkeep::SyncPushDevices() {
  // Read here (UI thread): the binding run itself is off it. Default PIN: calls come by VoIP push (P020).
  IPushDeviceRegistrar::SetVoipPushWanted(host_.Store().Snapshot().profile_prefs.pin_is_default);
  if (ready_tasks_) {
    ready_tasks_->SyncPushDevices();
  }
}

void MessagingUpkeep::RetryBriefKeyMint() {
  if (ready_tasks_) {
    ready_tasks_->RetryBriefKeyMint();
  }
}

void MessagingUpkeep::MakeSendFixPorts() {
  SendFailureFix::Ports ports;
  ports.refresh_contact = [this](const std::string& contact_id, std::function<void(const ContactRefreshResult&)> done) {
    return host_.UpkeepRefreshContact(contact_id, std::move(done));
  };
  ports.resend = [this](const std::string& thread_id, const std::string& message_id) {
    host_.UpkeepResend(thread_id, message_id);
  };
  ports.update_my_card = [this](std::function<void(bool ok)> done) {
    if (!reconnect_account_) {
      done(false);
      return;
    }
    recovery_.OnUserTap(); // "Reconnected" is then said when the poll gets through, as for the row
    reconnect_account_(std::move(done));
  };
  ports.poll_ok_pending = [this]() { return recovery_.CurrentState() != RegistrationRecovery::State::Ok; };
  ports.now_ms = []() { return util::MonotonicNowMs(); };
  ports.progress = [](const std::string& text) { UserFeedback::Note(text); };
  ports.say = [this](const std::string& text) { host_.UpkeepToast(text); };
  send_fix_.SetPorts(std::move(ports));
}

void MessagingUpkeep::RenewRegistration() {
  if (ready_tasks_) {
    ready_tasks_->RenewRegistration();
  }
}

void MessagingUpkeep::MintBriefKey(const std::string& llm_base_url) {
  if (ready_tasks_) {
    ready_tasks_->MintBriefKey(llm_base_url);
  }
}

void MessagingUpkeep::OnMessagingTornDown() {
  if (ready_tasks_) {
    ready_tasks_->OnMessagingTornDown();
  }
}

void MessagingUpkeep::OnMessagingGone() {
  if (ready_tasks_) {
    ready_tasks_->OnMessagingTornDown(); // the teardown dropped work still queued: free its runs
  }
  ResetRecovery();
}

} // namespace pp::dude::present
