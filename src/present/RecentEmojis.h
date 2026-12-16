#pragma once

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The recently used emojis after `glyph` was picked: it moves to the front (by its emoji key, so a skin-tone or
 * variant form counts once), the list keeps EmojiCatalog::kRecentCap, and an empty key changes nothing.
 */
void TouchRecentEmoji(std::vector<std::string>& recent, const std::string& glyph);

} // namespace pp::dude::present
