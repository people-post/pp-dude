#pragma once

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * PIN gate action ports for ShellHost (no PinGateController*).
 * Application fills from PinGateController. Clear via BindPinGateActions({}).
 */
struct PinGateActionPorts {
  std::function<void()> on_submit;
  std::function<void()> on_cancel;
  std::function<void()> on_set_pin;
  std::function<void()> on_use_default;
  std::function<void()> on_identity_new;
  std::function<void()> on_identity_link;
  /** "Restore with my recovery phrase" (M023): a PIN for this device, then the 24 words. */
  std::function<void()> on_identity_phrase;
  /** The "I already have an account" fork's Back: into the app as a new, unregistered profile. */
  std::function<void()> on_identity_back;
  /** The old-data fork's Continue: the old data is cleared, then the choice goes on. */
  std::function<void()> on_fork_confirm;
  /** The phrase page's "Use a saved copy…". */
  std::function<void()> on_use_saved_copy;
  /** The link page's "Scan" (M027): the camera reads the main device's reply. */
  std::function<void()> on_scan_reply;
  /** The link page's "Paste": the pasted text holds the main device's reply code (unset: it never does). */
  std::function<bool(const std::string& text)> holds_link_reply;
  /**
   * The recovery-phrase page's cells (0-based): a cell's text changed (`value` is what its field says), Enter or Backspace
   * went down in it, focus left it, and a paste's clipboard text.
   */
  std::function<void(int index, const std::string& value)> on_phrase_cell_input;
  std::function<void(int index)> on_phrase_cell_enter;
  std::function<void(int index)> on_phrase_cell_backspace;
  std::function<void(int index)> on_phrase_cell_blur;
  std::function<void(int index)> on_phrase_cell_focus;
  /** `index` >= 0: a paste into that cell (Cmd/Ctrl+V, the OS's menu); -1: the Paste button (from the cell last used). */
  std::function<void(int index, const std::string& clipboard)> on_phrase_paste;
  /** The link page: "Next" (to the reply screen), "Can't scan? Use text" (opens the helper line; the shell also copies the text), "Make a new one", a tap on the code (full screen). */
  std::function<void()> on_link_next;
  std::function<void()> on_link_toggle_text;
  std::function<void()> on_link_make_new;
  std::function<void()> on_open_qr;
  std::function<void()> on_forgot_toggle;
  /** "Enter PIN instead" while the unlock screen waits for the phone's unlock (PIN grace window). */
  std::function<void()> on_use_pin_instead;
  /** The number pad (DEV/PLAN-pin-gate-redesign.md B): a digit, backspace, a new PIN's "OK", and the two links. */
  std::function<void(int digit)> on_key;
  std::function<void()> on_backspace;
  std::function<void()> on_keypad_ok;
  std::function<void()> on_use_text;
  std::function<void()> on_use_keypad;
  /** The pad's face / fingerprint key, or the field's "Unlock with Face ID" link (at-rest A014). */
  std::function<void()> on_biometric;
  /** "Enter PIN" on a biometric-first unlock door. */
  std::function<void()> on_use_pin;
};

} // namespace pp::dude::present
