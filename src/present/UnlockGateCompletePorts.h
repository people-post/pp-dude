#pragma once

#include "core/base/Secret.h"

#include "common/Error.h"
#include "present/types/Names.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {

/** What the new device's link page shows (M027): the offer as a QR code, as text, and its 4 digits. */
struct LinkOfferDisplay {
  std::string qr_svg;
  std::string text;
  std::string code;
};

/**
 * Unlock-gate completion ports for PinGateController (no ProfileUnlockGate*).
 * Application fills from ProfileUnlockGate. Clear via BindGateComplete({}).
 */
struct UnlockGateCompletePorts {
  std::function<void(const SecretText& pin, bool create_mode)> complete_with_pin;
  std::function<void()> complete_with_default_pin;
  /** Link this device (M027): the main device's reply as scanned or pasted, imported under `pin`, then unlock. */
  std::function<void(const SecretText& pin, const std::string& reply, bool set_default_pin)> complete_link_device;
  /**
   * The link page opens: a fresh one-time offer (the one before is wiped) — its QR code as SVG content, the same as
   * text, and its 4 digits; an error when none could be made.
   */
  std::function<Roe<LinkOfferDisplay>()> begin_link_offer;
  /** The person left the link page: the one-time key goes. */
  std::function<void()> forget_link_offer;
  /**
   * The camera reads the main device's reply: `done(text)` with what it read, or `closed()` when it read nothing
   * (cancelled, refused); either once, on the UI thread. Unset: no camera on this page.
   */
  std::function<void(std::function<void(std::string text)> done, std::function<void()> closed)> scan_link_reply;
  /** Closes the camera page opened by scan_link_reply (its `closed` is then not called). */
  std::function<void()> close_link_scan;
  /**
   * The scan page shows one more line under the viewfinder with an action ("Don't see a code? Go back and let your main
   * device scan yours first." / "Back"); `on_action` runs when the person taps it.
   */
  std::function<void(const std::string& text, const std::string& action_label, std::function<void()> on_action)>
      show_scan_late_hint;
  /** True where the camera opens by itself on the reply screen (phones, tablets); a desktop computer keeps its Scan button. */
  std::function<bool()> link_camera_first;
  /**
   * The new device's code (or the main device's reply) shown as a white full-screen layer: the code as large as the
   * screen's short side, its 4 digits under it. `on_closed` runs when the person closes it (a tap, Back, an edge swipe),
   * not after close_qr_full. Returns whether the layer opened (not on a layout it does not fit, or with a call on screen).
   */
  std::function<bool(const std::string& qr_svg, const std::string& digits, std::function<void()> on_closed)>
      open_qr_full;
  /** Closes the gate's own full-screen code (not a layer another opener has up). */
  std::function<void()> close_qr_full;
  /**
   * The line under the camera's viewfinder with the offer's 4 digits ("" clears it), so the person can compare them when
   * the main device asks.
   */
  std::function<void(const std::string& line)> set_scan_digits;
  /** The core still holds the offer (its own clock decides). Unset: not asked. Tick treats false as expired. */
  std::function<bool()> link_offer_alive;
  /** A camera is listed, so "Scan" can work (nothing is opened to find out). Unset: assumed yes. */
  std::function<bool()> can_scan_link_reply;
  /**
   * Restore from a recovery phrase (M023) under `pin` for this device, then unlock; `saved_copies`: saved copies of
   * the account the user picked (exported locker files' text).
   */
  std::function<void(const SecretText& pin, const SecretText& phrase, bool set_default_pin,
                     const std::vector<std::string>& saved_copies)>
      complete_phrase_restore;
  /**
   * Let the user pick a saved copy of their account: `picked(name, text)` on the UI thread — an empty name when
   * nothing was picked, no text when the file could not be read.
   */
  std::function<void(std::function<void(std::string name, std::optional<std::string> text)> picked)> pick_saved_copy;
  std::function<void()> cancel;
  /**
   * The old-data fork (DEV/DESIGN-register-later.md § 1): the profile is reset in the app (Application::ResetActiveProfile)
   * before the choice goes on; an error leaves the fork up with it.
   */
  std::function<Roe<void>()> reset_leftover;
  /** "New account" on the old-data fork, after its reset: the name page comes once the new vault is open. */
  std::function<void()> on_leftover_new_account;
  /** Back on the "I already have an account" fork: the request to restore is dropped (the app's flag). */
  std::function<void()> cancel_restore;
  /** The silent first-run completion failed (the vault could not be made or opened): `message` for the log. */
  std::function<void(const std::string& message)> on_auto_complete_failed;
  /** ProfileUnlockGate::UseDevicePinInstead: stop waiting for the phone's unlock, type the PIN. */
  std::function<void()> use_device_pin_instead;
  /** ProfileUnlockGate::TryBiometric: the face / fingerprint prompt again (the door's key). */
  std::function<void()> try_biometric;
};

} // namespace pp::dude::present
