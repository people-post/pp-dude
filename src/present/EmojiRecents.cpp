#include "present/EmojiRecents.h"

#include "core/types/EmojiKey.h"
#include "present/RecentEmojis.h"

#include <memory>
#include <optional>
#include <utility>

namespace pp::dude::present {

EmojiRecentsPorts EmojiRecentsFrom(SessionStore& store) {
  // The list with the taps not yet saved; none while it matches the store's.
  auto pending = std::make_shared<std::optional<std::vector<std::string>>>();
  return {
      .load = [&store,
               pending]() { return pending->has_value() ? **pending : store.Snapshot().profile_prefs.recent_emojis; },
      .remember =
          [&store, pending](const std::string& glyph) {
            std::string key = NormalizeEmojiKey(glyph);
            if (key.empty()) {
              return key;
            }
            if (!pending->has_value()) {
              *pending = store.Snapshot().profile_prefs.recent_emojis;
            }
            TouchRecentEmoji(**pending, key);
            return key;
          },
      .flush =
          [&store, pending]() {
            if (!pending->has_value()) {
              return;
            }
            ProfilePreferences prefs = store.Snapshot().profile_prefs;
            prefs.schema_version = ProfilePreferences::kSchemaVersion;
            prefs.recent_emojis = std::move(**pending);
            pending->reset();
            (void)store.SaveProfilePrefs(prefs);
          },
  };
}

} // namespace pp::dude::present
