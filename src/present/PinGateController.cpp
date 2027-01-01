#include "present/PinGateController.h"
#include "present/ErrorText.h"
#include "view/ViewSystem.h"

#include "core/crypto/LinkHandshake.h"
#include "core/crypto/PinDefaults.h"
#include "core/crypto/PinRules.h"
#include "core/crypto/ProfileUnlockGate.h"
#include "platform/CallSystemUi.h"
#include "platform/PendingNotificationTap.h"
#include "view/UserFeedback.h"

#include "common/Logger.h"
#include "common/Utilities.h"

#include <algorithm>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {
/** The camera has been open this long without a code: the page offers the way back. */
constexpr std::chrono::seconds kScanLateHint{30};
/** Part of the core's text when 24 recovery words fail their checksum (RecoveryPhrase.cpp). */
constexpr const char* kCoreChecksumFailure = "does not check out";
logging::Logger& GateLog() {
  static logging::Logger log = logging::getLogger("Gui.PinGate");
  return log;
}
} // namespace

bool HoldsLinkReply(const std::string& text) {
  return FindLinkPayload(kLinkReplyTextPrefix, text).has_value();
}

PinGateActionPorts MakePinGateActionPorts(PinGateController& controller) {
  PinGateController* gate = &controller;
  PinGateActionPorts ports;
  ports.on_submit = [gate]() { gate->OnSubmit(); };
  ports.on_cancel = [gate]() { gate->OnCancel(); };
  ports.on_set_pin = [gate]() { gate->OnSetPin(); };
  ports.on_use_default = [gate]() { gate->OnUseDefaultPin(); };
  ports.on_identity_new = [gate]() { gate->OnIdentityNew(); };
  ports.on_identity_link = [gate]() { gate->OnIdentityLink(); };
  ports.on_identity_phrase = [gate]() { gate->OnIdentityPhrase(); };
  ports.on_identity_back = [gate]() { gate->OnIdentityBack(); };
  ports.on_fork_confirm = [gate]() { gate->OnForkConfirm(); };
  ports.on_use_saved_copy = [gate]() { gate->OnUseSavedCopy(); };
  ports.on_scan_reply = [gate]() { gate->OnScanReply(); };
  ports.holds_link_reply = HoldsLinkReply;
  ports.on_phrase_cell_input = [gate](const int index, const std::string& value) {
    gate->OnPhraseCellInput(index, value);
  };
  ports.on_phrase_cell_enter = [gate](const int index) { gate->OnPhraseCellEnter(index); };
  ports.on_phrase_cell_backspace = [gate](const int index) { gate->OnPhraseCellBackspace(index); };
  ports.on_phrase_cell_blur = [gate](const int index) { gate->OnPhraseCellBlur(index); };
  ports.on_phrase_cell_focus = [gate](const int index) { gate->OnPhraseCellFocus(index); };
  ports.on_phrase_paste = [gate](const int index, const std::string& clipboard) {
    gate->OnPhrasePaste(clipboard, index);
  };
  ports.on_link_next = [gate]() { gate->OnLinkNext(); };
  ports.on_link_toggle_text = [gate]() { gate->OnLinkToggleText(); };
  ports.on_link_make_new = [gate]() { gate->OnLinkMakeNew(); };
  ports.on_open_qr = [gate]() { gate->OnOpenQr(); };
  ports.on_forgot_toggle = [gate]() { gate->OnForgotToggle(); };
  ports.on_use_pin_instead = [gate]() { gate->OnUsePinInstead(); };
  ports.on_key = [gate](const int digit) { gate->OnKey(digit); };
  ports.on_backspace = [gate]() { gate->OnBackspace(); };
  ports.on_keypad_ok = [gate]() { gate->OnKeypadOk(); };
  ports.on_use_text = [gate]() { gate->OnUseText(); };
  ports.on_use_keypad = [gate]() { gate->OnUseKeypad(); };
  ports.on_biometric = [gate]() { gate->OnBiometric(); };
  ports.on_use_pin = [gate]() { gate->OnUsePin(); };
  return ports;
}

int64_t PinGateController::LinkNowMs() const {
  return link_now_ms_ ? link_now_ms_() : util::MonotonicNowMs();
}

void PinGateController::BindGateComplete(UnlockGateCompletePorts ports) {
  gate_complete_ = std::move(ports);
}

void PinGateController::BindShellPinGate(ShellPinGatePorts ports) {
  shell_pin_gate_ = std::move(ports);
}

void PinGateController::BindKeypad(PinGateKeypadPorts ports) {
  keypad_ports_ = std::move(ports);
}

void PinGateController::PullBoundPinFields() {
  if (!shell_pin_gate_.pin_gate_snapshot) {
    return;
  }
  const PinGateState snap = shell_pin_gate_.pin_gate_snapshot();
  pin_state_.pin = snap.pin;
  pin_state_.pin_confirm = snap.pin_confirm;
  pin_state_.link_payload = snap.link_payload;
  pin_state_.link_payload_full = snap.link_payload_full;
  pin_state_.payload_hidden = snap.payload_hidden;
}

void PinGateController::PushPhraseCells(const int focus, const int scroll) {
  pin_state_.phrase_cells.resize(kPhraseCellCount);
  for (int i = 0; i < kPhraseCellCount; ++i) {
    PhraseCellView& view = pin_state_.phrase_cells[static_cast<size_t>(i)];
    view.n = i + 1;
    view.text = phrase_cells_.Text(i).c_str();
    view.bad = phrase_cells_.IsBad(i);
  }
  pin_state_.phrase_focus = focus;
  pin_state_.phrase_scroll = scroll;
  ApplyPinGate();
  DirtyPinFields();
  pin_state_.phrase_focus = -1; // one-shot: the shell has taken it
  pin_state_.phrase_scroll = -1;
}

void PinGateController::LeavePhrasePage() {
  phrase_flow_ = false;
  phrase_last_cell_ = 0;
  phrase_restore_sent_ = false;
  std::fill(pasted_text_.begin(), pasted_text_.end(), '\0'); // the words are secrets
  pasted_text_.clear();
  phrase_cells_.Clear();
  pin_state_.phrase_cells.clear();
}

void PinGateController::OnPhraseCellInput(const int index, const std::string& value) {
  if (!OnPhrasePage()) {
    return;
  }
  phrase_last_cell_ = index;
  const bool had_bad = phrase_cells_.IsBad(index);
  const PhraseCells::Result result = phrase_cells_.OnInput(index, value);
  if (result.focus < 0 && phrase_cells_.Text(index) == value && phrase_cells_.IsBad(index) == had_bad) {
    // An ordinary keystroke: the field already says what the model says. Nothing is pushed back into it (that would
    // disturb the caret and an input method's composition).
    PhraseCellView& view = pin_state_.phrase_cells[static_cast<size_t>(index)];
    view.text = phrase_cells_.Text(index).c_str();
    return;
  }
  PushPhraseCells(result.focus);
}

