#include "platform/PlatformShare.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

bool PlatformShareText(SDL_Window* /*window*/, const std::string& /*text*/, ShareAnchor /*anchor*/) {
  return false;
}

bool PlatformCanShareText() {
  return false;
}

bool PlatformSystemModalUp(SDL_Window* /*window*/) {
  return false;
}

} // namespace pp::dude::platform
