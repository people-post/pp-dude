#pragma once

#include "platform/ui/CloseRequestPolicy.h"

#include <functional>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * Desktop custom title-bar helpers: hit-test drag/resize regions and
 * minimize / maximize / close. No-ops on mobile.
 */
class DesktopWindowChrome {
public:
  static bool Enabled();

  /** True on macOS desktop: window controls sit on the leading (left) edge. */
  static bool ControlsLeading();

  /** Install SDL hit-test on the current Backend window. */
  static void Install();
  static void Uninstall();

  /**
   * Update hit-test geometry (dp). Converted to window coordinates using the
   * current SDL display/pixel scale.
   * @param controls_leading When true, exclude the left controls band from drag
   *        (macOS traffic lights); otherwise exclude the right band (Win/Linux).
   */
  static void SetLayout(float titlebar_height_dp, float controls_width_dp, float edge_margin_dp = 5.f,
                        bool controls_leading = false);

  /** Re-apply platform window appearance (e.g. macOS corner radius, Windows 11's rounded corners). */
  static void RefreshAppearance();

  /**
   * Tell the window which theme is active. On macOS the window's outline is drawn by the system layer that clips the
   * corners and takes its colour from this (light / dark, equal to the shell's `.shell-body--framed` border); nowhere
   * else does it do anything. Safe before Install.
   */
  static void SetFrameDark(bool dark);

  /**
   * True once the system took the request to round the window's corners (Windows 11's small radius, about 8px; set by
   * Install / RefreshAppearance). The shell's 1dp outline follows it (`.shell-body--round-small`).
   */
  static bool SystemRoundsCorners();

  static void Minimize();
  static void ToggleMaximize();
  /** The title bar's close button: HandleCloseRequest(CloseSource::TitlebarButton). */
  static void Close();
  /**
   * Carry out what DecideCloseAction says for this request: quit, hide the window (macOS, or into the tray) or
   * minimize it. Hiding and minimizing keep the app running, ringing and receiving. The one-argument form applies the
   * stored choice (SetCloseChoiceProvider). UI thread.
   */
  static void HandleCloseRequest(CloseSource source);
  static void HandleCloseRequest(CloseSource source, CloseChoice choice);
  /** Where the stored close choice comes from (read at each request; unset = Ask). */
  static void SetCloseChoiceProvider(std::function<CloseChoice()> provider);
  /** The tray icon exists: a hidden window can come back from it, so "background" hides instead of minimizing. */
  static void SetTrayAvailable(bool available);
  static bool TrayAvailable();
  /** True when the title bar's close button should first ask what to do (stored choice is Ask). UI thread. */
  static bool CloseChoiceDue();
  /** Ends the app through the normal shutdown path (HandleCloseRequest(CloseSource::QuitCommand)). UI thread. */
  static void Quit();
  /**
   * Show the window if it was hidden by a close request (macOS); a no-op otherwise. A ring calls it. It shows without
   * raising or activating the app: the keyboard stays where the user is typing. UI thread.
   */
  static void ShowIfHidden();
  /** The window was hidden by a close request (macOS) and is not on screen. UI thread. */
  static bool IsHidden();
  static bool IsMaximized();

  /** Restore if minimized and raise/activate the main window (UI thread). */
  static void RaiseAndFocus();
};

} // namespace pp::dude::platform
