#pragma once

#include "config/SessionStore.h"
#include "view/EmojiRecentsPorts.h"
#include "present/types/Names.h"

namespace pp::dude::present {

/** The emoji picker's recent row from the profile prefs in `store` (which must outlive the ports). */
EmojiRecentsPorts EmojiRecentsFrom(SessionStore& store);

} // namespace pp::dude::present
