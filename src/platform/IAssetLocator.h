#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

class IAssetLocator {
public:
  virtual ~IAssetLocator() = default;

  virtual std::string Resolve(const std::string& relative) const = 0;

  static IAssetLocator& Instance();
  static void SetInstance(IAssetLocator* locator);
};

} // namespace pp::dude::platform
