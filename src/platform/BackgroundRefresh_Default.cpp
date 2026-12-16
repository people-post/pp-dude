// No system background refresh here (desktops, Android's own WorkManager path): nothing is available.
#include "platform/BackgroundRefresh.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

bool BackgroundRefresh::Available() {
  return false;
}

void BackgroundRefresh::SetHandlers(std::function<void(uint64_t)> /*on_begin*/,
                                    std::function<void(uint64_t)> /*on_expired*/) {}

long BackgroundRefresh::Submit(std::chrono::seconds /*earliest*/) {
  return 0;
}

void BackgroundRefresh::Finish(uint64_t /*task*/, bool /*success*/) {}

} // namespace pp::dude::platform
