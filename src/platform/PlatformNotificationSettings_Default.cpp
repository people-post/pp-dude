// Platforms without a notification banner style to read (everything but iOS): Unknown, nothing to open. Also the
// notification health: no tips anywhere but Android.
#include "platform/PlatformNotificationSettings.h"

#include "platform/types/Names.h"
#include "common/runtime/AppRuntime.h"

#include <utility>

namespace pp::dude::platform {

void QueryBannerStyle(std::function<void(BannerStyle)> done) {
  if (!done) {
    return;
  }
  AppRuntime::PostUI([done = std::move(done)]() { done(BannerStyle::Unknown); });
}

bool OpenNotificationSettings() {
  return false;
}

void QueryNotificationHealth(std::function<void(NotificationHealth)> done) {
  if (!done) {
    return;
  }
  AppRuntime::PostUI([done = std::move(done)]() { done(NotificationHealth{}); });
}

bool OpenNotificationFix(NotificationFix) {
  return false;
}

} // namespace pp::dude::platform
