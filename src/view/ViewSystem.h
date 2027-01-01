#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "view/types/Names.h"

namespace pp::dude::view {

// What the view needs from the system (docs/architecture/SRC_LAYOUT.md, "The view library"): text by key, assets,
// haptics, the platform it runs on, the system theme and window chrome; the clock is the standard library's and pp-cpp-common's civil time.
// The view declares these and defines none of them: the target `pp_dude_view_system`, which the build that links the
// view names, defines them — the app's from i18n and platform, the view's own tests a fake.

using ViewTextArgs = std::map<std::string, std::string>;

/** The user's words for catalog key `key` (the catalogs' keys, as plain strings), `args` filled in. */
std::string ViewText(std::string_view key, const ViewTextArgs& args = {});
/** A view document's body with the catalog keys it names replaced by their text. */
std::string ViewDocumentText(std::string_view body);

/** Where asset `relative` (`views/…`, `styles/…`) is, for ReadViewAsset and ViewAssetExists. */
std::string ViewAssetPath(const std::string& relative);
/** Reads the asset at `path` (from ViewAssetPath) into `out`; false when it cannot be read. */
bool ReadViewAsset(const std::string& path, std::string& out);
/** Whether the asset at `path` (from ViewAssetPath) is there. */
bool ViewAssetExists(const std::string& path);

/** A short tap felt in the hand; nothing where the device has none. Fire and forget. UI thread. */
enum class ViewHaptic {
  /** Something the user did went through (a message sent). Light. */
  Confirm,
  /** A long press took hold (its menu opened, a hold-to-talk recording started). Firmer. */
  LongPress,
  /** A line was crossed while the finger moves (into or out of hold-to-talk's cancel area). The lightest. */
  Tick,
};
void PlayViewHaptic(ViewHaptic haptic);

/** The system the app runs on (fixed for the process). */
enum class ViewPlatform {
  Desktop,
  Android,
  IOS,
};
ViewPlatform CurrentViewPlatform();
/** macOS among the desktops: its shortcuts use the command key. */
bool ViewOnMac();
inline bool ViewOnMobile() {
  return CurrentViewPlatform() != ViewPlatform::Desktop;
}
inline bool ViewOnDesktop() {
  return CurrentViewPlatform() == ViewPlatform::Desktop;
}

/**
 * The system clipboard's change count, which moves at every copy by any app, where the system keeps one (iOS): a change
 * is seen without reading the clipboard. None elsewhere. UI thread.
 */
std::optional<long> ClipboardChangeCount();

/** Whether the system's appearance is dark (the "system" appearance follows it). */
bool SystemPrefersDark();
/** The window's frame follows the theme where the system draws one (the macOS outline). */
void SetWindowFrameDark(bool dark);
/** The system's bars follow the user's appearance choice ("light", "dark", "system"; Android). */
void SetSystemAppearance(std::string_view appearance);

} // namespace pp::dude::view
