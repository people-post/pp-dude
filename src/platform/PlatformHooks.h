#pragma once

#include <ui/base/FileInterface.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {

class PlatformHooks {
public:
  static void Register();

  /// Non-null on Android/iOS; desktop uses RmlUi default FileInterface.
  static ui::FileInterface* PackagedFileInterface();
};

} // namespace pp::dude::platform
