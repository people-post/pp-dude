#include "platform/TouchFingers.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_touch.h>

namespace pp::dude::platform {

std::vector<uint64_t> TouchScreenFingersDown() {
  std::vector<uint64_t> ids;
  int devices = 0;
  SDL_TouchID* touch = SDL_GetTouchDevices(&devices);
  for (int i = 0; touch && i < devices; ++i) {
    if (SDL_GetTouchDeviceType(touch[i]) != SDL_TOUCH_DEVICE_DIRECT) {
      continue;
    }
    int count = 0;
    SDL_Finger** fingers = SDL_GetTouchFingers(touch[i], &count);
    for (int j = 0; fingers && j < count; ++j) {
      ids.push_back(fingers[j]->id);
    }
    SDL_free(fingers);
  }
  SDL_free(touch);
  return ids;
}

} // namespace pp::dude::platform
