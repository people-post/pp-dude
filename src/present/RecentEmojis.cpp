#include "present/RecentEmojis.h"

#include "core/types/EmojiKey.h"
#include "view/EmojiCatalog.h"

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {

void TouchRecentEmoji(std::vector<std::string>& recent, const std::string& glyph) {
  const std::string key = NormalizeEmojiKey(glyph);
  if (key.empty()) {
    return;
  }
  recent.erase(
      std::remove_if(recent.begin(), recent.end(), [&](const std::string& e) { return NormalizeEmojiKey(e) == key; }),
      recent.end());
  recent.insert(recent.begin(), key);
  if (recent.size() > EmojiCatalog::kRecentCap) {
    recent.resize(EmojiCatalog::kRecentCap);
  }
}

} // namespace pp::dude::present
