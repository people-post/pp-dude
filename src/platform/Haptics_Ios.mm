#include "platform/Haptics.h"

#import <UIKit/UIKit.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {

void PlayHaptic(const Haptic kind) {
  // A generator kept from the first use plays at once; prepare() keeps the engine awake for the next one.
  switch (kind) {
    case Haptic::Confirm: {
      static UIImpactFeedbackGenerator* light =
          [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
      [light impactOccurred];
      [light prepare];
      break;
    }
    case Haptic::LongPress: {
      static UIImpactFeedbackGenerator* medium =
          [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];
      [medium impactOccurred];
      [medium prepare];
      break;
    }
    case Haptic::Tick: {
      static UISelectionFeedbackGenerator* selection = [[UISelectionFeedbackGenerator alloc] init];
      [selection selectionChanged];
      [selection prepare];
      break;
    }
  }
}

} // namespace pp::dude::platform
