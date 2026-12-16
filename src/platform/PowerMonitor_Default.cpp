// No low-power source on this platform (Linux, Windows): PowerMonitor never reports, LowPower stays false.

#include "platform/PowerMonitor.h"
#include "platform/types/Names.h"

namespace pp::dude::platform::detail {

std::unique_ptr<IPowerMonitorBackend> CreatePowerMonitorBackend() {
  return nullptr;
}

} // namespace pp::dude::platform::detail
