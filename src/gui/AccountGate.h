#pragma once

#include "core/people/ProfileIdentityView.h"
#include "common/Error.h"
#include "common/PbrCompat.h"

#include <ui/base/Types.h>
#include <ui/data/DataModelHandle.h>
#include <ui/dom/Event.h>

#include <functional>
#include <string>

namespace ui {
class Context;
} // namespace ui

namespace pbr {

/**
 * Whether this profile has an account (DEV/DESIGN-register-later.md § 1), read from the identity view only — never
 * from `onboarding_completed`.
 */
enum class AccountState {
  /** The vault is not open or the identity not read yet (`ready` false): nothing is decided, nothing is offered. */
  Unknown,
  /** `registered` is yes: everything as before. */
  Registered,
  /** `ready` and not registered: the "New account / I already have an account" card. */
  Unregistered,
};

AccountState AccountStateOf(const ProfileIdentityView& view);

/**
 * What the pages show for the account: "" (an account: the page as before), "card" (the choice card), "loading" (not
 * decided yet), "failed" (the device's storage is not ready: Retry). Pure.
 */
const char* AccountPageViewKey(AccountState state, bool storage_failed);

/** App-filled ports for AccountGate; clear via BindPorts({}). */
struct AccountGatePorts {
  /** The identity view (ready false while messaging is not ready). */
  std::function<ProfileIdentityView()> load_identity;
  /** The vault is open (its identity should then be readable). */
  std::function<bool()> vault_open;
  /** The unlock gate is still working (the vault being made or opened): not a failure yet. */
  std::function<bool()> unlock_in_progress;
  /** Mount the choice card as a sheet over the app; an empty body clears it. */
  std::function<void(const std::string& body)> mount_sheet;
  /** "New account": the name page; false when it refused to open (nothing shows, the card must not stay waiting). */
  std::function<bool()> start_new_account;
  /** Nothing here to lose: no thread (an empty one counts), no draft, no picture waiting, no contact. */
  std::function<bool()> profile_pristine;
  /** "Everything here will be cleared" — `on_continue` only when the person says Continue. */
  std::function<void(std::function<void()> on_continue)> confirm_wipe;
  /** The app's own "reset this device's data" (Application::ResetActiveProfile): it asks for the fork itself. */
  std::function<Roe<void>()> reset_profile;
  /** The reset failed: say so (the app stays as it was). */
  std::function<void(const Error& error)> reset_failed;
  /** "Retry" on "the device's storage is not ready". */
  std::function<void()> retry_storage;
  /** A new account registered: the mesh and the inbox start, the push devices bind. */
  std::function<void()> after_registered;
  /** Me → Profile (its QR code and Account ID). */
  std::function<void()> open_profile;
  /** Run on a later UI turn (after Me → Profile has opened); unset: at once. */
  std::function<void(std::function<void()>)> run_soon;
  /**
   * Run on the UI thread once the next frame has been drawn (the posted UI tasks all run before a frame, so a plain
   * post would not let a state just set show first). Unset: at once.
   */
  std::function<void(std::function<void()>)> run_after_frame;
  /** The state changed (the Chats page's "save your recovery phrase" card follows "registered"). */
  std::function<void(AccountState state)> on_state_changed;
};

/**
 * The one place that decides whether something that needs an account may run (DEV/DESIGN-register-later.md § 2), and
 * the "New account / I already have an account" card the pages and every such entry share.
 *
 * - RequireAccount(action): registered → `action` now; unknown → kept until the state is known; not registered → the
 *   card opens as a sheet and `action` waits (the only one: a newer one replaces it). Closing the card drops it.
 * - "New account" (OnNewAccount) and "I already have an account" (OnHaveAccount) refuse a registered (or unknown)
 *   identity in code, whatever the pages show.
 * - A new account registered (OnRegistered): the network starts (after_registered), Me → Profile opens, then the
 *   waiting action runs over it.
 * - "I already have an account": confirmed unless nothing is here to lose, then the in-memory "restore asked" flag and
 *   the app's reset; the unlock gate then shows the restore-only fork (RestoreRequested). The flag is cleared when the
 *   reset fails, when the restore or link succeeds, and when the person goes Back. The reset blocks for a few seconds, so
 *   the card / sheet shows a busy state first (Busy) and the reset runs after that frame is drawn; while busy, the
 *   buttons do nothing.
 */
class AccountGate {
public:
  AccountGate() = default;
  static AccountGate* Installed();
  static void Install(AccountGate* gate);

