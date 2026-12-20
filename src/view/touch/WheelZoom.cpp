#include "view/touch/WheelZoom.h"

#include <algorithm>
#include <cmath>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {
// One wheel unit scrolls 80 dp in the UI library (Context.cpp UNIT_SCROLL_LENGTH); the zoom reads it as that many px.
constexpr double kWheelUnitPx = 80.0;
} // namespace

double WheelZoomFactor(const double wheel_delta_y) {
  if (!std::isfinite(wheel_delta_y)) {
    return 1.0;
  }
  return std::clamp(std::pow(1.0015, -wheel_delta_y * kWheelUnitPx), 0.9, 1.1);
}

} // namespace pp::dude::view
