#pragma once

#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * What a mouse wheel event does to a zoomable surface: the zoom factor for `wheel_delta_y` (positive = down = out),
 * clamped per event so a fast wheel cannot jump to the limit and a trackpad's small values are a small change.
 */
double WheelZoomFactor(double wheel_delta_y);

} // namespace pp::dude::view
