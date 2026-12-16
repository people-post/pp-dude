#include "product/DeviceConditionsReporter.h"
#include "product/types/Names.h"

namespace pp::dude::product {

void DeviceConditionsReporter::OnMetered(const bool metered) {
  Update([metered](mesh::MeshDeviceConditions& c) { c.metered = metered; });
}

void DeviceConditionsReporter::OnLowPower(const bool low_power) {
  Update([low_power](mesh::MeshDeviceConditions& c) { c.low_power = low_power; });
}

void DeviceConditionsReporter::OnLifecycle(const bool background, const bool stay_connected) {
  Update([background, stay_connected](mesh::MeshDeviceConditions& c) {
    c.background = background;
    c.stay_connected = stay_connected;
  });
}

mesh::MeshDeviceConditions DeviceConditionsReporter::Conditions() const {
  std::lock_guard lock(mu_);
  return conditions_;
}

void DeviceConditionsReporter::Update(const std::function<void(mesh::MeshDeviceConditions&)>& change) {
  mesh::MeshDeviceConditions now;
  {
    std::lock_guard lock(mu_);
    now = conditions_;
    change(now);
    if (told_ && now == conditions_) {
      return;
    }
    conditions_ = now;
    told_ = true;
  }
  if (tell_) {
    tell_(now);
  }
}

} // namespace pp::dude::product
