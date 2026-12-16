#include "present/EmojiRecents.h"

#include "core/types/EmojiKey.h"
#include "present/RecentEmojis.h"

namespace pp::dude::present {

EmojiRecentsPorts EmojiRecentsFrom(SessionStore& store) {
  return {
      .load = [&store]() { return store.Snapshot().profile_prefs.recent_emojis; },
      .remember =
          [&store](const std::string& glyph) {
            std::string key = NormalizeEmojiKey(glyph);
            if (key.empty()) {
              return key;
            }
            ProfilePreferences prefs = store.Snapshot().profile_prefs;
            prefs.schema_version = ProfilePreferences::kSchemaVersion;
            TouchRecentEmoji(prefs.recent_emojis, key);
            (void)store.SaveProfilePrefs(prefs);
            return key;
          },
  };
}

} // namespace pp::dude::present
