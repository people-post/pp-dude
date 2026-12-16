
#include "platform/types/Names.h"
#ifndef PP_BROWSER_PRODUCT_BRANDING_H
#define PP_BROWSER_PRODUCT_BRANDING_H

#ifndef PP_APP_DIR_NAME
#error "PP_APP_DIR_NAME is set by CMake (cmake/ProductBranding.cmake)"
#endif

namespace pp::dude::platform {

// PP = user-visible product name. pp-browser = internal slug (IDs, logs,
// artifacts, protocols). See docs/ui/PRODUCT_BRANDING.md.
inline constexpr const char* kProductName = "PP";
inline constexpr const char* kProductTagline = "The internet, rendered for you.";
inline constexpr const char* kProductSlug = "pp-browser";
/** Per-user config/data folder, and the Linux package's share/<name>/assets. */
inline constexpr const char* kProductDirName = PP_APP_DIR_NAME;
/** Logcat / os_log tag and other dev-facing labels (not the marketing name); pp-cpp-core's log_tag too
 * (AppProductIdentity.h). */
inline constexpr const char* kProductLogTag = kProductSlug;
/** Where the app offers an upgrade: the repository's releases page (the old pp-browser URL redirects there). */
inline constexpr const char* kProductUpgradeUrl = "https://github.com/people-post/pp-dude/releases";
/** macOS/iOS .app folder and bundle executable name (matches kProductName). */
inline constexpr const char* kProductBundleName = "PP";
/** Windows AppUserModelID (aligns with macOS bundle id). */
inline constexpr const char* kProductAumid = "dev.pp-browser.app";
inline constexpr const char* kAppIconAsset = "branding/app-icon.png";

} // namespace pp::dude::platform

#endif // PP_BROWSER_PRODUCT_BRANDING_H
