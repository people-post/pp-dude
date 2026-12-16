#include "present/AccountGate.h"

#include "common/Logger.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

AccountGate* g_installed = nullptr;

logging::Logger& GateLog() {
  static logging::Logger log = logging::getLogger("Gui.AccountGate");
  return log;
}

const char* StateName(const AccountState state) {
  switch (state) {
    case AccountState::Registered:
      return "registered";
    case AccountState::Unregistered:
      return "unregistered";
    case AccountState::Unknown:
      break;
  }
  return "unknown";
}

} // namespace

AccountState AccountStateOf(const ProfileIdentityView& view) {
  if (!view.ready) {
    return AccountState::Unknown;
  }
  return view.registered == "yes" ? AccountState::Registered : AccountState::Unregistered;
}

const char* AccountPageViewKey(const AccountState state, const bool storage_failed) {
  switch (state) {
    case AccountState::Registered:
      return "";
    case AccountState::Unregistered:
      return "card";
    case AccountState::Unknown:
      break;
  }
  return storage_failed ? "failed" : "loading";
}

AccountGate* AccountGate::Installed() {
  return g_installed;
}

AccountGate::AccountGate()
    : model_(AccountActions{
          .new_account = [this]() { OnNewAccount(); },
          .have_account = [this]() { OnHaveAccount(); },
          .retry = [this]() { OnRetry(); },
          .close = [this]() { CloseCard(); },
      }) {}

void AccountGate::Install(AccountGate* gate) {
  g_installed = gate;
}

void AccountGate::BindPorts(AccountGatePorts ports) {
  ports_ = std::move(ports);
  model_.BindMount(ports_.mount_sheet);
}

bool AccountGate::RegisterModel(ui::Context* context) {
  return model_.RegisterModel(context);
}

void AccountGate::ApplyView() {
  model_.SetPageView(AccountPageViewKey(state_, storage_failed_));
}

void AccountGate::Refresh() {
  const ProfileIdentityView view = ports_.load_identity ? ports_.load_identity() : ProfileIdentityView{};
  const AccountState state = AccountStateOf(view);
  if (state != AccountState::Unknown) {
    storage_failed_ = false;
  } else if (ports_.vault_open && ports_.vault_open() && !(ports_.unlock_in_progress && ports_.unlock_in_progress())) {
    // The vault is open and nothing is still starting, yet the identity cannot be read: not an endless spinner.
    storage_failed_ = true;
  }
  const bool changed = state != state_;
  if (changed) {
    GateLog().info << "Account state: " << StateName(state);
  }
  state_ = state;
  ApplyView();
  if (changed && ports_.on_state_changed) {
    ports_.on_state_changed(state_);
  }
  if (state_ == AccountState::Registered) {
    model_.ShowSheet(false);
    if (std::function<void()> action = std::exchange(pending_, nullptr)) {
      action(); // asked for before the state was known (a link at a cold start)
    }
    return;
  }
  if (state_ == AccountState::Unregistered && pending_ && !model_.sheet_shown()) {
    model_.ShowSheet(true); // asked for while the vault was still being made
  }
}

void AccountGate::SetStorageFailed(const bool failed) {
  if (failed && state_ != AccountState::Unknown) {
    return;
  }
  storage_failed_ = failed;
  ApplyView();
}

void AccountGate::RequireAccount(std::function<void()> action) {
  switch (state_) {
    case AccountState::Registered:
      if (action) {
        action();
      }
      return;
    case AccountState::Unknown:
      SetPending(std::move(action)); // decided once the identity is read
      return;
    case AccountState::Unregistered:
      SetPending(std::move(action));
      model_.ShowSheet(true);
      return;
  }
}

bool AccountGate::OfferCardIfNoAccount() {
  switch (state_) {
    case AccountState::Registered:
      return false;
    case AccountState::Unknown:
      return true;
    case AccountState::Unregistered:
      SetPending(nullptr);
      model_.ShowSheet(true);
      return true;
  }
  return false;
}

void AccountGate::CloseCard() {
  if (model_.busy()) {
    return; // the reset is under way: the card stays until it is done
  }
  const std::function<void()> dropped = std::exchange(pending_, nullptr); // destroyed at the end of this call
  model_.ShowSheet(false);
}

