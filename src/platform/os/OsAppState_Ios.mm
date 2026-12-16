#include "platform/os/OsAppState.h"

#import <UIKit/UIKit.h>
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

bool AppShownNow() {
  return UIApplication.sharedApplication.applicationState != UIApplicationStateBackground;
}

} // namespace pp::dude::platform::os
