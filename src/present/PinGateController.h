#pragma once

#include "view/ShellTypes.h"
#include "view/pin/PhraseCells.h"
#include "view/pin/PinGateActionPorts.h"
#include "view/shell/ShellPinGatePorts.h"
#include "present/PinPromptPorts.h"
#include "present/UnlockGateCompletePorts.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** Which fork the gate shows when it has no vault (DEV/DESIGN-register-later.md § 1, § 4). */
enum class IdentityForkMode {
  /** Account files left but no vault: all three choices, each after the old data is cleared. */
  Leftover,
  /** "I already have an account" asked for it: the recovery phrase, linking, Back. */
  RestoreOnly,
};

/** What the gate needs to pick the number pad (DEV/PLAN-pin-gate-redesign.md B). Clear via BindKeypad({}). */
struct PinGateKeypadPorts {
  /** Phones (iOS / Android): the app's number pad. Unset or false (desktop): always the field. */
  std::function<bool()> keypad_available;
  /** This profile's `pin_digits`: nullopt unknown, 0 a text PIN, 4–8 a digit PIN. */
  std::function<std::optional<int>()> pin_digits;
  /**
   * Face / fingerprint unlock on (at-rest A014): `face`, `touch` or `fingerprint` (the device's sensor); "" (or
   * unset) when off or not supported — the unlock door then has no face / fingerprint key.
   */
  std::function<std::string()> biometric_kind;
};

/**
 * Shell PIN overlay — presentation only.
 * Policy / queue live in ProfileUnlockGate; Application binds UI ports from this controller.
 * Owns local PinGateState and pushes apply-only copies into ShellHost.
 */
class PinGateController {
public:
  PinGateController() = default;

  /**
   * A choice page (the identity fork, "set a PIN?") ignores a choice this long after it appeared: the tap that brought
   * it up (the reset's confirm, the fork's own button) can be delivered twice — a trackpad's touch and the mouse click
   * made from it — and the second copy must not pick the button drawn under it on the new page.
   */
  static constexpr std::chrono::milliseconds kChoiceTapGuard{600};
  void SetClockForTest(std::function<std::chrono::steady_clock::time_point()> now) { now_ = std::move(now); }
  /** The clock of the link code's 15 minutes: util::MonotonicNowMs, the core's own (it counts the device's sleep). */
  void SetLinkClockForTest(std::function<int64_t()> now_ms) { link_now_ms_ = std::move(now_ms); }

  void BindGateComplete(UnlockGateCompletePorts ports);
  /** Shell PIN chrome. Clear via BindShellPinGate({}). */
  void BindShellPinGate(ShellPinGatePorts ports);
  void BindKeypad(PinGateKeypadPorts ports);

  /**
   * The unlock gate asks for the fork (no vault; ProfileUnlockUiPorts::show_identity_fork). DEV/DESIGN-register-later.md:
   * the user asked to restore → the restore-only fork; else a profile with no account files → no page, the gate is
   * completed with the app's default PIN (AutoCompleteWithDefaultPin) and the app opens on the AI home; else (old data
   * that cannot be opened) → the old-data fork.
   */
  void OnIdentityForkRequested(bool restore_requested, bool profile_has_account_files);
  /**
   * No page: the gate's own default-PIN completion (its `showing_` is released by its Finish). A failure shows no PIN
   * page: on_auto_complete_failed, and RetryAutoComplete tries again.
   */
  void AutoCompleteWithDefaultPin();
  /** The silent completion failed and is still waiting: try it again (the app's "Retry"). False: nothing to retry. */
  bool RetryAutoComplete();
  bool AutoCompleteFailed() const { return auto_complete_failed_; }
  /** Ports filled onto ProfileUnlockPorts::ui by Application. */
  void ShowIdentityFork(IdentityForkMode mode = IdentityForkMode::Leftover);
  void ShowChooser();
  void ShowUnlock();
  void Dismiss();
  void SetUnlockInProgressUi(bool in_progress);
  /** The gate did not start the submitted PIN (another unlock was running): the pad is usable again. */
  void OnSubmitDeclined();
  void ShowError(const std::string& message);
  /** A call is waiting for the unlock (or no longer is): the unlock screen's words follow. */
  void RefreshCallHint();
  /**
   * PIN grace window: a call waits for the locked phone's unlock (true) — "Unlock your phone to connect the call"
   * and an "Enter PIN instead" button instead of the PIN box — or no longer does (false): the unlock screen as usual.
   */
  void SetWaitingDeviceUnlock(bool waiting);
  /** Face / fingerprint unlock was lost (at-rest A014): the door's key goes, `hint` shows on it. */
  void ShowBiometricReset(const std::string& hint);

  /**
   * Settings asks for the PIN once (B2): `check` runs on what is typed; ok → the gate closes, then `on_ok`. Cancel
   * closes it without `on_ok`.
   */
  void ShowVerify(PinVerifyPurpose purpose, PinGateCheck check, std::function<void()> on_ok);
  /**
   * Settings changes the PIN (B2): the current PIN (`check_old`), the new one, again, then `change`. A known
   * `current_pin` (the app default PIN, public anyway) skips the first step.
   */
  void ShowChange(PinGateCheck check_old, PinGateChange change, std::optional<SecretText> current_pin = std::nullopt);

