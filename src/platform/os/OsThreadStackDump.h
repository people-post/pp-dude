#pragma once

#include "platform/types/Names.h"

#include <cstddef>
#include <string>
#include <vector>

namespace pp::dude::platform::os {

/**
 * Best-effort dump of every thread's backtrace to stderr (Linux).
 * Used by lab probes when teardown hangs; no-op on other platforms.
 */
void DumpAllThreadStacks();

/**
 * The calling thread's stack, innermost first, one symbolized frame each, for diagnostics (a Debug report that names its
 * caller). Leaves out this function and the `skip` frames above it; at most `max_frames`. Empty where there is no
 * in-process backtrace (Windows, Android).
 */
std::vector<std::string> CurrentThreadStack(std::size_t skip, std::size_t max_frames);

} // namespace pp::dude::platform::os
