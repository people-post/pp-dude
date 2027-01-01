#include "platform/os/OsClipboardCount.h"

#import <UIKit/UIKit.h>
#include "platform/types/Names.h"

namespace pp::dude::platform::os {

std::optional<long> ClipboardChangeCount() {
  return static_cast<long>(UIPasteboard.generalPasteboard.changeCount);
}

} // namespace pp::dude::platform::os
