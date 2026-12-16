#pragma once

#include "core/types/IPushDeviceRegistrar.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

class AndroidPushDeviceRegistrar final : public IPushDeviceRegistrar {
public:
  bool IsSupported() const override;
  Roe<std::string> GetPushToken() override;
  std::string PlatformName() const override { return "android"; }
  std::string DeviceId() const override;

  void SetCachedToken(std::string token);
};

} // namespace pp::dude::platform
