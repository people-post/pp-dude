#pragma once

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/** The emoji picker's "Recent" row: its owner keeps the list. Unbound: no recent row, picks pass through as tapped. */
struct EmojiRecentsPorts {
  /** The recent emoji keys, newest first. */
  std::function<std::vector<std::string>()> load;
  /** Records a tapped glyph as the newest and returns its key (what the pick hands on); "" ignores the tap. */
  std::function<std::string(const std::string& glyph)> remember;
};

} // namespace pp::dude::view
