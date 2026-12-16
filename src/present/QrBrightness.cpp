#include "present/QrBrightness.h"

#include "core/runtime/AppLifecycle.h"
#include "platform/PlatformLifecycleEvents.h"
#include "platform/PlatformScreenBrightness.h"
#include "present/types/Names.h"

namespace pp::dude::present {

QrBrightnessHold& QrBrightness() {
  static QrBrightnessHold hold(SetScreenBrightnessMax, [] { return AppLifecycle::IsVisible(); });
  static const bool listening = [] {
    // Both edges re-read AppLifecycle::IsVisible(): out restores at once, back raises again if the page is still up.
    PlatformLifecycleEvents::AddEnteredBackgroundListener([] { QrBrightness().Refresh(); });
    PlatformLifecycleEvents::AddDidEnterForegroundListener([] { QrBrightness().Refresh(); });
    return true;
  }();
  (void)listening;
  return hold;
}

} // namespace pp::dude::present
