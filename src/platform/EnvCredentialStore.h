#pragma once

#include "platform/ICredentialStore.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

class EnvCredentialStore : public ICredentialStore {
public:
  std::string Get(const std::string& key) const override;
};

} // namespace pp::dude::platform
