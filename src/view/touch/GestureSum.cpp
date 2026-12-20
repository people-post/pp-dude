#include "view/touch/GestureSum.h"
#include "view/types/Names.h"

namespace pp::dude::view {

void GestureSum::Add(const FingerGestureDelta& delta) {
  pending_ = true;
  sum_.pan_dx += delta.pan_dx;
  sum_.pan_dy += delta.pan_dy;
  sum_.scale *= delta.scale;
  sum_.rotation += delta.rotation;
  sum_.focus_x = delta.focus_x;
  sum_.focus_y = delta.focus_y;
}

void GestureSum::Reset() {
  *this = GestureSum();
}

std::optional<FingerGestureDelta> GestureSum::Take() {
  if (!pending_) {
    return std::nullopt;
  }
  const FingerGestureDelta sum = sum_;
  Reset();
  return sum;
}

} // namespace pp::dude::view
