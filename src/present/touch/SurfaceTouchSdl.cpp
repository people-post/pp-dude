#include "present/touch/SurfaceTouchSdl.h"
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {
bool IsIndirectDevice(const SDL_TouchID touch) {
  if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0) {
    return false; // no touch devices are known before the video system starts (a test, or teardown)
  }
  const SDL_TouchDeviceType type = SDL_GetTouchDeviceType(touch);
  return type == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE || type == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE;
}
} // namespace

bool FeedSurfaceTouch(SurfaceTouch& touch, const SDL_Event& event, const TouchSpace& space) {
  FingerEventKind kind;
  switch (event.type) {
    case SDL_EVENT_FINGER_DOWN:
      kind = FingerEventKind::Down;
      break;
    case SDL_EVENT_FINGER_MOTION:
      kind = FingerEventKind::Move;
      break;
    case SDL_EVENT_FINGER_UP:
      kind = FingerEventKind::Up;
      break;
    case SDL_EVENT_FINGER_CANCELED:
      kind = FingerEventKind::Cancel;
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
      touch.Clear();
      return false;
    default:
      return false;
  }
  const SDL_TouchFingerEvent& finger = event.tfinger;
  if (IsIndirectDevice(finger.touchID)) {
    return false;
  }
  // SDL timestamps are ns since SDL started.
  return touch.OnFinger(kind, static_cast<int64_t>(finger.fingerID), finger.x, finger.y, finger.timestamp / 1000000u,
                        space);
}

} // namespace pp::dude::present