  void OnSubmit();
  /** Number pad: a digit 0–9 (a full PIN submits itself), backspace, and a new PIN's "OK". */
  void OnKey(int digit);
  void OnBackspace();
  void OnKeypadOk();
  /** The pad → the field ("Use the keyboard"), and back ("Use the number pad"). */
  void OnUseText();
  void OnUseKeypad();
  /** The face / fingerprint key (pad) or link (field) on the unlock door: the system prompt again. */
  void OnBiometric();
  /** "Enter PIN" on a biometric-first unlock door: the pad / field come up. */
  void OnUsePin();
  /** Create / chooser / identity-fork / link-paste may cancel. Unlock ignores cancel. */
  void OnCancel();
  void OnSetPin();
  void OnUseDefaultPin();
  void OnIdentityNew();
  void OnIdentityLink();
  /** "Restore with my recovery phrase": the link flow's PIN steps, then the phrase instead of a transfer code. */
  void OnIdentityPhrase();
  /** Back on the restore-only fork (and its Escape / system back): the restore is dropped, the app opens. */
  void OnIdentityBack();
  /** Continue on the old-data fork's confirmation: the profile is reset, then the choice made goes on. */
  void OnForkConfirm();
  /** The phrase page: pick a saved copy of the account (M023) to restore from too. */
  void OnUseSavedCopy();
  /**
   * The link page's "Scan" (M027): the gate steps aside for the camera; what it reads is the main device's reply,
   * imported at once (as a paste and Continue). Nothing read: the gate comes back as it was.
   */
  void OnScanReply();
  /**
   * The recovery-phrase page's 24 cells (0-based `index`): `value` is what cell `index` says now; Enter and Backspace went
   * down in it; focus left it; the Paste button brought `clipboard`. A word is never logged.
   */
  void OnPhraseCellInput(int index, const std::string& value);
  void OnPhraseCellEnter(int index);
  void OnPhraseCellBackspace(int index);
  void OnPhraseCellBlur(int index);
  /** Focus came to cell `index` (by a tap, a key or the page itself): where the Paste button's words start. */
  void OnPhraseCellFocus(int index);
  /**
   * `index` >= 0: a paste (Cmd/Ctrl+V, the system's menu) into that cell, its words filling from there. -1: the Paste
   * button, from the cell used last (the first when none). A paste that fills cells remembers the text, so that a
   * restore that goes through takes it off the clipboard again (the shell's port decides whether it still holds it).
   */
  void OnPhrasePaste(const std::string& clipboard, int index = -1);
  /** The link page's "Next": from the code to the reply screen (the camera opens at once where it is the first choice). */
  void OnLinkNext();
  void OnLinkToggleText();
  /** "Make a new one" after the code ran out: a fresh offer, the first screen. */
  void OnLinkMakeNew();
  /** A tap on the code: the full-screen code. */
  void OnOpenQr();
  /** The scan page's late hint "Back": the camera closes, the first screen shows (or the expiry, when it is due). */
  void OnScanHintBack();
  /**
   * Once per frame: the code's 15 minutes (an expiry shows on either screen, closes the full-screen code and the camera;
   * a reply already scanned and being linked is not interrupted) and the camera's 30 seconds without a code.
   */
  void Tick();
  void OnForgotToggle();
  /** "Enter PIN instead" on the waiting screen. */
  void OnUsePinInstead();
  void DirtyPinFields();

private:
  void ShowCreate();
  void ShowLinkPageWithDefaultPin();
  void ShowLinkPaste();
  /** The link page's offer (M027): a fresh one-time key's QR code, text and digits; an error line when none came. */
  void ShowLinkOffer();
  /** Leaving the link page: its one-time key goes (the hub wipes it). */
  void ForgetLinkOffer();
  void PullBoundPinFields();
  bool LinkPageActive() const { return pin_state_.active && pin_state_.link_paste_mode && !phrase_flow_; }
  /** The offer is older than its window and no link is being completed: shows the expiry; true when it did. */
  bool ExpireIfDue();
  /** The full-screen code is closed by the gate (expiry, leaving the page). */
  void CloseQrFull();
  void ExpireLinkOffer();
  /** The offer's 4 digits go on / off the line under the camera's viewfinder. */
  void SetScanDigits(bool on);
  bool OnPhrasePage() const { return pin_state_.active && pin_state_.link_paste_mode && phrase_flow_; }
  /** The cells' words and marks into the state, then the shell takes it; `scroll`: a cell to bring into view (-1 none). */
  void PushPhraseCells(int focus, int scroll = -1);
  /** The phrase page is left (or a fresh one comes up): every cell is emptied. */
  void LeavePhrasePage();
  void ApplyPinGate();
  void Remount();
  std::string UnlockMessage() const;
  bool KeypadAvailable() const;
  std::optional<int> KnownDigits() const;
  /** The fields of a known-PIN step (unlock, verify, change's first): the pad when the PIN is known to be digits. */
  void SetupKnownPinEntry();
  /** The fields of a new-PIN step (create, change's second): the pad on phones. */
  void SetupNewPinEntry();
  /** The message of a new-PIN step in the current input mode. */
  std::string NewPinMessage() const;
  /** create, or change past its first step. */
  bool InNewPinStep() const;
  /** The dots and the OK key, from what is typed. */
  void RefreshKeypad();
  /** A known PIN is complete (pad full, or Continue): unlock / check it. */
  void SubmitKnownPin(const std::string& pin);
  /** A new PIN and its repeat are in: compare, then create / change. */
  void SubmitNewPin(const std::string& pin, const std::string& confirm);
  /** A verify / change check came back. */
  void OnCheckDone(uint64_t request, Roe<void> result, std::function<void()> then);
  /** Drops a verify / change in progress (its late result does nothing). */
  void ResetSettingsFlows();

