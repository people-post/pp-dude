#include "view/touch/DoubleTap.h"

#include <algorithm>
#include <cmath>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

double Distance(const DoubleTap::Point a, const DoubleTap::Point b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

} // namespace

void DoubleTap::Reset() {
  *this = DoubleTap();
}

bool DoubleTap::OnEvent(const FingerEventKind kind, const int64_t finger_id, const double x_dp, const double y_dp,
                        const uint64_t time_ms, Point* at) {
  const Point here{x_dp, y_dp};
  const auto known = std::find(down_.begin(), down_.end(), finger_id);
  switch (kind) {
    case FingerEventKind::Down:
      if (known != down_.end()) {
        return false;
      }
      if (!down_.empty()) {
        // A second finger: a pinch, not a tap.
        candidate_ = false;
        tapped_ = false;
      } else {
        candidate_ = true;
        candidate_id_ = finger_id;
        candidate_at_ = here;
        candidate_ms_ = time_ms;
        if (tapped_ &&
            (time_ms < tapped_ms_ || time_ms - tapped_ms_ > kGapMs || Distance(here, tapped_at_) > kDoubleTapSlopDp)) {
          tapped_ = false;
        }
      }
      down_.push_back(finger_id);
      return false;
    case FingerEventKind::Move:
      if (candidate_ && finger_id == candidate_id_ && Distance(here, candidate_at_) >= kTapSlopDp) {
        candidate_ = false;
        tapped_ = false;
      }
      return false;
    case FingerEventKind::Up: {
      if (known == down_.end()) {
        return false;
      }
      down_.erase(known);
      if (!candidate_ || finger_id != candidate_id_) {
        return false;
      }
      candidate_ = false;
      const bool tap = Distance(here, candidate_at_) < kTapSlopDp && time_ms >= candidate_ms_ &&
                       time_ms - candidate_ms_ <= kTapMaxMs;
      if (!tap) {
        tapped_ = false;
        return false;
      }
      if (tapped_) {
        tapped_ = false;
        if (at) {
          *at = candidate_at_;
        }
        return true;
      }
      tapped_ = true;
      tapped_at_ = candidate_at_;
      tapped_ms_ = time_ms;
      return false;
    }
    case FingerEventKind::Cancel:
      Reset();
      return false;
  }
  return false;
}

} // namespace pp::dude::view
