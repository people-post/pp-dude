#pragma once

#include "platform/types/Names.h"

namespace pp::dude::platform::os {

/**
 * A write to a pipe or socket whose other end is gone fails with an error, instead of ending the app by SIGPIPE. For the
 * whole process, once at startup. Nothing on Windows, which has no such signal.
 */
void IgnoreBrokenPipeSignal();

} // namespace pp::dude::platform::os
