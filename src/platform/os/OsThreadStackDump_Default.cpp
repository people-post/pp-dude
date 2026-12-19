#include "platform/os/OsThreadStackDump.h"
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

void DumpAllThreadStacks() {}

std::vector<std::string> CurrentThreadStack(std::size_t /*skip*/, std::size_t /*max_frames*/) {
  return {};
}

} // namespace pp::dude::platform::os
