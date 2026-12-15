#pragma once

namespace pbr {

/** Where a request to close the window came from. */
enum class CloseSource {
  TitlebarButton, // the close button the app draws in its own title bar
  SystemCloseRequest, // the window system asked: Alt+F4, the taskbar's "Close window", Cmd+W (SDL_EVENT_WINDOW_CLOSE_REQUESTED)
  QuitCommand, // the app was told to quit: Cmd+Q, the app menu's Quit, a system shutdown (SDL_EVENT_QUIT)
};

enum class CloseAction {
  Quit,     // end the app
  Hide,     // take the window off screen; the app keeps running (macOS: the Dock icon brings it back)
  Minimize, // minimize to the taskbar; the app keeps running
};

/**
 * What a close request does (pure; the SDL code only carries it out).
 * - Phones: always Quit (they have no window to close; unchanged).
 * - macOS: the title-bar button and a system close request hide the window (the app keeps ringing and receiving; the
 *   Dock icon shows it again). Cmd+Q and the app menu's Quit still quit. While a call is on (ringing in, ringing out,
 *   connecting, in call) the window is minimized instead: macOS has no system call UI, so a hidden window would leave
 *   nothing on screen that can answer or hang up; a minimized one is in the Dock and one click restores it.
 * - Windows / Linux: there is no tray icon, so a hidden window could not come back. The title-bar button minimizes to
 *   the taskbar (the shell explains this once, ShouldShowCloseNotice). Alt+F4 and the taskbar's "Close window" are
 *   deliberate and quit, as does a quit command (Ctrl+Q, Settings → Help → Quit).
 */
inline CloseAction DecideCloseAction(bool is_desktop, bool is_macos, CloseSource source, bool call_active) {
  if (!is_desktop || source == CloseSource::QuitCommand) {
    return CloseAction::Quit;
  }
  if (is_macos) {
    return call_active ? CloseAction::Minimize : CloseAction::Hide;
  }
  return source == CloseSource::TitlebarButton ? CloseAction::Minimize : CloseAction::Quit;
}

/** The close notice exists where the title-bar button minimizes instead of quitting: desktop Windows and Linux. */
inline bool CloseNoticeApplies(bool is_desktop, bool is_macos) {
  return is_desktop && !is_macos;
}

/** True when this close request should first explain that the app keeps running (once, until dismissed). */
inline bool ShouldShowCloseNotice(bool is_desktop, bool is_macos, CloseSource source, bool call_active,
                                  bool notice_dismissed) {
  return !notice_dismissed && CloseNoticeApplies(is_desktop, is_macos) &&
         DecideCloseAction(is_desktop, is_macos, source, call_active) == CloseAction::Minimize;
}

} // namespace pbr
