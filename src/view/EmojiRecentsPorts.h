#pragma once

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * The emoji picker's "Recent" row: its owner keeps the list. Unbound: no recent row, picks pass through as tapped.
 * A tap is remembered in memory and kept by `flush` (the picker's close, the app's move to the background): the emoji
 * keyboard takes tap after tap, and saving the preferences on each one held every tap up.
 */
struct EmojiRecentsPorts {
  /** The recent emoji keys, newest first (taps not yet flushed included). */
  std::function<std::vector<std::string>()> load;
  /** Records a tapped glyph as the newest and returns its key (what the pick hands on); "" ignores the tap. */
  std::function<std::string(const std::string& glyph)> remember;
  /** Keeps the taps remembered since the last flush; nothing to keep, nothing done. */
  std::function<void()> flush;
};

} // namespace pp::dude::view
