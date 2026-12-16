// Platforms without a local-network permission to ask about (everything but iOS): always Granted, no settings page.
#include "platform/LocalNetworkAccess.h"

#include "platform/types/Names.h"
#include "common/runtime/AppRuntime.h"

#include <utility>

namespace pp::dude::platform {

void ProbeLocalNetworkAccess(std::function<void(LocalNetworkAccess)> done) {
  if (!done) {
    return;
  }
  AppRuntime::PostUI([done = std::move(done)]() { done(LocalNetworkAccess::Granted); });
}

bool OpenAppSettingsPage() {
  return false;
}

} // namespace pp::dude::platform
