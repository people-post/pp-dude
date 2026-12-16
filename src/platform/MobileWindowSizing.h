#pragma once

#include "platform/types/Names.h"

namespace pp::dude::platform {

void ResolveMobileWindowSize(int& width, int& height);

/** Refresh rate of the primary display in Hz (SDL current display mode); 0 when unknown. */
float PrimaryDisplayRefreshHz();

} // namespace pp::dude::platform
