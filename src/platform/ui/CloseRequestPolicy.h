#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** Where a request to close the window came from. */
enum class CloseSource {
  TitlebarButton, // the close button the app draws in its own title bar
  SystemCloseRequest, // the window system asked: Alt+F4, the taskbar's "Close window", Cmd+W (SDL_EVENT_WINDOW_CLOSE_REQUESTED)
  QuitCommand, // the app was told to quit: Cmd+Q, the app menu's Quit, a system shutdown (SDL_EVENT_QUIT)
};

enum class CloseAction {
  Quit,     // end the app
  Hide,     // take the window off screen; the app keeps running (the Dock icon / the tray icon brings it back)
  Minimize, // minimize to the taskbar; the app keeps running
};

/** What the user chose for the title-bar close button on Windows / Linux (machine.json `close_action`). */
enum class CloseChoice {
  Ask,        // ask on each press (the default)
  Background, // keep running: into the tray, or the taskbar when there is no tray
  Quit,
};

inline CloseChoice CloseChoiceFromId(const std::string& id) {
  if (id == "background") {
    return CloseChoice::Background;
  }
  return id == "quit" ? CloseChoice::Quit : CloseChoice::Ask;
}

inline const char* CloseChoiceId(CloseChoice choice) {
  switch (choice) {
    case CloseChoice::Background:
      return "background";
    case CloseChoice::Quit:
      return "quit";
    case CloseChoice::Ask:
      break;
  }
  return "ask";
}

/**
 * What a close request does (pure; the SDL code only carries it out).
 * - Phones: always Quit (they have no window to close; unchanged).
 * - macOS: the title-bar button and a system close request hide the window (the app keeps ringing and receiving; the
 *   Dock icon shows it again). Cmd+Q and the app menu's Quit still quit. While a call is on (ringing in, ringing out,
 *   connecting, in call) the window is minimized instead: macOS has no system call UI, so a hidden window would leave
 *   nothing on screen that can answer or hang up; a minimized one is in the Dock and one click restores it.
 * - Windows / Linux: the title-bar button follows the stored choice: Quit quits; otherwise the window is hidden into
 *   the tray when there is one (minimized instead during a call, as on macOS) and minimized to the taskbar when there
 *   is none (Ask is decided by the shell first, ShouldAskCloseChoice; this is what it falls back to). Alt+F4 and
 *   the taskbar's "Close window" are deliberate and quit, as does a quit command (Ctrl+Q, Settings → Help → Quit, the
 *   tray's Quit).
 */
inline CloseAction DecideCloseAction(bool is_desktop, bool is_macos, CloseSource source, bool call_active,
                                     bool tray_available = false, CloseChoice choice = CloseChoice::Ask) {
  if (!is_desktop || source == CloseSource::QuitCommand) {
    return CloseAction::Quit;
  }
  if (is_macos) {
    return call_active ? CloseAction::Minimize : CloseAction::Hide;
  }
  if (source != CloseSource::TitlebarButton || choice == CloseChoice::Quit) {
    return CloseAction::Quit;
  }
  return tray_available && !call_active ? CloseAction::Hide : CloseAction::Minimize;
}

/** The close choice exists where the title-bar button does not simply quit: desktop Windows and Linux. */
inline bool CloseChoiceApplies(bool is_desktop, bool is_macos) {
  return is_desktop && !is_macos;
}

/** True when this close request should first ask what to do (the title-bar button, choice not remembered). */
inline bool ShouldAskCloseChoice(bool is_desktop, bool is_macos, CloseSource source, CloseChoice choice) {
  return choice == CloseChoice::Ask && CloseChoiceApplies(is_desktop, is_macos) &&
         source == CloseSource::TitlebarButton;
}

} // namespace pp::dude::platform
