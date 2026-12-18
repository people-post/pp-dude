#pragma once

#include <cstdint>
#include "platform/types/Names.h"

namespace pp::dude::platform {

enum class TitlebarAction {
  None,
  ToggleMaximize, // maximize, or restore when already maximized
};

/**
 * What a left-button press in the custom title bar does (pure; the SDL code only carries it out).
 * Only a double press on the draggable area (not the window controls, not a resize edge) toggles maximize; a single
 * press is left to the drag.
 */
inline TitlebarAction DecideTitlebarDoubleClick(bool is_desktop, bool left_button, bool on_drag_area,
                                                bool is_double_press) {
  return (is_desktop && left_button && on_drag_area && is_double_press) ? TitlebarAction::ToggleMaximize
                                                                        : TitlebarAction::None;
}

/**
 * Counts presses the window system consumed itself (X11 starts the move on a press in a draggable region and never
 * delivers it, so SDL's own click count is not available). Two presses within kIntervalMs and kRadiusPx are a double.
 */
class DragPressTracker {
public:
  static constexpr uint32_t kIntervalMs = 500;
  static constexpr float kRadiusPx = 8.f;
  /** A real second click is never this close behind the first: X11 delivers one press as two events in the same ms. */
  static constexpr uint32_t kMinGapMs = 30;

  /** Record a press; true when it completes a double press. A completed double is consumed: a third press starts anew. */
  bool Press(uint32_t now_ms, float x, float y) {
    if (has_last_ && (now_ms - last_ms_) < kMinGapMs) {
      return false; // the same press seen twice
    }
    const float dx = x - last_x_;
    const float dy = y - last_y_;
    const bool is_double =
        has_last_ && (now_ms - last_ms_) <= kIntervalMs && dx * dx + dy * dy <= kRadiusPx * kRadiusPx;
    has_last_ = !is_double;
    last_ms_ = now_ms;
    last_x_ = x;
    last_y_ = y;
    return is_double;
  }

  void Reset() { has_last_ = false; }

private:
  bool has_last_ = false;
  uint32_t last_ms_ = 0;
  float last_x_ = 0.f;
  float last_y_ = 0.f;
};

} // namespace pp::dude::platform
