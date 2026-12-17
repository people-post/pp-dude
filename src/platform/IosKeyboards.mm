// The system keyboard only (IosKeyboards.h). SDL3 owns the app delegate classes, so the delegate method is added to
// them from +load, before UIApplicationMain sets the delegate (as IosApnsAppDelegate.mm does).

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE

#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include "platform/IosKeyboards.h"

@interface PpKeyboardsBootstrap : NSObject
@end

@implementation PpKeyboardsBootstrap

+ (void)load {
  Class delegate = NSClassFromString(@"SDLUIKitDelegate");
  if (delegate == Nil) {
    return;
  }
  // UIKit asks the app delegate before it lets an extension point serve the app: no to custom keyboards, yes to the
  // rest. class_addMethod leaves a method the class already implements untouched.
  class_addMethod(delegate, @selector(application:shouldAllowExtensionPointIdentifier:),
                  imp_implementationWithBlock(^BOOL(id /*self*/, UIApplication* /*app*/, NSString* identifier) {
                    return ![identifier isEqualToString:UIApplicationKeyboardExtensionPointIdentifier];
                  }),
                  "B@:@@");
}

@end

namespace pp::dude::platform {
void LinkIosKeyboards() {}
} // namespace pp::dude::platform

#endif
#endif
