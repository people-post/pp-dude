#include "platform/os/OsSoundOutput.h"

#include "platform/types/Names.h"

namespace pp::dude::platform::os {

bool PlaysSoundOffScreen() {
#if defined(__ANDROID__)
  return false;
#else
  return true;
#endif
}

void SetOnSoundOutputLost(std::function<void()> on_lost) {
  (void)on_lost;
}

} // namespace pp::dude::platform::os
