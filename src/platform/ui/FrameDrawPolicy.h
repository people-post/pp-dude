#pragma once

#include <cmath>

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

/**
 * How long the loop waits for an event, a posted task or a wake (a call's video frame) before its next turn. A frame
 * that is drawn waits until the screen's next update (`next_update_sec`: an animation, a timer, a changed model; 0:
 * at once), at most `max_wait_sec`. A frame that is not drawn has nothing to update the screen for: it waits the
 * longest, and an event, a task or a wake still ends the wait at once. Without that, a phone in the background in a
 * call ran its loop flat out (a call's screen changes every frame, and nothing presented paces it) and the system
 * stopped the app for its CPU.
 */
inline double FrameWaitSec(bool draws, double next_update_sec, double max_wait_sec) {
  if (!draws || !std::isfinite(next_update_sec) || next_update_sec > max_wait_sec) {
    return max_wait_sec;
  }
  return next_update_sec < 0.0 ? 0.0 : next_update_sec;
}

} // namespace pp::dude::platform
