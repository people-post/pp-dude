#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

class AssetIO {
public:
  static bool ReadText(const std::string& path, std::string& out);
  static bool Exists(const std::string& path);
};

} // namespace pp::dude::platform
