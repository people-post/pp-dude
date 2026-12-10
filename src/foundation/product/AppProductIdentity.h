#pragma once

#include "core/base/ProductIdentity.h"
#include "foundation/product/ProductBranding.h"

#include <string>

namespace pbr {

/**
 * The names pp-cpp-core writes under this app's name (its per-user folder, log file, platform log tag, crash-dump title
 * and upgrade link). They are the ones the app shipped with, from ProductBranding.h: a change would move users' data
 * and logs.
 */
inline pp::core::ProductIdentity AppProductIdentity() {
  return {
      .dir_name = kProductSlug,
      .log_file_name = std::string(kProductSlug) + ".log",
      .log_tag = kProductLogTag,
      .crash_dump_title = std::string(kProductSlug) + " crash dump",
      .upgrade_url = kProductUpgradeUrl,
  };
}

/**
 * Hands the app's identity to pp-cpp-core. First thing in main(), before anything resolves a path (AppPaths), opens
 * the log, installs the crash handler or starts a thread.
 */
inline void InstallAppProductIdentity() {
  pp::core::SetProductIdentity(AppProductIdentity());
}

} // namespace pbr
