// Platforms without a local-network permission to ask about (everything but iOS): always Granted, no settings page.
#include "foundation/platform/LocalNetworkAccess.h"

#include "common/PbrCompat.h"
#include "common/runtime/AppRuntime.h"

#include <utility>

namespace pbr {

void ProbeLocalNetworkAccess(std::function<void(LocalNetworkAccess)> done) {
  if (!done) {
    return;
  }
  AppRuntime::PostUI([done = std::move(done)]() { done(LocalNetworkAccess::Granted); });
}

bool OpenAppSettingsPage() {
  return false;
}

} // namespace pbr
