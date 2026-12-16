#pragma once

#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * Whether the main loop may draw this frame (B127). On phones the loop keeps running in the
 * background, but the GL surface is not usable there (Android: SDL backs the context up on pause;
 * iOS: GL is not allowed once the app resigns active): no GL call until the foreground. SDL maps
 * iOS willResignActive to WILL_ENTER_BACKGROUND, so a pulled-down notification center counts too.
 * A desktop window that is hidden (macOS: the close button) draws nothing either, the same way: events and posted
 * tasks go on, only the drawing waits; the first frame after it is shown again draws at once.
 * Desktops otherwise keep their own paths.
 */
inline bool ShouldDrawFrame(bool is_mobile, bool is_foreground, bool window_hidden = false) {
  return (!is_mobile || is_foreground) && !window_hidden;
}

} // namespace pp::dude::platform
