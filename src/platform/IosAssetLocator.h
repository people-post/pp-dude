#pragma once

#include "platform/IAssetLocator.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

class IosAssetLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override;
};

} // namespace pp::dude::platform
