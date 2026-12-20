#include "view/touch/SurfaceTouch.h"
#include "view/types/Names.h"

namespace pp::dude::view {

bool SurfaceTouch::OnFinger(const FingerEventKind kind, const int64_t id, const float x, const float y,
                            const uint64_t time_ms, const TouchSpace& space) {
  const float ratio = space.px_per_dp > 0.0f ? space.px_per_dp : 1.0f;
  const double x_dp = static_cast<double>(x) * space.window_w_px / ratio;
  const double y_dp = static_cast<double>(y) * space.window_h_px / ratio;
  const bool inside = x_dp >= space.box_x + space.edge_pass_dp && x_dp < space.box_x + space.box_w &&
                      y_dp >= space.box_y && y_dp < space.box_y + space.box_h;
  const FingerRoute route = ownership_.OnFinger(kind, id, inside);
  if (kind == FingerEventKind::Cancel) {
    // The ownership forgot every finger (owned or not): the gesture and the movement not taken yet go with them.
    gesture_.Reset();
    sum_.Reset();
    double_tap_.Reset();
    return route == FingerRoute::Own;
  }
  if (route == FingerRoute::Pass) {
    return false;
  }
  // Relative to the surface's centre (for the crop, the circle's centre: the space AvatarCropFrame works in).
  const double rel_x = x_dp - (space.box_x + space.box_w * 0.5);
  const double rel_y = y_dp - (space.box_y + space.box_h * 0.5);
  const FingerGestureDelta delta = gesture_.OnEvent(id, rel_x, rel_y, kind);
  if (kind == FingerEventKind::Move) {
    sum_.Add(delta);
  }
  DoubleTap::Point at;
  if (double_taps_ && double_tap_.OnEvent(kind, id, rel_x, rel_y, time_ms, &at)) {
    tapped_ = at;
  }
  return true;
}

void SurfaceTouch::Clear() {
  ownership_.Clear();
  gesture_.Reset();
  sum_.Reset();
  double_tap_.Reset();
  tapped_.reset();
}

void SurfaceTouch::SetPaused(const bool paused) {
  ownership_.SetPaused(paused);
  if (paused) {
    gesture_.Reset();
    sum_.Reset();
    double_tap_.Reset();
    tapped_.reset();
  }
}

void SurfaceTouch::SetDoubleTaps(const bool on) {
  double_taps_ = on;
  double_tap_.Reset();
  tapped_.reset();
}

std::optional<DoubleTap::Point> SurfaceTouch::TakeDoubleTap() {
  std::optional<DoubleTap::Point> at = tapped_;
  tapped_.reset();
  return at;
}

} // namespace pp::dude::view
