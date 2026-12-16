#include "platform/DeviceRinger.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

std::optional<DeviceRingerReading> ReadDeviceRinger() {
  return DeviceRingerReading{};
}

void SetDeviceRingVibration(const bool on) {
  (void)on;
}

} // namespace pp::dude::platform
