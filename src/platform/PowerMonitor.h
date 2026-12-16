#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include "platform/types/Names.h"

namespace pp::dude::platform {

namespace detail {
class IPowerMonitorBackend;
}

/**
 * The operating system's low-power mode (iOS and macOS Low Power Mode, Android Battery Saver): its state and its
 * changes, for the device's traffic policy (pp-specs traffic-classes TC013: Background waits while it is on). Backends:
 * Darwin `NSProcessInfo` (its power-state notification), Android `PowerManager` (ACTION_POWER_SAVE_MODE_CHANGED); none
 * elsewhere (never on).
 *
 * The first state a backend reports reaches the listener; afterwards only changes. The listener runs on a backend
 * thread: post to the owner before touching state, and never call `Stop` from it.
 */
class PowerMonitor {
public:
  using Listener = std::function<void(bool low_power)>;

  /** `with_os_backend` false: no OS source — tests feed states through `OnLowPower`. */
  explicit PowerMonitor(bool with_os_backend = true);
  ~PowerMonitor();
  PowerMonitor(const PowerMonitor&) = delete;
  PowerMonitor& operator=(const PowerMonitor&) = delete;

  /** Starts the OS source. False when the platform has none (events never come; LowPower stays false). */
  bool Start(Listener listener);
  /** No listener call is running or will run once this returns. Idempotent. */
  void Stop();

  bool LowPower() const;
  /** A state from the backend (or a test): reported when it is the first, or a change. */
  void OnLowPower(bool low_power);

private:
  std::unique_ptr<detail::IPowerMonitorBackend> backend_;
  std::mutex listener_mu_;
  Listener listener_;
  mutable std::mutex state_mu_;
  bool running_ = false;
  bool have_state_ = false;
  bool low_power_ = false;
};

namespace detail {

/** Private to foundation/platform: the per-OS source behind PowerMonitor. */
class IPowerMonitorBackend {
public:
  using StateSink = std::function<void(bool low_power)>;
  virtual ~IPowerMonitorBackend() = default;
  /** Report the current state soon after starting, then whenever it changes. */
  virtual bool Start(StateSink sink) = 0;
  /** No `sink` call is running or will run once this returns. */
  virtual void Stop() = 0;
};

/** The platform's backend (PowerMonitor_<Os>); null when the platform has none. */
std::unique_ptr<IPowerMonitorBackend> CreatePowerMonitorBackend();

} // namespace detail

} // namespace pp::dude::platform
