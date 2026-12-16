#pragma once

#include "platform/types/Names.h"

struct SDL_Window;

namespace pp::dude::platform {
namespace desktop {

/**
 * Apply macOS-native rounded window corners on a borderless SDL window.
 * macOS-only (this TU is not built on Win/Linux). Requires the window to have
 * been created with SDL_WINDOW_TRANSPARENT so clipped corners stay clear rather
 * than opaque black. Pass square_corners=true when maximized / fullscreen-tiled
 * so edges meet the display cleanly.
 *
 * The same layer that clips the corners draws the 1-device-pixel outline (colour by `dark`, equal to the shell's
 * `.shell-body--framed` border; none when square), so the window's edge is one system-drawn curve. Safe to call again
 * (theme, scale or window-state change); each call also invalidates the window shadow.
 */
void ApplyMacWindowRoundedCorners(SDL_Window* window, bool square_corners, bool dark);

/**
 * macOS: bring a window hidden by the close button back when the user clicks the Dock icon (the app delegate's reopen
 * request) or activates the app again (Cmd+Tab). Idempotent; call once with the main window.
 */
void InstallShowHiddenWindowOnReopen(SDL_Window* window);
/** Stops the activation observer and forgets the window (shutdown). */
void RemoveShowHiddenWindowOnReopen();

} // namespace desktop
} // namespace pp::dude::platform
