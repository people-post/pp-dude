// macOS: the red number on PP's Dock icon.
#include "platform/PlatformAppBadge.h"

#import <AppKit/AppKit.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {

void SetAppBadgeCount(int count) {
  const int shown = count > 0 ? count : 0;
  dispatch_async(dispatch_get_main_queue(), ^{
    [NSApp dockTile].badgeLabel = shown > 0 ? [NSString stringWithFormat:@"%d", shown] : nil;
  });
}

} // namespace pp::dude::platform
