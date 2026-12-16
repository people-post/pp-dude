#pragma once

#include <string>
#include "view/types/Names.h"

namespace pp::dude::view {

/** Puts `text` on the system clipboard through the UI library's system interface; false when there is none (a test
 *  without one, or teardown). */
bool CopyToClipboard(const std::string& text);

} // namespace pp::dude::view
