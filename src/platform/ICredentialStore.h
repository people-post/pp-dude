#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

class ICredentialStore {
public:
  virtual ~ICredentialStore() = default;

  virtual std::string Get(const std::string& key) const = 0;

  static ICredentialStore& Instance();
  static void SetInstance(ICredentialStore* store);
};

} // namespace pp::dude::platform
