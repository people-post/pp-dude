#pragma once

#include "view/ShellTypes.h"

#include <functional>
#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * PIN gate chrome ports — presenter owns PinGateState; shell receives apply-only copies.
 * Application fills from ShellHost. Clear via BindShellPinGate({}).
 *
 * Ports must not return mutable ShellHost::State references.
 */
struct ShellPinGatePorts {
  std::function<void(const PinGateState& state)> apply_pin_gate;
  /** Read-only copy of shell-bound PIN fields (data-value writes into ShellHost). */
  std::function<PinGateState()> pin_gate_snapshot;
  std::function<void(bool in_progress)> set_unlock_in_progress;
  std::function<void(bool visible, const ui::String& message)> set_activity;
  /** PIN gate + unlock_in_progress bindings (not grab-bag DirtyWindow). */
  std::function<void()> dirty_pin_gate;
  /** Presence remount into #shell-pin-gate-mount (not full SyncLayout). */
  std::function<void()> remount_pin_gate;
  /** After deferred unlock decides: drop first-paint arm on the brand cover. */
  std::function<void()> settle_startup_cover;
  /** A message on the bottom white pill (the shell's toast). */
  std::function<void(const std::string& message)> show_toast;
  /**
   * Empties the system clipboard when it still holds exactly `text` (best effort; never logged). Where the system keeps
   * a change count (iOS) it is not read: the Paste button's mark decides (ClearClipboardIfStillPasted).
   */
  std::function<void(const std::string& text)> clear_clipboard_if_equals;
};

} // namespace pp::dude::view
