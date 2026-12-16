#pragma once

#include "view/avatar/AvatarCropFrame.h"
#include "view/avatar/CropFingerOwnership.h"
#include "view/avatar/CropGestureAccumulator.h"
#include "view/avatar/TwoFingerGesture.h"

#include <cstdint>
#include "view/types/Names.h"

namespace pp::dude::view {

/** Where the crop element is and how the window maps to dp, as the touch routing needs it (all absolute, in dp). */
struct CropTouchSpace {
  /** The window's size in the UI context's pixels (a finger's x / y are 0..1 of it). */
  float window_w_px = 0.0f;
  float window_h_px = 0.0f;
  /** Context pixels per dp. */
  float px_per_dp = 1.0f;
  /** The crop element's box. Its centre is the viewport circle's centre. */
  float box_x = 0.0f;
  float box_y = 0.0f;
  float box_w = 0.0f;
  float box_h = 0.0f;
};

/**
 * The avatar crop page's touch side, driven by raw finger events before the UI library sees them (which would turn
 * every finger into a mouse press; AvatarCropSdlTouch feeds it from SDL). The rule (see CropFingerOwnership for the
 * full text):
 * - a finger-down inside the element's box is owned while nothing is tracked; outside it passes (the buttons work);
 * - while any finger is tracked every new finger-down is owned wherever it lands; the first two feed the gesture;
 * - an owned finger's motion / up / cancel are swallowed (returns true), nothing else is;
 * - focus lost, minimised, going to the background clear everything; paused (a PIN pad is over the page) passes all.
 * Fingers from an indirect device (a Mac trackpad) are not touches on the picture: the feeder passes them.
 * Movement is not applied here: `Apply` sums what arrived since the last call and applies it once (the page ticks it
 * once per frame), so a two-finger twist cannot drift the scale.
 * UI thread only.
 */
class AvatarCropTouch {
public:
  /**
   * A finger went down, moved, went up or was cancelled at (`x`, `y`), 0..1 of the window. True when the event was
   * taken and the UI library must not see it.
   */
  bool OnFinger(FingerEventKind kind, int64_t finger_id, float x, float y, const CropTouchSpace& space);
  /** Forget every tracked finger and anything not applied yet. */
  void Clear();
  void SetPaused(bool paused);
  bool paused() const { return ownership_.paused(); }
  bool Tracking() const { return ownership_.Tracking(); }
  /** Applies the movement summed since the last call to `frame`; true when the frame was touched. */
  bool Apply(AvatarCropFrame& frame) { return accumulator_.ApplyTo(frame); }

private:
  CropFingerOwnership ownership_;
  TwoFingerGesture gesture_;
  CropGestureAccumulator accumulator_;
};

} // namespace pp::dude::view
