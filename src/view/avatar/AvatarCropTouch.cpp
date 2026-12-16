#include "view/avatar/AvatarCropTouch.h"
#include "view/types/Names.h"

namespace pp::dude::view {

bool AvatarCropTouch::OnFinger(const FingerEventKind kind, const int64_t id, const float x, const float y,
                               const CropTouchSpace& space) {
  const float ratio = space.px_per_dp > 0.0f ? space.px_per_dp : 1.0f;
  const double x_dp = static_cast<double>(x) * space.window_w_px / ratio;
  const double y_dp = static_cast<double>(y) * space.window_h_px / ratio;
  const bool inside = x_dp >= space.box_x && x_dp < space.box_x + space.box_w && y_dp >= space.box_y &&
                      y_dp < space.box_y + space.box_h;
  const CropFingerRoute route = ownership_.OnFinger(kind, id, inside);
  if (kind == FingerEventKind::Cancel) {
    // The ownership forgot every finger (owned or not): the gesture and the unapplied movement go with them.
    gesture_.Reset();
    accumulator_.Reset();
    return route == CropFingerRoute::Own;
  }
  if (route == CropFingerRoute::Pass) {
    return false;
  }
  // Relative to the circle's centre, the space AvatarCropFrame works in.
  const double rel_x = x_dp - (space.box_x + space.box_w * 0.5);
  const double rel_y = y_dp - (space.box_y + space.box_h * 0.5);
  const FingerGestureDelta delta = gesture_.OnEvent(id, rel_x, rel_y, kind);
  if (kind == FingerEventKind::Move) {
    accumulator_.Add(delta);
  }
  return true;
}

void AvatarCropTouch::Clear() {
  ownership_.Clear();
  gesture_.Reset();
  accumulator_.Reset();
}

void AvatarCropTouch::SetPaused(const bool paused) {
  ownership_.SetPaused(paused);
  if (paused) {
    gesture_.Reset();
    accumulator_.Reset();
  }
}

} // namespace pp::dude::view
