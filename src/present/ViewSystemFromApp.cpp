// The view's system ports (view/ViewSystem.h) from the app's i18n and platform: target pp_dude_view_system_app.

#include "view/ViewSystem.h"

#include "i18n/LocalizationService.h"
#include "platform/AndroidSystemChrome.h"
#include "platform/AssetIO.h"
#include "platform/Haptics.h"
#include "platform/IAssetLocator.h"
#include "platform/ui/DesktopWindowChrome.h"
#include "platform/os/OsClipboardCount.h"

#include "core/product/Platform.h"

#include <SDL3/SDL.h>

namespace pp::dude::view {

namespace i18n = ::pp::dude::i18n;
namespace platform = ::pp::dude::platform;

std::string ViewText(std::string_view key, const ViewTextArgs& args) {
  return i18n::LocalizationService::Instance().Tr(key, args);
}

std::string ViewDocumentText(std::string_view body) {
  return i18n::LocalizationService::Instance().LocalizeText(body);
}

std::string ViewAssetPath(const std::string& relative) {
  return platform::IAssetLocator::Instance().Resolve(relative);
}

bool ReadViewAsset(const std::string& path, std::string& out) {
  return platform::AssetIO::ReadText(path, out);
}

bool ViewAssetExists(const std::string& path) {
  return platform::AssetIO::Exists(path);
}

void PlayViewHaptic(ViewHaptic haptic) {
  switch (haptic) {
    case ViewHaptic::Confirm:
      platform::PlayHaptic(platform::Haptic::Confirm);
      return;
    case ViewHaptic::LongPress:
      platform::PlayHaptic(platform::Haptic::LongPress);
      return;
    case ViewHaptic::Tick:
      platform::PlayHaptic(platform::Haptic::Tick);
      return;
  }
}

ViewPlatform CurrentViewPlatform() {
  switch (::pp::core::Platform::Detect()) {
    case ::pp::core::PlatformKind::Android:
      return ViewPlatform::Android;
    case ::pp::core::PlatformKind::IOS:
      return ViewPlatform::IOS;
    case ::pp::core::PlatformKind::Desktop:
      break;
  }
  return ViewPlatform::Desktop;
}

bool ViewOnMac() {
  return std::string_view(::pp::core::Platform::OsName()) == "macos";
}

bool SystemPrefersDark() {
  return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
}

std::optional<long> ClipboardChangeCount() {
  return platform::os::ClipboardChangeCount();
}

void SetWindowFrameDark(bool dark) {
  platform::DesktopWindowChrome::SetFrameDark(dark);
}

void SetSystemAppearance(std::string_view appearance) {
  platform::AndroidSystemChrome::SetAppearance(std::string(appearance));
}

} // namespace pp::dude::view
