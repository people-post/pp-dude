#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** Android system navigation bar theming via MainActivity JNI. */
class AndroidSystemChrome {
public:
  /** Push appearance preference: "system", "light", or "dark". */
  static void SetAppearance(const std::string& appearance);
};

} // namespace pp::dude::platform