  UnlockGateCompletePorts gate_complete_;
  ShellPinGatePorts shell_pin_gate_;
  PinGateKeypadPorts keypad_ports_;
  PinGateState pin_state_;
  /** When the choice page now showing appeared (kChoiceTapGuard). */
  std::chrono::steady_clock::time_point choice_shown_at_{};
  std::function<std::chrono::steady_clock::time_point()> now_;
  std::chrono::steady_clock::time_point Now() const { return now_ ? now_() : std::chrono::steady_clock::now(); }
  /** A choice page just appeared: its buttons wait out kChoiceTapGuard. */
  void NoteChoiceShown() { choice_shown_at_ = Now(); }
  /** The choice came within kChoiceTapGuard of its page appearing: the tap that brought the page, again. */
  bool ChoiceTooSoon() const;
  /** The app's default PIN seals the new vault (the same completion for "Just continue" and a new account). */
  void CompleteWithDefaultPin();
  /** The old-data fork's choice waiting for its confirmation. */
  enum class ForkChoice { None, New, Link, Phrase };
  /** A choice on the fork: the old-data fork asks first (ForkChoice kept); the others go on at once. */
  void ChooseOnFork(ForkChoice choice);
  /** The choice, its old data cleared (or none to clear). */
  void GoOnWithChoice(ForkChoice choice);
  ForkChoice pending_fork_choice_ = ForkChoice::None;
  IdentityForkMode fork_mode_ = IdentityForkMode::Leftover;
  /** The silent first-run completion is under way (no page): an error is not shown on a PIN page. */
  bool auto_completing_ = false;
  bool auto_complete_failed_ = false;
  bool link_flow_ = false;
  /** The camera is reading the main device's reply: the gate is out of the way (ApplyPinGate shows none). */
  bool scanning_ = false;
  /** The full-screen code is up: the gate is out of the way (ApplyPinGate shows none). */
  bool qr_full_open_ = false;
  /** When the offer on the page was made (LinkNowMs: the 15 minutes) / when the camera opened (the 30 seconds). */
  int64_t offer_at_ms_ = 0;
  std::function<int64_t()> link_now_ms_;
  int64_t LinkNowMs() const;
  std::chrono::steady_clock::time_point scan_started_{};
  bool late_hint_shown_ = false;
  /** A reply was scanned or pasted and the link is being completed: the expiry does not interrupt it. */
  bool link_completing_ = false;
  /** Within the link flow: the paste page takes a recovery phrase (M023), not a transfer code. */
  bool phrase_flow_ = false;
  PhraseCells phrase_cells_;
  /** The cell last focused or typed in: where the Paste button's words start. */
  int phrase_last_cell_ = 0;
  /** What the Paste button put in the cells (a secret: wiped on leaving), and whether Continue sent the phrase on. */
  std::string pasted_text_;
  bool phrase_restore_sent_ = false;
  /** The saved copy picked on the phrase page (exported locker file's text); empty: none. */
  std::string saved_copy_;
  bool pending_link_default_pin_ = false;
  std::string pending_link_pin_;
  /** A new PIN on the pad: 0 = its first entry (`pin`), 1 = the repeat (`pin_confirm`). */
  int new_pin_step_ = 0;
  /** Change: 0 = the current PIN, 1 = the new one. */
  int change_step_ = 0;
  SecretText change_old_pin_;
  PinVerifyPurpose verify_purpose_ = PinVerifyPurpose::LinkDevice;
  PinGateCheck verify_check_;
  std::function<void()> verify_on_ok_;
  PinGateCheck change_check_old_;
  PinGateChange change_submit_;
  /** Bumped on every verify / change check and on cancel: a late result only acts if it is still the current one. */
  uint64_t request_ = 0;
};

/**
 * Every shell action of the gate wired to `controller` (Application binds the result to ShellHost). One place, so a
 * button whose port nobody filled -- the link page's Scan did nothing for that reason -- fails a test instead of a device.
 */
PinGateActionPorts MakePinGateActionPorts(PinGateController& controller);

/** The link page's pasted `text` holds the main device's reply code (PinGateActionPorts::holds_link_reply). */
bool HoldsLinkReply(const std::string& text);

} // namespace pp::dude::present
