#ifndef PP_BROWSER_WINDOW_ICON_H
#define PP_BROWSER_WINDOW_ICON_H

#include <string>
#include "platform/types/Names.h"

struct SDL_Window;

namespace pp::dude::platform {

bool SetWindowIconFromAsset(SDL_Window* window, const std::string& relative_asset_path);

} // namespace pp::dude::platform

#endif // PP_BROWSER_WINDOW_ICON_H
