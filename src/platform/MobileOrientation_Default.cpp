#include "platform/MobileOrientation.h"

#include "core/product/Platform.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

const char* MobileOrientationsHint() {
  return Platform::IsMobile() ? PhoneOrientationsHint() : nullptr; // only Android is mobile here
}

} // namespace pp::dude::platform