void PinGateController::OnPhraseCellEnter(const int index) {
  if (!OnPhrasePage()) {
    return;
  }
  phrase_last_cell_ = index;
  const PhraseCells::Result result = phrase_cells_.OnEnter(index);
  if (result.focus >= 0) {
    PushPhraseCells(result.focus);
  }
}

void PinGateController::OnPhraseCellBackspace(const int index) {
  if (!OnPhrasePage()) {
    return;
  }
  phrase_last_cell_ = index;
  const PhraseCells::Result result = phrase_cells_.OnBackspaceKey(index);
  if (result.focus >= 0) {
    PushPhraseCells(result.focus);
  }
}

void PinGateController::OnPhraseCellFocus(const int index) {
  if (OnPhrasePage() && index >= 0 && index < kPhraseCellCount) {
    phrase_last_cell_ = index;
  }
}

void PinGateController::OnPhraseCellBlur(const int index) {
  if (!OnPhrasePage()) {
    return;
  }
  const bool had_bad = phrase_cells_.IsBad(index);
  phrase_cells_.OnBlur(index);
  if (phrase_cells_.IsBad(index) != had_bad) {
    PushPhraseCells(-1);
  }
}

void PinGateController::OnPhrasePaste(const std::string& clipboard, const int index) {
  if (!OnPhrasePage()) {
    return;
  }
  const bool from_button = index < 0;
  const PhraseCells::Result result = phrase_cells_.Paste(clipboard, from_button ? phrase_last_cell_ : index);
  if (from_button && result.focus >= 0) {
    pasted_text_ = clipboard; // so a restore that goes through can take it off the clipboard again
  }
  PushPhraseCells(result.focus);
}

void PinGateController::ApplyPinGate() {
  if (shell_pin_gate_.apply_pin_gate) {
    // While the camera reads the reply, the shell has no gate: the scan page (and back / Escape) are the camera's.
    shell_pin_gate_.apply_pin_gate(scanning_ || qr_full_open_ ? PinGateState{} : pin_state_);
  }
}

