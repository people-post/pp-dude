// The window part of the view's system ports (view/ViewWindow.h) from the app's platform: target
// pp_dude_view_system_app.

#include "view/ViewWindow.h"

#include "platform/PlatformShare.h"
#include "platform/ScreenKeyboard.h"
#include "platform/SecureScreen.h"
#include "platform/UikitWindowGeometry.h"
#include "platform/ui/CloseRequestPolicy.h"
#include "platform/ui/DesktopWindowChrome.h"
#include "platform/ui/PlatformNavigation.h"
#include "platform/ui/RmlUi_Backend.h"
#include "platform/ui/renderer/ElementCallVideoTile.h"

#include "core/runtime/AppLifecycle.h"
#include "core/runtime/FramePacing.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <utility>

namespace pp::dude::view {

namespace platform = ::pp::dude::platform;
using platform::DesktopWindowChrome;

void RequestViewFrame() {
  Backend::RequestForceFrame();
}

double LiveChromeFrameIntervalSec() {
  return ::pp::core::kLiveChromeFrameIntervalSec;
}

bool VideoTileShowsFill(ui::Element* tile) {
  auto* video = dynamic_cast<platform::ElementCallVideoTile*>(tile);
  return video && video->ShowsFill();
}

bool ViewAppInForeground() {
  return ::pp::core::AppLifecycle::IsForeground();
}

bool ViewSystemModalUp() {
  return platform::PlatformSystemModalUp(Backend::GetWindow());
}

void SetViewDismissHandler(std::function<bool()> handler) {
  platform::PlatformNavigation::SetDismissHandler(std::move(handler));
}

void SetViewSecretOnScreen(const bool on) {
  platform::SecureScreen::SetSecretOnScreen(on);
}

void SetViewSecretLegible(const bool on) {
  platform::SecureScreen::SetSecretLegible(on);
}

std::optional<ViewWindowGeometry> ReadViewWindowGeometry() {
  SDL_Window* window = Backend::GetWindow();
  if (!window) {
    return std::nullopt;
  }
  SDL_Rect safe{};
  if (!SDL_GetWindowSafeArea(window, &safe)) {
    return std::nullopt;
  }
  ViewWindowGeometry geometry;
  if (!SDL_GetWindowSize(window, &geometry.window_w, &geometry.window_h) || geometry.window_h <= 0) {
    return std::nullopt;
  }
  geometry.safe_x = safe.x;
  geometry.safe_y = safe.y;
  geometry.safe_w = safe.w;
  geometry.safe_h = safe.h;
  geometry.pixel_density = SDL_GetWindowPixelDensity(window);
  geometry.display_scale = SDL_GetWindowDisplayScale(window);
  geometry.controls_top_inset = platform::WindowControlsTopInset(window);
  geometry.keyboard_cover = std::max(0, platform::ScreenKeyboardHeight());
  return geometry;
}

bool ViewWindowGeometrySteady() {
  return platform::UikitViewFillsWindow(Backend::GetWindow());
}

bool ViewOnIpad() {
  return platform::IsIpadDevice();
}

std::string TakeViewKeyboardEvents() {
  return platform::TakeScreenKeyboardEvents();
}

std::string DescribeViewKeyboard() {
  return platform::DescribeScreenKeyboard();
}

bool WindowChromeEnabled() {
  return DesktopWindowChrome::Enabled();
}

bool WindowControlsLeading() {
  return DesktopWindowChrome::ControlsLeading();
}

void InstallWindowChrome() {
  DesktopWindowChrome::Install();
}

void SetWindowChromeLayout(const float titlebar_height_dp, const float controls_width_dp, const float edge_margin_dp,
                           const bool controls_leading) {
  DesktopWindowChrome::SetLayout(titlebar_height_dp, controls_width_dp, edge_margin_dp, controls_leading);
}

bool WindowRoundsCorners() {
  return DesktopWindowChrome::SystemRoundsCorners();
}

void RefreshWindowAppearance() {
  DesktopWindowChrome::RefreshAppearance();
}

bool WindowMaximized() {
  return DesktopWindowChrome::IsMaximized();
}

void MinimizeWindow() {
  DesktopWindowChrome::Minimize();
}

void ToggleMaximizeWindow() {
  DesktopWindowChrome::ToggleMaximize();
}

bool WindowCloseChoiceDue() {
  return DesktopWindowChrome::CloseChoiceDue();
}

void CloseWindow() {
  DesktopWindowChrome::Close();
}

void CloseWindowToBackground() {
  DesktopWindowChrome::HandleCloseRequest(platform::CloseSource::TitlebarButton, platform::CloseChoice::Background);
}

void QuitApp() {
  DesktopWindowChrome::Quit();
}

bool WindowTrayAvailable() {
  return DesktopWindowChrome::TrayAvailable();
}

} // namespace pp::dude::view
