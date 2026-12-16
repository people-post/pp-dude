#include "platform/MobileOrientation.h"

#import <UIKit/UIKit.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {

const char* MobileOrientationsHint() {
  return UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad ? TabletOrientationsHint()
                                                                              : PhoneOrientationsHint();
}

} // namespace pp::dude::platform
