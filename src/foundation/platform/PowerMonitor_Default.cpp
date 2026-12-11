// No low-power source on this platform (Linux, Windows): PowerMonitor never reports, LowPower stays false.

#include "foundation/platform/PowerMonitor.h"

namespace pbr::detail {

std::unique_ptr<IPowerMonitorBackend> CreatePowerMonitorBackend() {
  return nullptr;
}

} // namespace pbr::detail
