#pragma once

#include "messaging/types/ActionNotice.h"

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** What the user reads after a local action (a toast), in their language. */
std::string ActionNoticeText(const ActionNotice& notice);

} // namespace pp::dude::present
