#include "foundation/platform/OneShotSound.h"

namespace pbr {

OneShotSoundRoute CurrentOneShotSoundRoute() {
  return OneShotSoundRoute::None;
}

bool PlaySystemSoundOnce(const std::string& path) {
  (void)path;
  return false;
}

} // namespace pbr
