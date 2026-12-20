#pragma once

#include "view/touch/TwoFingerGesture.h"

#include <optional>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * Sums the finger deltas that arrive between two frames so the page applies them once (PLAN-avatar-edit item 9).
 * SDL reports one finger per event, so a pure two-finger twist reaches TwoFingerGesture as "finger A moved, then finger
 * B moved": each step alone changes the fingers' distance, and applying the steps one by one lets a clamp at the
 * smallest (or largest) scale swallow the first half and keep the second, so the picture drifts in size. The per-step
 * ratios multiply to the true ratio (d_end / d_start, 1 for a twist), so the sum is exact: pans add up, scales
 * multiply, turns add up, the focus is the last one. The page applies the sum as the gesture header says: `Pan`, then
 * `Pinch` when `HasPinch()`.
 */
class GestureSum {
public:
  void Add(const FingerGestureDelta& delta);
  bool Pending() const { return pending_; }
  void Reset();
  /** What was added since the last call, and clears it; nothing when nothing is pending. */
  std::optional<FingerGestureDelta> Take();

private:
  bool pending_ = false;
  FingerGestureDelta sum_;
};

} // namespace pp::dude::view
