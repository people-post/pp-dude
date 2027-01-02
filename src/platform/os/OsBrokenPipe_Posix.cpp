#if !defined(_WIN32)

#include "platform/os/OsBrokenPipe.h"

#include <signal.h>
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

void IgnoreBrokenPipeSignal() {
  signal(SIGPIPE, SIG_IGN);
}

} // namespace pp::dude::platform::os

#endif
