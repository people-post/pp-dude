#include "platform/PlatformShareFile.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

// No file share sheet here: a computer saves a received file with "Save as" instead.
bool PlatformCanShareFile() {
  return false;
}

bool PlatformShareFile(SDL_Window* /*window*/, const std::string& /*path*/, const std::string& /*mime*/,
                       ShareAnchor /*anchor*/) {
  return false;
}

} // namespace pp::dude::platform
