#pragma once

#include <algorithm>
#include <cmath>
#include "platform/types/Names.h"

namespace pp::dude::platform {

struct WindowSizePx {
  int width = 0;
  int height = 0;
  bool operator==(const WindowSizePx&) const = default;
};

/**
 * Window coordinates per dp: the display scale (pixels per dp, SDL_GetWindowDisplayScale) divided by the window's
 * pixel density (pixels per window coordinate, SDL_GetWindowPixelDensity). SDL's window sizes are in window
 * coordinates, which are points on macOS (density 2 on Retina, so 2 / 2 = 1) and pixels on Windows (density 1, so a
 * 150% display gives 1.5). A zero or negative density counts as 1; a bad scale as 1.
 */
inline float WindowCoordsPerDp(float display_scale, float pixel_density) {
  const float density = pixel_density > 0.f ? pixel_density : 1.f;
  const float per_dp = display_scale / density;
  return per_dp > 0.f ? per_dp : 1.f;
}

/**
 * The smallest size a desktop window may be dragged to, in window coordinates (what SDL_SetWindowMinimumSize takes):
 * about one small phone (under 768dp wide the window shows the phone layout, and that layout needs 360 x 560dp: two
 * floating call cards are 292dp tall, the Ask AI drawer in a call needs 260dp). `window_coords_per_dp` is
 * WindowCoordsPerDp(). The result never exceeds the display's usable area (`usable_*`, window coordinates;
 * <= 0: unknown, no limit), or the window could not be fitted on it.
 */
inline WindowSizePx MinWindowSizePx(float window_coords_per_dp, int usable_width = 0, int usable_height = 0) {
  constexpr int kMinWidthDp = 360;
  constexpr int kMinHeightDp = 560;
  const float scale = window_coords_per_dp > 0.f ? window_coords_per_dp : 1.f;
  WindowSizePx size{static_cast<int>(std::lround(kMinWidthDp * scale)),
                    static_cast<int>(std::lround(kMinHeightDp * scale))};
  if (usable_width > 0) {
    size.width = std::min(size.width, usable_width);
  }
  if (usable_height > 0) {
    size.height = std::min(size.height, usable_height);
  }
  return size;
}

} // namespace pp::dude::platform
