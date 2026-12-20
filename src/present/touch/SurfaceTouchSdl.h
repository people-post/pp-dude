#pragma once

#include "view/touch/SurfaceTouch.h"

#include <SDL3/SDL.h>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Feeds a page's surface touch (the avatar crop) from a raw SDL event (SdlAppEvents::PreProcess, before the UI library). Finger
 * events from a touch screen go to the touch; an indirect device's (a Mac trackpad) pass; focus lost, minimised and
 * going to the background clear it and pass. True when the event was taken and the UI library must not see it.
 */
bool FeedSurfaceTouch(SurfaceTouch& touch, const SDL_Event& event, const TouchSpace& space);

} // namespace pp::dude::present
