#if defined(_WIN32)

#include "platform/os/OsProcess.h"
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

OsProcessPipe::~OsProcessPipe() {
  Stop();
}

bool OsProcessPipe::Start(const std::string& /*command*/, const std::vector<std::string>& /*args*/) {
  Stop();
  return false;
}

void OsProcessPipe::Stop() {
  active_ = false;
}

int OsProcessPipe::Write(const void* /*data*/, size_t /*size*/) {
  return -1;
}

int OsProcessPipe::Read(void* /*buffer*/, size_t /*size*/) {
  return -1;
}

int OsProcessPipe::Read(void* /*buffer*/, size_t /*size*/, int /*timeout_ms*/) {
  return -1;
}

} // namespace pp::dude::platform::os

#endif
