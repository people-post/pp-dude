#include "view/picture/PictureViewFrame.h"

#include <algorithm>
#include <cmath>
#include "view/types/Names.h"

namespace pp::dude::view {

PictureViewFrame::PictureViewFrame(const int width, const int height)
    : width_(std::max(1, width)), height_(std::max(1, height)) {}

void PictureViewFrame::SetViewport(const double width_dp, const double height_dp, const double px_per_dp) {
  viewport_w_ = std::isfinite(width_dp) ? std::max(0.0, width_dp) : 0.0;
  viewport_h_ = std::isfinite(height_dp) ? std::max(0.0, height_dp) : 0.0;
  px_per_dp_ = std::isfinite(px_per_dp) && px_per_dp > 0.0 ? px_per_dp : 1.0;
  // A hold below the fit stays (Settle takes it back); the most follows the new size.
  zoom_ = std::clamp(zoom_, std::min(1.0, std::max(kLeastHeldZoom, zoom_)), MaxZoom());
  Clamp();
}

double PictureViewFrame::FitScale() const {
  return std::min(viewport_w_ / width_, viewport_h_ / height_);
}

double PictureViewFrame::MaxZoom() const {
  const double fit = FitScale();
  if (fit <= 0.0) {
    return kMinMaxZoom;
  }
  // Two screen pixels to a picture pixel: (fit * zoom) dp a pixel = 2 / px_per_dp.
  return std::max(kMinMaxZoom, 2.0 / (px_per_dp_ * fit));
}

void PictureViewFrame::Clamp() {
  const double scale = FitScale() * zoom_;
  const double shown_w = width_ * scale;
  const double shown_h = height_ * scale;
  const double room_x = std::max(0.0, (shown_w - viewport_w_) * 0.5);
  const double room_y = std::max(0.0, (shown_h - viewport_h_) * 0.5);
  offset_x_ = std::isfinite(offset_x_) ? std::clamp(offset_x_, -room_x, room_x) : 0.0;
  offset_y_ = std::isfinite(offset_y_) ? std::clamp(offset_y_, -room_y, room_y) : 0.0;
}

void PictureViewFrame::Pan(const double dx, const double dy, const bool held) {
  if (!std::isfinite(dx) || !std::isfinite(dy)) {
    return;
  }
  offset_x_ += dx;
  if (held && !Zoomed()) {
    pull_ += dy;
  } else {
    offset_y_ += dy;
  }
  Clamp();
}

namespace {

// Below the fit a held pinch counts half: the zoom's log, and the fingers' (their scale's log), map both ways.
double FingersFromZoom(const double log_zoom) {
  return log_zoom < 0.0 ? log_zoom * 2.0 : log_zoom;
}
double ZoomFromFingers(const double log_fingers) {
  return log_fingers < 0.0 ? log_fingers * 0.5 : log_fingers;
}

} // namespace

void PictureViewFrame::ZoomAt(const double focus_x, const double focus_y, const double factor, const bool held) {
  if (!std::isfinite(focus_x) || !std::isfinite(focus_y) || !std::isfinite(factor) || factor <= 0.0) {
    return;
  }
  double zoom = 1.0;
  if (held) {
    const double fingers = FingersFromZoom(std::log(zoom_)) + std::log(factor);
    zoom = std::clamp(std::exp(ZoomFromFingers(fingers)), kLeastHeldZoom, MaxZoom());
  } else {
    zoom = std::clamp(zoom_ * factor, std::min(1.0, zoom_), MaxZoom());
  }
  const double applied = zoom / zoom_;
  // The picture's point under the focus stays under it (a pull moves the picture, and so the point, with it).
  offset_x_ = focus_x - (focus_x - offset_x_) * applied;
  offset_y_ = (focus_y - pull_) - (focus_y - pull_ - offset_y_) * applied;
  zoom_ = zoom;
  Clamp();
}

void PictureViewFrame::DoubleTap(const double focus_x, const double focus_y) {
  if (Zoomed()) {
    Fit();
    return;
  }
  ZoomAt(focus_x, focus_y, std::min(kDoubleTapZoom, MaxZoom()));
}

void PictureViewFrame::Fit() {
  zoom_ = 1.0;
  offset_x_ = 0.0;
  offset_y_ = 0.0;
  pull_ = 0.0;
}

bool PictureViewFrame::Loose() const {
  return zoom_ < 1.0 || pull_ != 0.0;
}

bool PictureViewFrame::PullCloses() const {
  return !Zoomed() && std::abs(pull_) >= kPullClosesDp;
}

bool PictureViewFrame::Settle(const double seconds) {
  if (!Loose()) {
    return false;
  }
  // About 90% of the way in 0.16 s, whatever the frame rate.
  const double keep = std::exp(-14.0 * std::clamp(std::isfinite(seconds) ? seconds : 0.0, 0.0, 0.25));
  if (zoom_ < 1.0) {
    const double zoom = 1.0 - (1.0 - zoom_) * keep;
    zoom_ = 1.0 - zoom < 1e-3 ? 1.0 : zoom;
  }
  pull_ = std::abs(pull_ * keep) < 0.25 ? 0.0 : pull_ * keep;
  Clamp();
  return Loose();
}

PictureViewFrame::Rect PictureViewFrame::Shown() const {
  const double scale = FitScale() * zoom_;
  Rect rect;
  rect.width = width_ * scale;
  rect.height = height_ * scale;
  rect.x = offset_x_ - rect.width * 0.5;
  rect.y = offset_y_ + pull_ - rect.height * 0.5;
  return rect;
}

} // namespace pp::dude::view
