#pragma once

#include "view/touch/TwoFingerGesture.h"

#include <cstdint>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * Finds double taps in one surface's finger events (no GUI or SDL type; positions in any dp space the caller keeps
 * fixed, times in ms from any fixed start).
 * - A tap: one finger down and up with no other finger down meanwhile, moved less than kTapSlopDp from where it went
 *   down and held at most kTapMaxMs.
 * - A double tap: a second tap that goes down at most kGapMs after the first lifted and within kDoubleTapSlopDp of
 *   where the first went down. It is reported where the second tap went down; a third tap starts afresh.
 * - A second finger, a drag, a long press or Cancel / Reset() forgets the tap so far.
 */
class DoubleTap {
public:
  static constexpr double kTapSlopDp = 10.0;
  static constexpr uint64_t kTapMaxMs = 300;
  static constexpr uint64_t kGapMs = 300;
  static constexpr double kDoubleTapSlopDp = 32.0;

  struct Point {
    double x = 0.0;
    double y = 0.0;
  };

  /** True when this event ends a double tap; `at` then says where. */
  bool OnEvent(FingerEventKind kind, int64_t finger_id, double x_dp, double y_dp, uint64_t time_ms, Point* at);
  void Reset();

private:
  std::vector<int64_t> down_;
  /** The finger down now may be a tap. */
  bool candidate_ = false;
  int64_t candidate_id_ = 0;
  Point candidate_at_;
  uint64_t candidate_ms_ = 0;
  /** A tap ended and a second may follow. */
  bool tapped_ = false;
  Point tapped_at_;
  uint64_t tapped_ms_ = 0;
};

} // namespace pp::dude::view
