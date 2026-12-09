#pragma once

#include <algorithm>
#include <cmath>

namespace pbr {

struct WindowSizePx {
  int width = 0;
  int height = 0;
  bool operator==(const WindowSizePx&) const = default;
};

/**
 * The smallest size a desktop window may be dragged to: about one small phone (under 768dp wide the window shows the
 * phone layout, and that layout needs this much room: two floating call cards are 292dp tall, the Ask AI drawer in a
 * call needs 260dp). SDL3 sizes are in the window's own units, so the dp minimum follows the window's display scale
 * (1.0 on macOS points, 1.5 / 2.0 on a scaled Windows display). Never larger than the display's usable area
 * (`usable_*` <= 0: unknown, no limit), or the window could not be fitted on it.
 */
inline WindowSizePx MinWindowSizePx(float display_scale, int usable_width = 0, int usable_height = 0) {
  constexpr int kMinWidthDp = 360;
  constexpr int kMinHeightDp = 560;
  const float scale = display_scale > 0.f ? display_scale : 1.f;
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

} // namespace pbr
