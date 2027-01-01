#pragma once

#include <optional>
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

/**
 * The general pasteboard's change count (iOS UIPasteboard.changeCount): it moves at every copy, by any app, and asking
 * for it does not read the pasteboard, so it asks the person nothing. None where the system keeps no such count. UI
 * thread.
 */
std::optional<long> ClipboardChangeCount();

} // namespace pp::dude::platform::os