bool AccountGate::DismissCardIfShown() {
  if (!model_.sheet_shown()) {
    return false;
  }
  CloseCard();
  return true;
}

void AccountGate::SetPending(std::function<void()> action) {
  const std::function<void()> replaced = std::exchange(pending_, std::move(action)); // the old one ends here
}

bool AccountGate::OnNewAccount() {
  if (model_.busy()) {
    return false;
  }
  if (state_ != AccountState::Unregistered) {
    GateLog().warning << "New account refused: " << StateName(state_);
    return false;
  }
  model_.ShowSheet(false); // the waiting action stays: it runs after the registration
  if (ports_.start_new_account && !ports_.start_new_account()) {
    GateLog().warning << "The name page did not open: the waiting action is dropped";
    CloseCard();
    Refresh(); // the state may have moved meanwhile (registered, locked): the pages follow
    return false;
  }
  return true;
}

bool AccountGate::OnHaveAccount() {
  if (model_.busy()) {
    return false; // a second tap while the first one's reset is under way
  }
  if (state_ != AccountState::Unregistered) {
    GateLog().warning << "Restore refused: " << StateName(state_);
    return false;
  }
  CloseCard(); // this device is reset: nothing of it waits
  const bool pristine = ports_.profile_pristine && ports_.profile_pristine();
  if (pristine || !ports_.confirm_wipe) {
    BeginRestore();
    return true;
  }
  ports_.confirm_wipe([this]() { BeginRestore(); });
  return true;
}

void AccountGate::BeginRestore() {
  if (state_ != AccountState::Unregistered || model_.busy()) {
    return; // registered meanwhile (another path): nothing is wiped
  }
  model_.SetBusy(true);
  model_.ShowSheet(true); // "Getting ready…" at once, over whatever page the card came from
  auto reset = [this]() {
    StartRestore();
    model_.SetBusy(false);
    model_.ShowSheet(false);
  };
  if (ports_.run_after_frame) {
    ports_.run_after_frame(std::move(reset)); // the busy state is drawn before the reset blocks
  } else {
    reset();
  }
}

void AccountGate::StartRestore() {
  if (state_ != AccountState::Unregistered) {
    return; // registered meanwhile (another path): nothing is wiped
  }
  GateLog().info << "I already have an account: resetting this device's data";
  restore_requested_ = true;
  if (!ports_.reset_profile) {
    restore_requested_ = false;
    return;
  }
  if (auto reset = ports_.reset_profile(); !reset) {
    restore_requested_ = false;
    GateLog().warning << "Reset for a restore failed" << " (category " << reset.error().category << ", code "
                      << reset.error().code << ")";
    if (ports_.reset_failed) {
      ports_.reset_failed(reset.error());
    }
  }
}

void AccountGate::OnRetry() {
  if (state_ != AccountState::Unknown || !storage_failed_) {
    return;
  }
  storage_failed_ = false;
  ApplyView();
  if (ports_.retry_storage) {
    ports_.retry_storage();
  }
}

void AccountGate::OnRegistered() {
  std::function<void()> action = std::exchange(pending_, nullptr);
  if (ports_.after_registered) {
    ports_.after_registered();
  }
  Refresh();
  if (ports_.open_profile) {
    ports_.open_profile();
  }
  if (!action) {
    return;
  }
  // Over the profile page (it opens on a later turn when the Me tab was not showing): closing what the action brings
  // up leaves the person there.
  if (ports_.run_soon) {
    ports_.run_soon(std::move(action));
  } else {
    action();
  }
}

bool AccountAllows(std::function<void()> again) {
  AccountGate* gate = AccountGate::Installed();
  if (gate == nullptr || gate->State() == AccountState::Registered) {
    return true;
  }
  gate->RequireAccount(std::move(again));
  return false;
}

bool AccountRegistered() {
  const AccountGate* gate = AccountGate::Installed();
  return gate == nullptr || gate->State() == AccountState::Registered;
}

bool AccountKnownMissing() {
  const AccountGate* gate = AccountGate::Installed();
  return gate != nullptr && gate->State() == AccountState::Unregistered;
}

void RequireAccount(std::function<void()> action) {
  if (AccountGate* gate = AccountGate::Installed()) {
    gate->RequireAccount(std::move(action));
    return;
  }
  if (action) {
    action();
  }
}

} // namespace pp::dude::present
