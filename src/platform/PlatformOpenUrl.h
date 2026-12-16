#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** Open an https/http URL in the platform browser / handler. Returns false on failure. */
bool PlatformOpenUrl(const std::string& url);

} // namespace pp::dude::platform
