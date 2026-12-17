#include "platform/PlatformHooks.h"

#include "platform/AndroidAssetLocator.h"
#include "platform/AndroidCallSystemUi.h"
#include "platform/AndroidLocalNotifier.h"
#include "platform/AndroidPathProvider.h"
#include "platform/AndroidPushDeviceRegistrar.h"
#include "platform/DesktopLocalNotifier.h"
#include "platform/IAssetLocator.h"
#include "platform/ILocalNotifier.h"
#include "core/product/IPathProvider.h"
#include "core/types/IPushDeviceRegistrar.h"
#include "platform/IosAssetLocator.h"
#include "platform/IosKeyboards.h"
#include "platform/IosLocalNotifier.h"
#include "platform/IosPathProvider.h"
#include "platform/IosPushDeviceRegistrar.h"
#include "core/product/Platform.h"
#include "platform/SdlAssetFileInterface.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#include "platform/types/Names.h"
#endif

namespace pp::dude::platform {

namespace {

SdlAssetFileInterface* g_packaged_file_interface = nullptr;

// Construct Module-backed notifiers lazily inside Register(). A namespace-scope
// global runs during dynamic init and can call logging::getLogger before the
// root logger static is initialized (SIOF → smoke-run segfault on Linux).
DesktopLocalNotifier& DesktopNotifier() {
  static DesktopLocalNotifier notifier;
  return notifier;
}

#if defined(__ANDROID__)
AndroidLocalNotifier& AndroidNotifier() {
  static AndroidLocalNotifier notifier;
  return notifier;
}
AndroidPushDeviceRegistrar& AndroidPushRegistrar() {
  static AndroidPushDeviceRegistrar registrar;
  return registrar;
}
#endif

#if defined(__APPLE__) && TARGET_OS_IPHONE
IosPushDeviceRegistrar& IosPushRegistrar() {
  static IosPushDeviceRegistrar registrar;
  return registrar;
}
IosLocalNotifier& IosNotifier() {
  static IosLocalNotifier notifier;
  return notifier;
}
#endif

} // namespace

void PlatformHooks::Register() {
  const PlatformKind kind = Platform::Detect();
  if (kind == PlatformKind::Android) {
    static AndroidPathProvider paths;
    static AndroidAssetLocator assets;
    IPathProvider::SetInstance(&paths);
    IAssetLocator::SetInstance(&assets);
#if defined(__ANDROID__)
    static SdlAssetFileInterface file_interface;
    g_packaged_file_interface = &file_interface;
    ILocalNotifier::SetInstance(&AndroidNotifier());
    IPushDeviceRegistrar::SetInstance(&AndroidPushRegistrar());
    InstallAndroidCallSystemUi();
#endif
  } else if (kind == PlatformKind::IOS) {
    static IosPathProvider paths;
    static IosAssetLocator assets;
    IPathProvider::SetInstance(&paths);
    IAssetLocator::SetInstance(&assets);
#if defined(__APPLE__) && TARGET_OS_IPHONE
    static SdlAssetFileInterface file_interface;
    g_packaged_file_interface = &file_interface;
    IPushDeviceRegistrar::SetInstance(&IosPushRegistrar());
    ILocalNotifier::SetInstance(&IosNotifier());
    LinkIosApnsAppDelegate();
    LinkIosKeyboards(); // third-party keyboards refused
#endif
  } else {
    static SdlAssetFileInterface file_interface;
    g_packaged_file_interface = &file_interface;
    ILocalNotifier::SetInstance(&DesktopNotifier());
  }
}

ui::FileInterface* PlatformHooks::PackagedFileInterface() {
  return g_packaged_file_interface;
}

} // namespace pp::dude::platform
