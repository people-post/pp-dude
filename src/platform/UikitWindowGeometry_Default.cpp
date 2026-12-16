#include "platform/UikitWindowGeometry.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

UikitGeometryFix SyncUikitWindowGeometry(SDL_Window* /*window*/) {
  return {};
}

bool UikitViewFillsWindow(SDL_Window* /*window*/) {
  return true;
}

int WindowControlsTopInset(SDL_Window* /*window*/) {
  return 0;
}

bool IsIpadDevice() {
  return false;
}

std::string DescribeUikitWindowGeometry(SDL_Window* /*window*/) {
  return {};
}

} // namespace pp::dude::platform