  void BindPorts(AccountGatePorts ports);
  bool RegisterModel(ui::Context* context);

  AccountState State() const { return state_; }
  bool StorageFailed() const { return storage_failed_; }
  /** The pages' view key now (AccountPageViewKey). */
  std::string PageView() const { return page_view_.c_str(); }

  /**
   * Reads the identity again (after an unlock, a registration, a restore, a reset): the pages follow; a waiting action
   * runs once registered, or brings up the card once known to be unregistered.
   */
  void Refresh();
  /** The vault could not be made or opened (the silent first-run completion failed); cleared by a known state. */
  void SetStorageFailed(bool failed);

  void RequireAccount(std::function<void()> action);
  /**
   * Me → Profile's "Set up account": the card when not registered (nothing waits: registering again is not a thing to
   * replay); true when it handled the tap (card shown, or nothing decided yet).
   */
  bool OfferCardIfNoAccount();
  bool SheetShown() const { return sheet_shown_; }
  bool HasPendingAction() const { return static_cast<bool>(pending_); }
  /** The card closed (its close button, the scrim, the name page's Back): the waiting action goes. */
  void CloseCard();
  /** The system Back / Escape: closes the card when it is up (true), else nothing (false). */
  bool DismissCardIfShown();

  /**
   * "New account": false (refused) unless not registered, or when the name page would not open (then the card closes
   * and the waiting action goes: nothing stale fires at a later registration). The waiting action otherwise stays for
   * after the registration.
   */
  bool OnNewAccount();
  /** "I already have an account": false (refused) unless not registered. */
  bool OnHaveAccount();
  /** "Retry" on the storage line. */
  void OnRetry();
  /** The name page registered the account. */
  void OnRegistered();

  bool RestoreRequested() const { return restore_requested_; }
  void ClearRestoreRequest() { restore_requested_ = false; }
  /** The reset for a restore is about to run (or running): the card shows "Getting ready…" and ignores taps. */
  bool Busy() const { return busy_; }

private:
  static void NewCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);
  static void HaveCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);
  static void RetryCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);
  static void CloseCallback(ui::DataModelHandle model, ui::Event& ev, const ui::VariantList& args);

  void ShowSheet(bool shown);
  /** Keeps `action` as the one waiting; the one it replaces is destroyed here, after the state is consistent. */
  void SetPending(std::function<void()> action);
  void ApplyView();
  /** "I already have an account" confirmed (or nothing to confirm): the flag, then the reset. */
  void StartRestore();
  /** Shows the busy state, then runs StartRestore after the next frame; the busy state ends with it. */
  void BeginRestore();

  AccountGatePorts ports_;
  AccountState state_ = AccountState::Unknown;
  bool storage_failed_ = false;
  bool sheet_shown_ = false;
  bool restore_requested_ = false;
  bool busy_ = false;
  std::function<void()> pending_;
  ui::String page_view_ = "loading";
};

/**
 * RequireAccount on the installed gate. No gate installed (tests of other pages, tools): `action` runs, as before
 * there was one.
 */
void RequireAccount(std::function<void()> action);

/**
 * The guard an entry puts first: true → go on now (registered, or no gate installed); false → `again` (the same entry
 * once more) waits behind the card, or until the state is known, and the entry returns without doing anything else
 * (in particular before a camera opens).
 */
bool AccountAllows(std::function<void()> again);

/** True when there is no gate installed, or the identity is known to be registered (what an own-profile edit needs). */
bool AccountRegistered();

/** True only when the identity is known to be not registered (an entry that must not wait while nothing is known). */
bool AccountKnownMissing();

} // namespace pbr