void PinGateController::Remount() {
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

bool PinGateController::KeypadAvailable() const {
  return keypad_ports_.keypad_available && keypad_ports_.keypad_available();
}

std::optional<int> PinGateController::KnownDigits() const {
  return keypad_ports_.pin_digits ? keypad_ports_.pin_digits() : std::nullopt;
}

bool PinGateController::InNewPinStep() const {
  return pin_state_.create_mode || (pin_state_.change_mode && change_step_ == 1);
}

void PinGateController::SetupKnownPinEntry() {
  const std::optional<int> digits = KnownDigits();
  const bool digit_pin = KeypadAvailable() && IsDigitPinLength(digits);
  pin_state_.keypad = digit_pin;
  pin_state_.keypad_offered = digit_pin;
  pin_state_.keypad_busy = false;
  pin_state_.keypad_slots = digit_pin ? *digits : 0;
  pin_state_.keypad_text_label = ViewText("pin.keypad_use_text").c_str();
  pin_state_.ask_confirm = false;
  pin_state_.pin = "";
  pin_state_.pin_confirm = "";
  new_pin_step_ = 0;
  RefreshKeypad();
}

void PinGateController::SetupNewPinEntry() {
  pin_state_.keypad = KeypadAvailable();
  pin_state_.keypad_offered = pin_state_.keypad;
  pin_state_.keypad_busy = false;
  pin_state_.keypad_text_label = ViewText("pin.create_use_text").c_str();
  pin_state_.ask_confirm = !pin_state_.keypad;
  pin_state_.pin = "";
  pin_state_.pin_confirm = "";
  new_pin_step_ = 0;
  RefreshKeypad();
}

std::string PinGateController::NewPinMessage() const {
  if (pin_state_.keypad) {
    return new_pin_step_ == 0 ? ViewText("pin.create_digits_message") : ViewText("pin.create_repeat_message");
  }
  if (pin_state_.change_mode) {
    return ViewText("pin.change_new_message");
  }
  return link_flow_ ? ViewText("pin.link_create_message") : ViewText("pin.create_message");
}

void PinGateController::RefreshKeypad() {
  const int typed = static_cast<int>(std::string(pin_state_.pin.c_str()).size());
  const int repeated = static_cast<int>(std::string(pin_state_.pin_confirm.c_str()).size());
  pin_state_.keypad_ok_shown = false;
  if (!pin_state_.keypad) {
    pin_state_.keypad_filled = 0;
    return;
  }
  if (InNewPinStep()) {
    // The first entry's dots grow with it; the repeat shows as many as the first entry had.
    pin_state_.keypad_slots = typed;
    pin_state_.keypad_filled = new_pin_step_ == 0 ? typed : repeated;
    pin_state_.keypad_ok_shown = new_pin_step_ == 0 && typed >= 4;
    return;
  }
  pin_state_.keypad_filled = typed;
}

void PinGateController::ResetSettingsFlows() {
  ++request_;
  CloseQrFull(); // a lock, a reset or another page: the full-screen code does not stay up
  verify_check_ = {};
  verify_on_ok_ = {};
  change_check_old_ = {};
  change_submit_ = {};
  change_step_ = 0;
  change_old_pin_ = SecretText();
  new_pin_step_ = 0;
}

void PinGateController::DirtyPinFields() {
  if (shell_pin_gate_.dirty_pin_gate) {
    shell_pin_gate_.dirty_pin_gate();
  }
}

void PinGateController::SetUnlockInProgressUi(const bool in_progress) {
  if (shell_pin_gate_.set_unlock_in_progress) {
    shell_pin_gate_.set_unlock_in_progress(in_progress);
  }
  if (in_progress) {
    if (shell_pin_gate_.set_activity) {
      shell_pin_gate_.set_activity(true, ViewText("startup.preparing").c_str());
    }
  } else if (shell_pin_gate_.set_activity) {
    shell_pin_gate_.set_activity(false, {});
  }
  DirtyPinFields();
}

void PinGateController::OnSubmitDeclined() {
  link_completing_ = false; // a link the gate did not start is not under way: the code's expiry runs again
  // The gate did not start this PIN (another unlock ran): the pad takes keys again, its full entry cleared to be typed
  // anew. Settings' verify / change keep their own busy state.
  if (!pin_state_.active || !pin_state_.keypad_busy || pin_state_.verify_mode || pin_state_.change_mode ||
      !shell_pin_gate_.apply_pin_gate) {
    return;
  }
  PullBoundPinFields();
  pin_state_.keypad_busy = false;
  if (InNewPinStep()) {
    pin_state_.pin_confirm = "";
  } else {
    pin_state_.pin = "";
  }
  RefreshKeypad();
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::ShowError(const std::string& message) {
  if (auto_completing_ && !pin_state_.active) {
    // The silent first-run completion failed: no PIN page (there is no PIN to type). The app says its storage is not
    // ready and offers Retry (RetryAutoComplete); the gate keeps waiting for it.
    auto_complete_failed_ = true;
    GateLog().warning << "First-run completion failed";
    if (gate_complete_.on_auto_complete_failed) {
      gate_complete_.on_auto_complete_failed(message);
    }
    return;
  }
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  if (!pin_state_.active) {
    ShowUnlock();
  }
  PullBoundPinFields();
  link_completing_ = false; // the link did not complete: the page is as it was (a code due is shown as expired next)
  phrase_restore_sent_ = false;
  if (OnPhrasePage() && message.find(kCoreChecksumFailure) != std::string::npos) {
    // 24 list words that do not add up: the core cannot say which one is wrong, so no cell is marked. The cells keep
    // what was typed; the words go on the bottom pill.
    pin_state_.error = "";
    if (shell_pin_gate_.show_toast) {
      shell_pin_gate_.show_toast(ViewText("pin.phrase_checksum"));
    }
    ApplyPinGate();
    DirtyPinFields();
    return;
  }
  pin_state_.error = message.c_str();
  if (pin_state_.keypad) {
    // The pad starts over: a wrong PIN clears its dots; a new PIN that could not be set is asked for again.
    pin_state_.keypad_busy = false;
    pin_state_.pin = "";
    pin_state_.pin_confirm = "";
    if (InNewPinStep()) {
      new_pin_step_ = 0;
      pin_state_.message = NewPinMessage().c_str();
    }
    RefreshKeypad();
  }
  ApplyPinGate();
  DirtyPinFields();
}

std::string PinGateController::UnlockMessage() const {
  const bool call_waiting = ICallSystemUi::Instance().HasPendingPushCall() ||
                            PendingNotificationTap::Instance().PeekCallRoute(PendingNotificationTap::Clock::now());
  if (call_waiting) {
    return ViewText("pin.unlock_call_message");
  }
  if (pin_state_.biometric_first) {
    return ViewText(std::string("pin.biometric_first.") + pin_state_.biometric_kind.c_str());
  }
  return ViewText("pin.unlock_message");
}

void PinGateController::RefreshCallHint() {
  if (!pin_state_.active || !pin_state_.unlock_mode || pin_state_.waiting_device_unlock ||
      !shell_pin_gate_.apply_pin_gate) {
    return;
  }
  PullBoundPinFields();
  pin_state_.message = UnlockMessage().c_str();
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::SetWaitingDeviceUnlock(const bool waiting) {
  if (!pin_state_.active || !pin_state_.unlock_mode || !shell_pin_gate_.apply_pin_gate ||
      pin_state_.waiting_device_unlock == waiting) {
    return;
  }
  PullBoundPinFields();
  pin_state_.waiting_device_unlock = waiting;
  pin_state_.forgot_open = false;
  pin_state_.error = "";
  pin_state_.message = (waiting ? ViewText("pin.unlock_phone_call_message") : UnlockMessage()).c_str();
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::ShowBiometricReset(const std::string& hint) {
  if (!pin_state_.active || !pin_state_.unlock_mode || !shell_pin_gate_.apply_pin_gate) {
    return;
  }
  PullBoundPinFields();
  const bool was_first = pin_state_.biometric_first;
  pin_state_.biometric_key = false;
  pin_state_.biometric_first = false;
  pin_state_.biometric_hint = hint.c_str();
  if (!pin_state_.waiting_device_unlock) {
    pin_state_.message = UnlockMessage().c_str(); // the waiting screen keeps its own words
  }
  ApplyPinGate();
  if (was_first) {
    Remount(); // the pad / field instead of the key-only door
    return;
  }
  DirtyPinFields();
}

void PinGateController::OnUsePin() {
  if (!pin_state_.active || !pin_state_.unlock_mode || !pin_state_.biometric_first ||
      pin_state_.waiting_device_unlock) {
    return;
  }
  pin_state_.biometric_first = false;
  pin_state_.message = UnlockMessage().c_str();
  ApplyPinGate();
  Remount(); // the pad / field instead of the key-only door
}

void PinGateController::OnBiometric() {
  if (!pin_state_.active || !pin_state_.unlock_mode || !pin_state_.biometric_key || pin_state_.keypad_busy ||
      pin_state_.waiting_device_unlock || !gate_complete_.try_biometric) {
    return;
  }
  gate_complete_.try_biometric();
}

void PinGateController::OnUsePinInstead() {
  if (!pin_state_.active || !pin_state_.waiting_device_unlock || !gate_complete_.use_device_pin_instead) {
    return;
  }
  gate_complete_.use_device_pin_instead();
}

void PinGateController::Dismiss() {
  ForgetLinkOffer();
  CloseQrFull();
  link_completing_ = false;
  if (scanning_) {
    SetScanDigits(false);
  }
  scanning_ = false;
  auto_completing_ = false;
  auto_complete_failed_ = false;
  pending_fork_choice_ = ForkChoice::None;
  ResetSettingsFlows();
  pin_state_ = {};
  link_flow_ = false;
  if (phrase_restore_sent_ && !pasted_text_.empty() && shell_pin_gate_.clear_clipboard_if_equals) {
    shell_pin_gate_.clear_clipboard_if_equals(pasted_text_); // the restore went through: the words leave the clipboard
  }
  LeavePhrasePage();
  pending_link_default_pin_ = false;
  pending_link_pin_.clear();
  ApplyPinGate();
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

void PinGateController::OnIdentityForkRequested(const bool restore_requested, const bool profile_has_account_files) {
  if (restore_requested) {
    GateLog().info << "Identity fork: restore only";
    ShowIdentityFork(IdentityForkMode::RestoreOnly);
    return;
  }
  if (!profile_has_account_files) {
    GateLog().info << "Identity fork: nothing here, the app opens with the default PIN";
    AutoCompleteWithDefaultPin();
    return;
  }
  GateLog().info << "Identity fork: old data without a vault";
  ShowIdentityFork(IdentityForkMode::Leftover);
}

void PinGateController::AutoCompleteWithDefaultPin() {
  ForgetLinkOffer();
  CloseQrFull();
  scanning_ = false;
  link_flow_ = false;
  LeavePhrasePage();
  pending_link_default_pin_ = false;
  pending_link_pin_.clear();
  pending_fork_choice_ = ForkChoice::None;
  ResetSettingsFlows();
  const bool was_shown = pin_state_.active;
  pin_state_ = {}; // no page: a fork that was up goes
  auto_completing_ = true;
  auto_complete_failed_ = false;
  ApplyPinGate();
  if (was_shown) {
    Remount();
  }
  CompleteWithDefaultPin();
}

bool PinGateController::RetryAutoComplete() {
  if (!auto_completing_ || !auto_complete_failed_) {
    return false;
  }
  auto_complete_failed_ = false;
  CompleteWithDefaultPin();
  return true;
}

void PinGateController::ShowIdentityFork(const IdentityForkMode mode) {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  ForgetLinkOffer();
  CloseQrFull();
  scanning_ = false;
  link_flow_ = false;
  LeavePhrasePage();
  pending_link_default_pin_ = false;
  pending_link_pin_.clear();
  pending_fork_choice_ = ForkChoice::None;
  auto_completing_ = false;
  auto_complete_failed_ = false;
  fork_mode_ = mode;
  ResetSettingsFlows();
  pin_state_ = {};
  pin_state_.active = true;
  pin_state_.identity_fork_mode = true;
  pin_state_.fork_restore_only = mode == IdentityForkMode::RestoreOnly;
  pin_state_.fork_leftover = mode == IdentityForkMode::Leftover;
  pin_state_.title = ViewText("pin.identity_fork_title").c_str();
  pin_state_.message = (mode == IdentityForkMode::RestoreOnly ? ViewText("pin.identity_fork_restore_message")
                                                              : ViewText("pin.identity_fork_leftover_message"))
                           .c_str();
  NoteChoiceShown();
  ApplyPinGate();
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

void PinGateController::ShowChooser() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  link_flow_ = false;
  LeavePhrasePage();
  ResetSettingsFlows();
  pin_state_ = {};
  pin_state_.active = true;
  pin_state_.chooser_mode = true;
  pin_state_.title = ViewText("pin.chooser_title").c_str();
  pin_state_.message = ViewText("pin.chooser_message").c_str();
  NoteChoiceShown();
  ApplyPinGate();
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

void PinGateController::ShowLinkPageWithDefaultPin() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  // No PIN question before the page: the same state "Just continue" (OnUseDefaultPin) used to reach — this device's vault
  // gets the app's known PIN (PinDefaults.h), the PIN is set later in Me → Security.
  link_flow_ = true;
  ResetSettingsFlows();
  pin_state_ = {};
  pin_state_.active = true;
  pending_link_pin_ = std::string(kDefaultProfilePin);
  pending_link_default_pin_ = true;
  ShowLinkPaste();
}

void PinGateController::ShowUnlock() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  link_flow_ = false;
  LeavePhrasePage();
  ResetSettingsFlows();
  pin_state_ = {};
  pin_state_.active = true;
  pin_state_.create_mode = false;
  pin_state_.unlock_mode = true;
  pin_state_.title = ViewText("pin.unlock_title").c_str();
  SetupKnownPinEntry();
  // Face / fingerprint unlock on (at-rest A014): the door opens with the sensor's key and "Enter PIN" only; after
  // that button the pad's bottom-left key / the field's link prompt again.
  const std::string biometric_kind = keypad_ports_.biometric_kind ? keypad_ports_.biometric_kind() : std::string();
  pin_state_.biometric_key = !biometric_kind.empty();
  pin_state_.biometric_kind = biometric_kind.c_str();
  pin_state_.biometric_first = pin_state_.biometric_key;
  pin_state_.message = UnlockMessage().c_str();
  ApplyPinGate();
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

void PinGateController::ShowCreate() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  pin_state_.identity_fork_mode = false;
  pin_state_.link_paste_mode = false;
  pin_state_.chooser_mode = false;
  pin_state_.create_mode = true;
  pin_state_.error = "";
  pin_state_.title = ViewText("pin.create_title").c_str();
  SetupNewPinEntry();
  pin_state_.message = NewPinMessage().c_str();
  ApplyPinGate();
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

void PinGateController::ShowLinkPaste() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  pin_state_.identity_fork_mode = false;
  pin_state_.chooser_mode = false;
  pin_state_.create_mode = false;
  pin_state_.keypad = false;
  pin_state_.keypad_offered = false;
  pin_state_.keypad_busy = false;
  pin_state_.ask_confirm = false;
  pin_state_.link_paste_mode = true;
  pin_state_.phrase_flow = phrase_flow_;
  pin_state_.error = "";
  pin_state_.link_payload = "";
  pin_state_.saved_copy_name = "";
  saved_copy_.clear();
  phrase_cells_.Clear();
  phrase_last_cell_ = 0;
  pin_state_.phrase_cells.clear();
  if (phrase_flow_) {
    pin_state_.phrase_cells.resize(kPhraseCellCount);
    for (int i = 0; i < kPhraseCellCount; ++i) {
      pin_state_.phrase_cells[static_cast<size_t>(i)].n = i + 1;
    }
  }
  pin_state_.title = (phrase_flow_ ? ViewText("pin.phrase_paste_title") : ViewText("pin.link_paste_title")).c_str();
  // Neither page has a caption: the phrase page's cells, the link page's own lines say what to do.
  pin_state_.message = "";
  if (!phrase_flow_) {
    ShowLinkOffer();
  }
  ApplyPinGate();
  if (shell_pin_gate_.remount_pin_gate) {
    shell_pin_gate_.remount_pin_gate();
  }
}

void PinGateController::ShowLinkOffer() {
  pin_state_.link_screen2 = false;
  pin_state_.link_expired = false;
  pin_state_.link_text_open = false;
  link_completing_ = false;
  pin_state_.link_offer_qr = "";
  pin_state_.link_offer_code = "";
  pin_state_.link_offer_text = "";
  pin_state_.link_valid =
      ViewText("settings.security.link_device.copied_valid", {{"minutes", std::to_string(kLinkWindowMs / 60000)}})
          .c_str();
  pin_state_.link_can_scan = static_cast<bool>(gate_complete_.scan_link_reply) &&
                             (!gate_complete_.can_scan_link_reply || gate_complete_.can_scan_link_reply());
  if (!gate_complete_.begin_link_offer) {
    return;
  }
  auto offer = gate_complete_.begin_link_offer();
  if (!offer) {
    pin_state_.error = ViewText("pin.link_offer_failed").c_str();
    return;
  }
  pin_state_.link_offer_qr = offer->qr_svg.c_str();
  pin_state_.link_offer_code = offer->code.c_str();
  pin_state_.link_offer_text = offer->text.c_str();
  offer_at_ms_ = LinkNowMs();
}

void PinGateController::ForgetLinkOffer() {
  if (link_flow_ && !phrase_flow_ && gate_complete_.forget_link_offer) {
    gate_complete_.forget_link_offer();
  }
}

void PinGateController::OnScanReply() {
  GateLog().info << "Link page: Scan pressed (active=" << pin_state_.active
                 << " link_page=" << pin_state_.link_paste_mode << " phrase=" << phrase_flow_
                 << " already_scanning=" << scanning_
                 << " can_scan=" << static_cast<bool>(gate_complete_.scan_link_reply) << ")";
  if (!pin_state_.active || !pin_state_.link_paste_mode || phrase_flow_ || scanning_ ||
      !gate_complete_.scan_link_reply) {
    return;
  }
  PullBoundPinFields();
  scanning_ = true;
  scan_started_ = Now();
  late_hint_shown_ = false;
  pin_state_.error = "";
  SetScanDigits(true);
  ApplyPinGate();
  Remount();
  gate_complete_.scan_link_reply(
      [this](std::string text) {
        if (!scanning_) {
          return; // the gate moved on meanwhile (dismissed, back to the start)
        }
        scanning_ = false;
        SetScanDigits(false);
        // As a paste of it (kept out of the rendered fields, B166), then Continue.
        pin_state_.link_payload = "";
        pin_state_.link_payload_full = text.c_str();
        pin_state_.payload_hidden = true;
        ApplyPinGate();
        Remount();
        if (gate_complete_.complete_link_device) {
          link_completing_ = true;
          gate_complete_.complete_link_device(pending_link_pin_, text, pending_link_default_pin_);
        }
      },
      [this]() {
        if (!scanning_) {
          return;
        }
        scanning_ = false;
        SetScanDigits(false);
        ApplyPinGate();
        Remount();
      });
}

void PinGateController::SetScanDigits(const bool on) {
  if (!gate_complete_.set_scan_digits) {
    return;
  }
  const std::string code = pin_state_.link_offer_code.c_str();
  gate_complete_.set_scan_digits(on && !code.empty() ? ViewText("pin.link_digits_line", {{"code", code}})
                                                     : std::string());
}

void PinGateController::CloseQrFull() {
  if (!qr_full_open_) {
    return;
  }
  qr_full_open_ = false;
  if (gate_complete_.close_qr_full) {
    gate_complete_.close_qr_full();
  }
}

bool PinGateController::ExpireIfDue() {
  if (!LinkPageActive() || pin_state_.link_expired || link_completing_ || pin_state_.link_offer_qr.empty()) {
    return false;
  }
  // The core wipes the key when its window ends (its own clock, which counts the device's sleep): the page follows both.
  const bool core_gone = gate_complete_.link_offer_alive && !gate_complete_.link_offer_alive();
  if (!core_gone && LinkNowMs() - offer_at_ms_ < kLinkWindowMs) {
    return false;
  }
  ExpireLinkOffer();
  return true;
}

void PinGateController::ExpireLinkOffer() {
  CloseQrFull(); // the full-screen code goes first, so its close is not a "Back" on the page
  if (scanning_) {
    scanning_ = false; // before the close: the camera page's own `closed` then does nothing
    SetScanDigits(false);
    if (gate_complete_.close_link_scan) {
      gate_complete_.close_link_scan();
    }
  }
  ForgetLinkOffer(); // the one-time key is wiped; "Make a new one" asks for another
  pin_state_.link_offer_qr = "";
  pin_state_.link_offer_code = "";
  pin_state_.link_offer_text = "";
  pin_state_.link_payload = "";
  pin_state_.link_payload_full = "";
  pin_state_.payload_hidden = false;
  pin_state_.link_screen2 = false;
  pin_state_.link_text_open = false;
  pin_state_.link_expired = true;
  pin_state_.error = "";
  ApplyPinGate();
  Remount();
}

void PinGateController::Tick() {
  if (!LinkPageActive() || pin_state_.link_expired) {
    return;
  }
  if (ExpireIfDue()) {
    return;
  }
  if (scanning_ && !late_hint_shown_ && Now() - scan_started_ >= kScanLateHint) {
    late_hint_shown_ = true;
    if (gate_complete_.show_scan_late_hint) {
      gate_complete_.show_scan_late_hint(ViewText("pin.link_late_hint"), ViewText("common.back"),
                                         [this]() { OnScanHintBack(); });
    }
  }
}

void PinGateController::OnScanHintBack() {
  if (!LinkPageActive() || !scanning_) {
    return;
  }
  scanning_ = false;
  SetScanDigits(false);
  if (gate_complete_.close_link_scan) {
    gate_complete_.close_link_scan();
  }
  if (!ExpireIfDue()) {
    pin_state_.link_screen2 = false;
    ApplyPinGate();
    Remount();
  }
}

void PinGateController::OnLinkNext() {
  if (!LinkPageActive() || pin_state_.link_expired || pin_state_.link_screen2 || scanning_ || ExpireIfDue()) {
    return;
  }
  PullBoundPinFields();
  pin_state_.link_screen2 = true;
  pin_state_.link_text_open = false;
  pin_state_.error = "";
  ApplyPinGate();
  Remount();
  if (pin_state_.link_can_scan && gate_complete_.link_camera_first && gate_complete_.link_camera_first()) {
    OnScanReply(); // the camera opens at once; the paste link waits behind it
  }
}

void PinGateController::OnLinkToggleText() {
  if (!LinkPageActive() || pin_state_.link_screen2 || pin_state_.link_expired) {
    return;
  }
  pin_state_.link_text_open = true; // the tap also copies the text (ShellHost); the helper line stays up
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::OnLinkMakeNew() {
  if (!LinkPageActive() || !pin_state_.link_expired) {
    return;
  }
  pin_state_.error = "";
  ShowLinkOffer(); // a fresh key, fresh digits, the first screen
  ApplyPinGate();
  Remount();
}

void PinGateController::OnOpenQr() {
  if (!LinkPageActive() || pin_state_.link_screen2 || pin_state_.link_expired || scanning_ || qr_full_open_ ||
      pin_state_.link_offer_qr.empty() || !gate_complete_.open_qr_full) {
    return;
  }
  // The layer first: it may not open (a layout it does not fit, a call on screen), and then the gate stays as it is. The
  // callback is told when the layer goes by any way but our own CloseQrFull: a tap, Back, a swipe, a call, a turn.
  qr_full_open_ = true;
  const bool opened =
      gate_complete_.open_qr_full(pin_state_.link_offer_qr.c_str(), pin_state_.link_offer_code.c_str(), [this]() {
        if (!qr_full_open_) {
          return;
        }
        qr_full_open_ = false;
        ApplyPinGate();
        Remount();
      });
  if (!opened) {
    qr_full_open_ = false;
    return;
  }
  ApplyPinGate(); // the gate steps aside for the layer
  Remount();
}

void PinGateController::ShowVerify(const PinVerifyPurpose purpose, PinGateCheck check, std::function<void()> on_ok) {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  link_flow_ = false;
  LeavePhrasePage();
  ResetSettingsFlows();
  verify_purpose_ = purpose;
  verify_check_ = std::move(check);
  verify_on_ok_ = std::move(on_ok);
  pin_state_ = {};
  pin_state_.active = true;
  pin_state_.verify_mode = true;
  pin_state_.title = ViewText("pin.verify_title").c_str();
  switch (purpose) {
    case PinVerifyPurpose::LinkDevice:
      pin_state_.message = ViewText("pin.verify_export_message").c_str();
      break;
    case PinVerifyPurpose::ShowRecoveryPhrase:
      pin_state_.message = ViewText("pin.verify_recovery_message").c_str();
      break;
    case PinVerifyPurpose::EnableBiometric:
      pin_state_.message = ViewText("pin.verify_biometric_message").c_str();
      break;
    case PinVerifyPurpose::RemovePin:
      pin_state_.message = ViewText("pin.verify_remove_message").c_str();
      break;
  }
  SetupKnownPinEntry();
  ApplyPinGate();
  Remount();
}

void PinGateController::ShowChange(PinGateCheck check_old, PinGateChange change,
                                   std::optional<SecretText> current_pin) {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  link_flow_ = false;
  LeavePhrasePage();
  ResetSettingsFlows();
  change_check_old_ = std::move(check_old);
  change_submit_ = std::move(change);
  change_step_ = 0;
  pin_state_ = {};
  pin_state_.active = true;
  pin_state_.change_mode = true;
  pin_state_.title = ViewText("settings.security.change_pin").c_str();
  if (current_pin) {
    // No PIN yet: straight to the new PIN. No field asks for the current one.
    change_old_pin_ = std::move(*current_pin);
    change_step_ = 1;
    SetupNewPinEntry();
    pin_state_.message = NewPinMessage().c_str();
  } else {
    pin_state_.message = ViewText("pin.change_old_message").c_str();
    SetupKnownPinEntry();
  }
  ApplyPinGate();
  Remount();
}

bool PinGateController::ChoiceTooSoon() const {
  return Now() - choice_shown_at_ < kChoiceTapGuard;
}

void PinGateController::OnIdentityNew() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  // The restore-only fork has no "New account" (DEV/DESIGN-register-later.md § 4).
  if (!pin_state_.active || !pin_state_.identity_fork_mode || pin_state_.fork_confirm || pin_state_.fork_restore_only ||
      ChoiceTooSoon()) {
    return;
  }
  ChooseOnFork(ForkChoice::New);
}

void PinGateController::OnIdentityLink() {
  if (!pin_state_.active || !pin_state_.identity_fork_mode || pin_state_.fork_confirm || ChoiceTooSoon()) {
    return;
  }
  ChooseOnFork(ForkChoice::Link);
}

void PinGateController::OnIdentityPhrase() {
  if (!pin_state_.active || !pin_state_.identity_fork_mode || pin_state_.fork_confirm || ChoiceTooSoon()) {
    return;
  }
  ChooseOnFork(ForkChoice::Phrase);
}

void PinGateController::ChooseOnFork(const ForkChoice choice) {
  if (!pin_state_.fork_leftover) {
    GoOnWithChoice(choice);
    return;
  }
  // Old data that cannot be opened: it is cleared first, after a confirmation (a new identity never sits beside it).
  pending_fork_choice_ = choice;
  pin_state_.fork_confirm = true;
  pin_state_.error = "";
  pin_state_.message = ViewText("pin.identity_fork_leftover_confirm").c_str();
  NoteChoiceShown();
  ApplyPinGate();
  Remount();
}

void PinGateController::OnForkConfirm() {
  if (!pin_state_.active || !pin_state_.identity_fork_mode || !pin_state_.fork_confirm ||
      pending_fork_choice_ == ForkChoice::None || ChoiceTooSoon()) {
    return;
  }
  const ForkChoice choice = std::exchange(pending_fork_choice_, ForkChoice::None);
  if (gate_complete_.reset_leftover) {
    if (auto reset = gate_complete_.reset_leftover(); !reset) {
      GateLog().warning << "Clearing the old data failed" << " (category " << reset.error().category << ", code "
                        << reset.error().code << ")";
      ShowIdentityFork(IdentityForkMode::Leftover);
      pin_state_.error = UserErrorText(reset.error()).c_str();
      ApplyPinGate();
      DirtyPinFields();
      return;
    }
  }
  if (choice == ForkChoice::New && gate_complete_.on_leftover_new_account) {
    gate_complete_.on_leftover_new_account();
  }
  GoOnWithChoice(choice);
}

void PinGateController::GoOnWithChoice(const ForkChoice choice) {
  switch (choice) {
    case ForkChoice::New:
      // A new account goes on with the app's default PIN (the PIN can be set later in Me → Security); nothing of an
      // earlier link / phrase path rides along.
      AutoCompleteWithDefaultPin();
      return;
    case ForkChoice::Link:
      LeavePhrasePage();
      ShowLinkPageWithDefaultPin();
      return;
    case ForkChoice::Phrase:
      phrase_flow_ = true;
      ShowLinkPageWithDefaultPin();
      return;
    case ForkChoice::None:
      return;
  }
}

void PinGateController::OnIdentityBack() {
  if (!pin_state_.active || !pin_state_.identity_fork_mode || !pin_state_.fork_restore_only || ChoiceTooSoon()) {
    return;
  }
  GateLog().info << "Restore fork: Back";
  if (gate_complete_.cancel_restore) {
    gate_complete_.cancel_restore();
  }
  AutoCompleteWithDefaultPin();
}

void PinGateController::OnUseSavedCopy() {
  if (!pin_state_.active || !pin_state_.link_paste_mode || !phrase_flow_ || !gate_complete_.pick_saved_copy) {
    return;
  }
  PullBoundPinFields(); // keep the words typed so far
  gate_complete_.pick_saved_copy([this](std::string name, std::optional<std::string> text) {
    if (name.empty() || !pin_state_.active || !pin_state_.link_paste_mode || !phrase_flow_) {
      return;
    }
    PullBoundPinFields();
    if (!text) {
      pin_state_.error = ViewText("pin.phrase_saved_copy_unreadable").c_str();
    } else {
      pin_state_.error = "";
      saved_copy_ = std::move(*text);
      pin_state_.saved_copy_name = name.c_str();
      if (shell_pin_gate_.show_toast) {
        shell_pin_gate_.show_toast(ViewText("pin.phrase_saved_copy_selected", {{"name", name}}));
      }
    }
    ApplyPinGate();
    DirtyPinFields();
  });
}

void PinGateController::OnForgotToggle() {
  if (!shell_pin_gate_.apply_pin_gate || !pin_state_.active || !pin_state_.unlock_mode) {
    return;
  }
  PullBoundPinFields();
  pin_state_.forgot_open = !pin_state_.forgot_open;
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::OnSetPin() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  if (!pin_state_.active || !pin_state_.chooser_mode || ChoiceTooSoon()) {
    return;
  }
  ShowCreate();
}

void PinGateController::OnUseDefaultPin() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  if (!pin_state_.active || !pin_state_.chooser_mode || ChoiceTooSoon()) {
    return;
  }
  if (link_flow_) {
    // "No PIN" at a link: this device's vault gets the app's known PIN (the translation layer, PinDefaults.h).
    pending_link_pin_ = std::string(kDefaultProfilePin);
    pending_link_default_pin_ = true;
    ShowLinkPaste();
    return;
  }
  CompleteWithDefaultPin();
}

void PinGateController::CompleteWithDefaultPin() {
  if (!gate_complete_.complete_with_default_pin) {
    return;
  }

  PullBoundPinFields();
  pin_state_.error = "";
  ApplyPinGate();
  DirtyPinFields();
  gate_complete_.complete_with_default_pin();
}

void PinGateController::OnSubmit() {
  if (!shell_pin_gate_.apply_pin_gate) {
    return;
  }
  PullBoundPinFields();
  if (!pin_state_.active || pin_state_.biometric_first || pin_state_.chooser_mode || pin_state_.identity_fork_mode ||
      pin_state_.waiting_device_unlock || pin_state_.keypad || pin_state_.keypad_busy) {
    return; // the pad has no Continue: a full PIN submits itself
  }

  if (pin_state_.link_paste_mode && phrase_flow_) {
    // The 24 cells: every empty one and every word not on the list is marked, the first is shown, nothing is sent.
    const PhraseCells::Check check = phrase_cells_.Validate();
    if (!check.ok) {
      PushPhraseCells(-1, check.first_problem);
      if (shell_pin_gate_.show_toast) {
        shell_pin_gate_.show_toast(ViewText(check.first_is_empty ? "pin.phrase_cell_missing" : "pin.phrase_cell_wrong",
                                            {{"n", std::to_string(check.first_problem + 1)}}));
      }
      return;
    }
    pin_state_.error = "";
    ApplyPinGate();
    DirtyPinFields();
    if (gate_complete_.complete_phrase_restore) {
      std::vector<std::string> saved_copies;
      if (!saved_copy_.empty()) {
        saved_copies.push_back(saved_copy_);
      }
      // The same call as before: the words as one lower-case line, a single space between them.
      phrase_restore_sent_ = true;
      gate_complete_.complete_phrase_restore(pending_link_pin_, phrase_cells_.Phrase(), pending_link_default_pin_,
                                             saved_copies);
    }
    return;
  }
  if (pin_state_.link_paste_mode) {
    // B166/B167: an over-long paste is kept out of the rendered link_payload (see ShellHost::PinGatePaste); read the
    // full value from link_payload_full when it was hidden.
    const std::string payload =
        pin_state_.payload_hidden ? pin_state_.link_payload_full.c_str() : pin_state_.link_payload.c_str();
    if (payload.empty()) {
      pin_state_.error = ViewText("pin.link_paste_empty").c_str();
      ApplyPinGate();
      DirtyPinFields();
      return;
    }
    pin_state_.error = "";
    ApplyPinGate();
    DirtyPinFields();
    if (gate_complete_.complete_link_device) {
      link_completing_ = true;
      gate_complete_.complete_link_device(pending_link_pin_, payload, pending_link_default_pin_);
    }
    return;
  }

  const std::string pin = pin_state_.pin.c_str();
  if (pin.empty()) {
    pin_state_.error = ViewText("pin.error.required").c_str();
    ApplyPinGate();
    DirtyPinFields();
    return;
  }
  if (InNewPinStep()) {
    if (pin_state_.create_mode && !gate_complete_.complete_with_pin) {
      return;
    }
    SubmitNewPin(pin, pin_state_.pin_confirm.c_str());
    return;
  }
  SubmitKnownPin(pin);
}

void PinGateController::SubmitKnownPin(const std::string& pin) {
  if (pin_state_.unlock_mode) {
    if (!gate_complete_.complete_with_pin) {
      return;
    }
    pin_state_.error = "";
    pin_state_.keypad_busy = pin_state_.keypad; // until the vault answers (Dismiss, or ShowError)
    ApplyPinGate();
    DirtyPinFields();
    gate_complete_.complete_with_pin(pin, /*create_mode=*/false);
    return;
  }
  const bool verify = pin_state_.verify_mode;
  if (!verify && !(pin_state_.change_mode && change_step_ == 0)) {
    return;
  }
  // A copy: the check may answer at once, and the gate's answer may drop the stored one.
  PinGateCheck check = verify ? verify_check_ : change_check_old_;
  if (!check) {
    return;
  }
  pin_state_.error = "";
  pin_state_.keypad_busy = true;
  ApplyPinGate();
  DirtyPinFields();
  const uint64_t request = ++request_;
  if (verify) {
    check(pin, [this, request](Roe<void> result) {
      OnCheckDone(request, std::move(result), [this]() {
        std::function<void()> on_ok = std::move(verify_on_ok_);
        Dismiss();
        if (on_ok) {
          on_ok();
        }
      });
    });
    return;
  }
  const SecretText old_pin(pin);
  check(pin, [this, request, old_pin](Roe<void> result) {
    OnCheckDone(request, std::move(result), [this, old_pin]() {
      change_old_pin_ = old_pin;
      change_step_ = 1;
      pin_state_.error = "";
      SetupNewPinEntry();
      pin_state_.message = NewPinMessage().c_str();
      ApplyPinGate();
      DirtyPinFields();
      Remount();
    });
  });
}

void PinGateController::SubmitNewPin(const std::string& pin, const std::string& confirm) {
  if (pin != confirm) {
    pin_state_.error = ViewText("pin.error.mismatch").c_str();
    if (pin_state_.keypad) {
      // Only the content can differ (the repeat has the first entry's length): both entries again.
      pin_state_.pin = "";
      pin_state_.pin_confirm = "";
      new_pin_step_ = 0;
      pin_state_.message = NewPinMessage().c_str();
      RefreshKeypad();
    }
    ApplyPinGate();
    DirtyPinFields();
    return;
  }
  if (!PinDigitsOf(pin)) {
    pin_state_.error = ViewText("errors.pin.too_short").c_str();
    ApplyPinGate();
    DirtyPinFields();
    return;
  }
  if (pin_state_.create_mode) {
    if (!gate_complete_.complete_with_pin) {
      return;
    }
    if (link_flow_) {
      pending_link_pin_ = pin;
      pending_link_default_pin_ = false;
      ShowLinkPaste();
      return;
    }
    pin_state_.error = "";
    pin_state_.keypad_busy = pin_state_.keypad;
    ApplyPinGate();
    DirtyPinFields();
    gate_complete_.complete_with_pin(pin, /*create_mode=*/true);
    return;
  }
  PinGateChange change = change_submit_;
  if (!change) {
    return;
  }
  pin_state_.error = "";
  pin_state_.keypad_busy = true;
  ApplyPinGate();
  DirtyPinFields();
  const uint64_t request = ++request_;
  change(change_old_pin_, pin,
         [this, request](Roe<void> result) { OnCheckDone(request, std::move(result), [this]() { Dismiss(); }); });
}

void PinGateController::OnCheckDone(const uint64_t request, Roe<void> result, std::function<void()> then) {
  if (request != request_ || !pin_state_.active) {
    return; // cancelled, or another flow took the gate, while it was checked
  }
  PullBoundPinFields();
  pin_state_.keypad_busy = false;
  if (!result) {
    pin_state_.error = (ProfileUnlockGate::IsWrongPinError(result.error()) ? ViewText("pin.error.wrong")
                                                                           : UserErrorText(result.error()))
                           .c_str();
    pin_state_.pin = "";
    pin_state_.pin_confirm = "";
    if (InNewPinStep()) {
      new_pin_step_ = 0;
      pin_state_.message = NewPinMessage().c_str();
    }
    RefreshKeypad();
    ApplyPinGate();
    DirtyPinFields();
    return;
  }
  then();
}

void PinGateController::OnKey(const int digit) {
  if (!pin_state_.active || pin_state_.biometric_first || !pin_state_.keypad || pin_state_.keypad_busy ||
      pin_state_.waiting_device_unlock || digit < 0 || digit > 9) {
    return;
  }
  const char key = static_cast<char>('0' + digit);
  std::string pin = pin_state_.pin.c_str();
  if (InNewPinStep()) {
    if (new_pin_step_ == 0) {
      if (pin.size() >= 8) {
        return;
      }
      pin += key;
      pin_state_.pin = pin.c_str();
      pin_state_.error = "";
      RefreshKeypad();
      ApplyPinGate();
      DirtyPinFields();
      return;
    }
    std::string confirm = pin_state_.pin_confirm.c_str();
    if (confirm.size() >= pin.size()) {
      return;
    }
    confirm += key;
    pin_state_.pin_confirm = confirm.c_str();
    pin_state_.error = "";
    RefreshKeypad();
    ApplyPinGate();
    DirtyPinFields();
    if (confirm.size() == pin.size()) {
      SubmitNewPin(pin, confirm);
    }
    return;
  }
  if (static_cast<int>(pin.size()) >= pin_state_.keypad_slots) {
    return;
  }
  pin += key;
  pin_state_.pin = pin.c_str();
  pin_state_.error = "";
  RefreshKeypad();
  ApplyPinGate();
  DirtyPinFields();
  if (static_cast<int>(pin.size()) == pin_state_.keypad_slots) {
    SubmitKnownPin(pin);
  }
}

void PinGateController::OnBackspace() {
  if (!pin_state_.active || pin_state_.biometric_first || !pin_state_.keypad || pin_state_.keypad_busy ||
      pin_state_.waiting_device_unlock) {
    return;
  }
  // The repeat's backspace stays in the repeat (an empty repeat does not go back to the first entry).
  std::string& field = InNewPinStep() && new_pin_step_ == 1 ? pin_state_.pin_confirm : pin_state_.pin;
  std::string typed = field.c_str();
  if (typed.empty()) {
    return;
  }
  typed.pop_back();
  field = typed.c_str();
  RefreshKeypad();
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::OnKeypadOk() {
  if (!pin_state_.active || pin_state_.biometric_first || !pin_state_.keypad || pin_state_.keypad_busy ||
      !InNewPinStep() || new_pin_step_ != 0 || std::string(pin_state_.pin.c_str()).size() < 4) {
    return;
  }
  new_pin_step_ = 1;
  pin_state_.pin_confirm = "";
  pin_state_.error = "";
  pin_state_.message = NewPinMessage().c_str();
  RefreshKeypad();
  ApplyPinGate();
  DirtyPinFields();
}

void PinGateController::OnUseText() {
  if (!pin_state_.active || pin_state_.biometric_first || !pin_state_.keypad || pin_state_.keypad_busy ||
      pin_state_.waiting_device_unlock) {
    return;
  }
  pin_state_.keypad = false;
  pin_state_.pin = "";
  pin_state_.pin_confirm = "";
  pin_state_.error = "";
  new_pin_step_ = 0;
  pin_state_.ask_confirm = InNewPinStep();
  if (InNewPinStep()) {
    pin_state_.message = NewPinMessage().c_str();
  }
  RefreshKeypad();
  ApplyPinGate();
  Remount(); // the field instead of the pad
}

void PinGateController::OnUseKeypad() {
  if (!pin_state_.active || pin_state_.biometric_first || pin_state_.keypad || !pin_state_.keypad_offered ||
      pin_state_.keypad_busy || pin_state_.waiting_device_unlock) {
    return;
  }
  PullBoundPinFields();
  pin_state_.keypad = true;
  pin_state_.pin = "";
  pin_state_.pin_confirm = "";
  pin_state_.error = "";
  pin_state_.ask_confirm = false;
  new_pin_step_ = 0;
  if (InNewPinStep()) {
    pin_state_.message = NewPinMessage().c_str();
  }
  RefreshKeypad();
  ApplyPinGate();
  Remount(); // the pad instead of the field
}

void PinGateController::OnCancel() {
  if (!pin_state_.active) {
    return;
  }
  if (pin_state_.verify_mode || pin_state_.change_mode) {
    Dismiss(); // back to settings; a check still running is void
    return;
  }
  if (pin_state_.identity_fork_mode && pin_state_.fork_confirm) {
    ShowIdentityFork(fork_mode_); // the confirmation's Cancel: back to the fork, nothing cleared
    return;
  }
  if (pin_state_.identity_fork_mode && pin_state_.fork_restore_only) {
    // Escape / system back on the restore-only fork is its Back (the tap guard is not this key's).
    GateLog().info << "Restore fork: Back (key)";
    if (gate_complete_.cancel_restore) {
      gate_complete_.cancel_restore();
    }
    AutoCompleteWithDefaultPin();
    return;
  }
  if (LinkPageActive() && pin_state_.link_screen2 && !pin_state_.link_expired) {
    // Back from the reply screen: the code again, unchanged, unless it ran out meanwhile.
    if (!ExpireIfDue()) {
      pin_state_.link_screen2 = false;
      pin_state_.error = "";
      ApplyPinGate();
      Remount();
    }
    return;
  }
  if (pin_state_.link_paste_mode && phrase_flow_) {
    phrase_cells_.Clear(); // Back: the words typed so far go
    pin_state_.phrase_cells.clear();
  }
  const bool cancellable =
      pin_state_.create_mode || pin_state_.chooser_mode || pin_state_.identity_fork_mode || pin_state_.link_paste_mode;
  if (!cancellable || !gate_complete_.cancel) {
    return;
  }
  gate_complete_.cancel();
}

} // namespace pp::dude::present
