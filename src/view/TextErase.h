#pragma once

#include <ui/base/StringUtilities.h>

#include <string>
#include <string_view>

namespace pp::dude::view {

/** `text` without its last character as a reader sees it: a whole emoji (skin tones, families, flags, keycaps). */
inline std::string WithoutLastCharacter(const std::string_view text) {
  const char* begin = text.data();
  const char* cut = ui::StringUtilities::SeekBackwardGraphemeCluster(begin + text.size(), begin);
  return std::string(text.substr(0, static_cast<size_t>(cut - begin)));
}

} // namespace pp::dude::view
