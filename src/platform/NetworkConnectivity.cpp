#include "platform/NetworkConnectivity.h"

#include "core/product/Platform.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#include "platform/types/Names.h"
#endif

namespace pp::dude::platform {

#if defined(__ANDROID__)
NetworkTransport QueryAndroidNetworkTransport();
#elif defined(__APPLE__) && TARGET_OS_IPHONE
NetworkTransport QueryIosNetworkTransport();
#endif

NetworkTransport ActiveNetworkTransport() {
#if defined(__ANDROID__)
  return QueryAndroidNetworkTransport();
#elif defined(__APPLE__) && TARGET_OS_IPHONE
  return QueryIosNetworkTransport();
#else
  if (Platform::IsDesktop()) {
    return NetworkTransport::Wifi;
  }
  return NetworkTransport::Unknown;
#endif
}

} // namespace pp::dude::platform
