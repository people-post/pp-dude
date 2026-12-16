#include "platform/os/OsDebugFlag.h"
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

bool DebugFlagSet(const char* /*name*/) {
  return false;
}

} // namespace pp::dude::platform::os
