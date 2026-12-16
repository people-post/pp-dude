#pragma once

#include "view/avatar/AvatarCropTouch.h"

#include <SDL3/SDL.h>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Feeds the crop page's touch side from a raw SDL event (SdlAppEvents::PreProcess, before the UI library). Finger
 * events from a touch screen go to the touch; an indirect device's (a Mac trackpad) pass; focus lost, minimised and
 * going to the background clear it and pass. True when the event was taken and the UI library must not see it.
 */
bool FeedAvatarCropTouch(AvatarCropTouch& touch, const SDL_Event& event, const CropTouchSpace& space);

} // namespace pp::dude::present
