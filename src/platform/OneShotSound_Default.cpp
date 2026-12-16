#include "platform/OneShotSound.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

OneShotSoundRoute CurrentOneShotSoundRoute() {
  return OneShotSoundRoute::SharedSpeaker;
}

bool PlaySystemSoundOnce(const std::string& path) {
  (void)path;
  return false;
}

} // namespace pp::dude::platform
