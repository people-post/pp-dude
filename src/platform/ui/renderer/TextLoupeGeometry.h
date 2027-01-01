#pragma once

#include <algorithm>
#include <cmath>

#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * The text loupe's shape and place, without GL. The loupe is a capsule (its ends are half circles) that shows the text
 * under a touch magnified, above the line the touch is on. The renderer is told only the centre of that line, not its
 * height, so a body line's height is assumed for the offset.
 */
constexpr float kLoupeWidthDp = 140.f;
constexpr float kLoupeHeightDp = 48.f;
constexpr float kLoupeZoom = 1.35f;
constexpr float kLoupeAssumedLineHeightDp = 20.f;
constexpr float kLoupeGapAboveLineDp = 30.f;
// From the line's centre to the loupe's centre.
constexpr float kLoupeOffsetYDp = kLoupeAssumedLineHeightDp + kLoupeGapAboveLineDp;

struct LoupeShape {
  float half_width_px = 0.f;
  float half_height_px = 0.f;
  float corner_radius_px = 0.f;
};

struct LoupePoint {
  float x = 0.f;
  float y = 0.f;
};

// A region of the screen in pixels, [x0, x1) × [y0, y1).
struct LoupeRegion {
  int x0 = 0;
  int y0 = 0;
  int x1 = 0;
  int y1 = 0;
};

struct LoupeCapture {
  LoupeRegion region; // what is copied: inside the viewport, the texture's size when the viewport has room
  int width = 1;      // the copy's texture size: the loupe's size over the zoom
  int height = 1;
};

inline LoupeShape LoupeShapePx(const float dp_ratio) {
  LoupeShape shape;
  shape.half_width_px = kLoupeWidthDp * dp_ratio / 2.f;
  shape.half_height_px = kLoupeHeightDp * dp_ratio / 2.f;
  shape.corner_radius_px = shape.half_height_px;
  return shape;
}

/**
 * The text under the touch: the loupe's size divided by the zoom, centred on the touch. Near an edge it keeps its size
 * and moves inside the screen, so the copy is never stretched (a stretched copy from a multisampled layer fails, and
 * the loupe would be blank).
 */
inline LoupeCapture LoupeCaptureFor(const LoupePoint anchor, const float dp_ratio, const int viewport_width,
                                    const int viewport_height) {
  LoupeCapture capture;
  capture.width = std::max(1, int(std::ceil(kLoupeWidthDp * dp_ratio / kLoupeZoom)));
  capture.height = std::max(1, int(std::ceil(kLoupeHeightDp * dp_ratio / kLoupeZoom)));
  const auto inside = [](const int start, const int size, const int extent) {
    return std::clamp(start, 0, std::max(0, extent - size));
  };
  capture.region.x0 = inside(int(anchor.x) - capture.width / 2, capture.width, viewport_width);
  capture.region.y0 = inside(int(anchor.y) - capture.height / 2, capture.height, viewport_height);
  capture.region.x1 = std::min(capture.region.x0 + capture.width, std::max(0, viewport_width));
  capture.region.y1 = std::min(capture.region.y0 + capture.height, std::max(0, viewport_height));
  return capture;
}

/** A centre that keeps `half` on both sides inside [0, extent]; the middle when the extent is too small for it. */
inline float LoupeCentreInside(const float centre, const float half, const float extent) {
  if (extent <= half * 2.f) {
    return extent / 2.f;
  }
  return std::clamp(centre, half, extent - half);
}

/** Where the loupe is drawn: above the line, the whole capsule on screen. */
inline LoupePoint LoupeCentre(const LoupePoint anchor, const float dp_ratio, const int viewport_width,
                              const int viewport_height) {
  const LoupeShape shape = LoupeShapePx(dp_ratio);
  LoupePoint centre;
  centre.x = LoupeCentreInside(anchor.x, shape.half_width_px, float(viewport_width));
  centre.y = LoupeCentreInside(anchor.y - kLoupeOffsetYDp * dp_ratio, shape.half_height_px, float(viewport_height));
  return centre;
}

} // namespace pp::dude::platform
