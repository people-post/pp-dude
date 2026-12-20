#pragma once

#include "view/touch/DoubleTap.h"
#include "view/touch/FingerOwnership.h"
#include "view/touch/GestureSum.h"
#include "view/touch/TwoFingerGesture.h"

#include <cstdint>
#include <optional>
#include "view/types/Names.h"

namespace pp::dude::view {

/** Where the touch surface element is and how the window maps to dp, as the touch routing needs it (absolute, dp). */
struct TouchSpace {
  /** The window's size in the UI context's pixels (a finger's x / y are 0..1 of it). */
  float window_w_px = 0.0f;
  float window_h_px = 0.0f;
  /** Context pixels per dp. */
  float px_per_dp = 1.0f;
  /** The surface element's box. Gesture positions are relative to its centre. */
  float box_x = 0.0f;
  float box_y = 0.0f;
  float box_w = 0.0f;
  float box_h = 0.0f;
  /** A finger-down within this many dp of the box's left edge passes (a page's swipe back starts there). */
  float edge_pass_dp = 0.0f;
};

/**
 * The touch side of a page with a pannable, zoomable surface (the avatar crop), driven by raw finger events before the
 * UI library sees them (which would turn every finger into a mouse press; present's FeedSurfaceTouch feeds it from
 * SDL). The rule (see FingerOwnership for the full text):
 * - a finger-down inside the surface's box (less its edge strip, `edge_pass_dp`) is owned while nothing is tracked;
 *   outside it passes (the buttons work, a swipe back starts);
 * - while any finger is tracked every new finger-down is owned wherever it lands; the first two feed the gesture;
 * - an owned finger's motion / up / cancel are swallowed (returns true), nothing else is;
 * - focus lost, minimised, going to the background clear everything; paused (a PIN pad is over the page) passes all.
 * Fingers from an indirect device (a Mac trackpad) are not touches on the surface: the feeder passes them.
 * Movement is not applied here: `Take` returns what arrived since the last call, summed (the page takes it once per
 * frame), so a two-finger twist cannot drift the scale. A page that zooms on a double tap turns them on
 * (SetDoubleTaps) and takes them the same way (TakeDoubleTap); see DoubleTap for what counts.
 * UI thread only.
 */
class SurfaceTouch {
public:
  /**
   * A finger went down, moved, went up or was cancelled at (`x`, `y`), 0..1 of the window, at `time_ms` (any fixed
   * start; only double taps read it). True when the event was taken and the UI library must not see it.
   */
  bool OnFinger(FingerEventKind kind, int64_t finger_id, float x, float y, uint64_t time_ms, const TouchSpace& space);
  /** Forget every tracked finger and anything not taken yet. */
  void Clear();
  void SetPaused(bool paused);
  bool paused() const { return ownership_.paused(); }
  bool Tracking() const { return ownership_.Tracking(); }
  /** The movement summed since the last call (dp, relative to the surface's centre); nothing when there was none. */
  std::optional<FingerGestureDelta> Take() { return sum_.Take(); }
  /** Double taps are looked for (off by default). */
  void SetDoubleTaps(bool on);
  /** Where the last double tap since the last call was (dp, relative to the surface's centre); nothing if none. */
  std::optional<DoubleTap::Point> TakeDoubleTap();

private:
  FingerOwnership ownership_;
  TwoFingerGesture gesture_;
  GestureSum sum_;
  bool double_taps_ = false;
  DoubleTap double_tap_;
  std::optional<DoubleTap::Point> tapped_;
};

} // namespace pp::dude::view
