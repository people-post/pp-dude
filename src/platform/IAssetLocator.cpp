#include "platform/IAssetLocator.h"

#include "platform/DesktopAssetLocator.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

namespace {
IAssetLocator* g_locator = nullptr;
DesktopAssetLocator g_desktop_default;
} // namespace

IAssetLocator& IAssetLocator::Instance() {
  return g_locator ? *g_locator : g_desktop_default;
}

void IAssetLocator::SetInstance(IAssetLocator* locator) {
  g_locator = locator;
}

} // namespace pp::dude::platform
