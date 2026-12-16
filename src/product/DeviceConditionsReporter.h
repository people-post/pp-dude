#pragma once
#include "mesh/host/DeviceTrafficPolicy.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include "product/types/Names.h"

namespace pp::dude::product {

/**
 * What the device is under, for its traffic policy (pp-specs traffic-classes TC013, phase 6): the network's cost (the
 * network monitor's `expensive`: metered, or the system's low-data mode), the operating system's low-power mode, the
 * app's lifecycle and stay-connected mode. Each input comes from its own source, on its own thread; on every change
 * the whole conditions go to `tell` (the mesh's MeshHost::SetDeviceConditions), once per change. Thread-safe; `tell`
 * runs outside its lock.
 */
class DeviceConditionsReporter {
public:
  using Tell = std::function<void(const mesh::MeshDeviceConditions&)>;

  explicit DeviceConditionsReporter(Tell tell) : tell_(std::move(tell)) {}

  void OnMetered(bool metered);
  void OnLowPower(bool low_power);
  /** The app's lifecycle: in the background, and whether the person asked to stay connected there. */
  void OnLifecycle(bool background, bool stay_connected);
  mesh::MeshDeviceConditions Conditions() const;

private:
  /** Apply `change` to the conditions; tells them when they changed. */
  void Update(const std::function<void(mesh::MeshDeviceConditions&)>& change);

  const Tell tell_;
  mutable std::mutex mu_;
  mesh::MeshDeviceConditions conditions_;
  bool told_ = false;
};

} // namespace pp::dude::product
