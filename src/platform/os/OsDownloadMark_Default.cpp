#include "platform/os/OsDownloadMark.h"

#include "platform/types/Names.h"

namespace pp::dude::platform::os {

// No provenance mark on this platform.
Roe<void> MarkFileAsDownloaded(const std::string& /*path*/) {
  return {};
}

} // namespace pp::dude::platform::os
