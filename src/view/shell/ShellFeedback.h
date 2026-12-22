#pragma once

#include "view/ShellTypes.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/types/Names.h"

namespace pp::dude::view {

struct ShellFeedback {
  /** App fills chrome sync for dialog open/close. Clear via BindChromePorts({}). */
  static void BindChromePorts(ShellFeedbackChromePorts ports);

  static void ShowToast(ShellState& state, const std::string& message, ToastDuration duration = ToastDuration::Short,
                        float now_ms = 0.f);
  static void ExpireToasts(ShellState& state, float now_ms);
  /** Takes down the toasts whose text is exactly `message`, and no other; true when one went. */
  static bool DismissToastWithMessage(ShellState& state, const std::string& message);
  /** Seconds until the soonest toast expiry, or < 0 if none. Used to arm power-save wake. */
  static double SecondsUntilNextFeedbackExpiry(const ShellState& state, float now_ms);
  /** Long enough to read one sentence, then gone; nobody wants to hunt for the × (Kenneth 2026-10-19). */
  static constexpr float kBannerTtlMs = 5000.f;
  /** `now_ms` ≤ 0 means the wall clock (NowMs), like ShowToast. Showing again restarts the clock. */
  static void ShowBanner(ShellState& state, const std::string& message, float now_ms = 0.f);
  /** Stays until dismissed: for things the user must act on (update available, AI not set up, call diagnostics). */
  static void ShowStickyBanner(ShellState& state, const std::string& message);
  static void DismissBanner(ShellState& state);
  /** True when the banner just expired (caller refreshes the chrome). */
  static bool ExpireBanner(ShellState& state, float now_ms);
  /** Steady-clock milliseconds: the one clock toasts, banners and ShellHost::Update share. */
  static float NowMs();
  /**
   * With a non-empty `alt_label` a second button sits beside OK: it calls `on_alt`. OK and the scrim tap only close
   * the card (and call `on_ok`).
   */
  static void ShowAlert(ShellState& state, const std::string& title, const std::string& message,
                        std::function<void()> on_ok = {}, const std::string& ok_label = {},
                        const std::string& alt_label = {}, std::function<void()> on_alt = {});
  static void ShowConfirm(ShellState& state, const std::string& title, const std::string& message,
                          std::function<void(bool)> on_result, const std::string& ok_label = {},
                          bool destructive = false, const std::string& note_line = {},
                          const std::string& note_text = {}, const std::string& cancel_label = {});
  /** A confirm with one short line and a "?" under the message; the "?" opens `note_text` inside the dialog. */
  static void ShowConfirmWithNote(ShellState& state, const std::string& title, const std::string& message,
                                  const std::string& note_line, const std::string& note_text,
                                  std::function<void(bool)> on_result, const std::string& ok_label = {});
  static void ToggleDialogNote(ShellState& state);
  /**
   * With a non-empty `alt_label` a middle button joins the two: it calls `on_alt(checked)`, and Cancel (also the scrim
   * tap) still calls `on_result(false, false)`.
   */
  static void ShowConfirmWithCheckbox(ShellState& state, const std::string& title, const std::string& message,
                                      const std::string& checkbox_label, bool checkbox_default,
                                      std::function<void(bool confirmed, bool checkbox_checked)> on_result,
                                      const std::string& ok_label = {}, const std::string& alt_label = {},
                                      std::function<void(bool checkbox_checked)> on_alt = {});
  static void ShowPrompt(ShellState& state, const std::string& title, const std::string& message,
                         const std::string& default_value,
                         std::function<void(bool confirmed, std::string value)> on_result);
  static void DialogOk(ShellState& state);
  static void DialogAlt(ShellState& state);
  static void DialogCancel(ShellState& state);

private:
  static void SyncDialogChrome(const char* reason);
  static ShellFeedbackChromePorts chrome_ports_;
};

} // namespace pp::dude::view
