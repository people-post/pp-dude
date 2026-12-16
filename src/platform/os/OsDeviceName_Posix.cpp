#include "platform/os/OsDeviceName.h"

#if !defined(_WIN32)

#include "core/base/DeviceName.h"

#include <unistd.h>
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

std::string SystemDeviceName() {
  char name[256] = {};
  if (gethostname(name, sizeof(name) - 1) != 0) {
    return {};
  }
  return NormalizeDeviceName(name);
}

} // namespace pp::dude::platform::os

#endif // !_WIN32
