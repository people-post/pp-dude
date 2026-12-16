// The view's system ports (lib/ui/ViewSystem.h) from the app's i18n and platform: target pp_dude_view_system.

#include "lib/ui/ViewSystem.h"

#include "i18n/LocalizationService.h"
#include "platform/AndroidSystemChrome.h"
#include "platform/AssetIO.h"
#include "platform/Haptics.h"
#include "platform/IAssetLocator.h"
#include "platform/ui/DesktopWindowChrome.h"

#include <SDL3/SDL.h>

namespace pbr {

std::string ViewText(std::string_view key, const ViewTextArgs& args) {
  return LocalizationService::Instance().Tr(key, args);
}

std::string ViewDocumentText(std::string_view body) {
  return LocalizationService::Instance().LocalizeText(body);
}

std::string ViewAssetPath(const std::string& relative) {
  return IAssetLocator::Instance().Resolve(relative);
}

bool ReadViewAsset(const std::string& path, std::string& out) {
  return AssetIO::ReadText(path, out);
}

bool ViewAssetExists(const std::string& path) {
  return AssetIO::Exists(path);
}

void PlayViewHaptic(ViewHaptic haptic) {
  switch (haptic) {
    case ViewHaptic::Confirm:
      PlayHaptic(Haptic::Confirm);
      return;
    case ViewHaptic::LongPress:
      PlayHaptic(Haptic::LongPress);
      return;
    case ViewHaptic::Tick:
      PlayHaptic(Haptic::Tick);
      return;
  }
}

bool SystemPrefersDark() {
  return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
}

void SetWindowFrameDark(bool dark) {
  DesktopWindowChrome::SetFrameDark(dark);
}

void SetSystemAppearance(std::string_view appearance) {
  AndroidSystemChrome::SetAppearance(std::string(appearance));
}

} // namespace pbr
