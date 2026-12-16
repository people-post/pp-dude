#include "platform/desktop/WindowCorners.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace desktop {

bool RequestSystemRoundedCorners(SDL_Window* window) {
  (void)window;
  return false;
}

} // namespace desktop
} // namespace pp::dude::platform
