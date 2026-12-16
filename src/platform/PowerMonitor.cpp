#include "platform/PowerMonitor.h"

#include <utility>
#include "platform/types/Names.h"

namespace pp::dude::platform {

PowerMonitor::PowerMonitor(const bool with_os_backend)
    : backend_(with_os_backend ? detail::CreatePowerMonitorBackend() : nullptr) {}

PowerMonitor::~PowerMonitor() {
  Stop();
}

bool PowerMonitor::Start(Listener listener) {
  {
    std::lock_guard lock(listener_mu_);
    listener_ = std::move(listener);
  }
  {
    std::lock_guard lock(state_mu_);
    running_ = true;
  }
  return backend_ && backend_->Start([this](const bool low_power) { OnLowPower(low_power); });
}

void PowerMonitor::Stop() {
  if (backend_) {
    backend_->Stop();
  }
  {
    std::lock_guard lock(state_mu_);
    running_ = false;
  }
  std::lock_guard lock(listener_mu_); // waits out a listener call in flight
  listener_ = nullptr;
}

bool PowerMonitor::LowPower() const {
  std::lock_guard lock(state_mu_);
  return low_power_;
}

void PowerMonitor::OnLowPower(const bool low_power) {
  std::lock_guard listener_lock(listener_mu_);
  {
    std::lock_guard lock(state_mu_);
    if (!running_ || (have_state_ && low_power_ == low_power)) {
      return;
    }
    have_state_ = true;
    low_power_ = low_power;
  }
  if (listener_) {
    listener_(low_power);
  }
}

} // namespace pp::dude::platform
