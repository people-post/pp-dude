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
  zoom_ = std::clamp(zoom_, 1.0, MaxZoom());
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

void PictureViewFrame::Pan(const double dx, const double dy) {
  if (!std::isfinite(dx) || !std::isfinite(dy)) {
    return;
  }
  offset_x_ += dx;
  offset_y_ += dy;
  Clamp();
}

void PictureViewFrame::ZoomAt(const double focus_x, const double focus_y, const double factor) {
  if (!std::isfinite(focus_x) || !std::isfinite(focus_y) || !std::isfinite(factor) || factor <= 0.0) {
    return;
  }
  const double zoom = std::clamp(zoom_ * factor, 1.0, MaxZoom());
  const double applied = zoom / zoom_;
  // The picture's point under the focus stays under it.
  offset_x_ = focus_x - (focus_x - offset_x_) * applied;
  offset_y_ = focus_y - (focus_y - offset_y_) * applied;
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
}

PictureViewFrame::Rect PictureViewFrame::Shown() const {
  const double scale = FitScale() * zoom_;
  Rect rect;
  rect.width = width_ * scale;
  rect.height = height_ * scale;
  rect.x = offset_x_ - rect.width * 0.5;
  rect.y = offset_y_ - rect.height * 0.5;
  return rect;
}

} // namespace pp::dude::view
