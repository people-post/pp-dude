// The window part of the view's system ports (view/ViewWindow.h) for the view's own tests: one window in front, no
// title bar of the app's own, no keyboard, nothing over it, and no geometry to read.

#include "view/ViewWindow.h"

namespace pp::dude::view {

void RequestViewFrame() {}

double LiveChromeFrameIntervalSec() {
  return 0.5;
}

bool VideoTileShowsFill(ui::Element*) {
  return false;
}

bool ViewAppInForeground() {
  return true;
}

bool ViewSystemModalUp() {
  return false;
}

void SetViewDismissHandler(std::function<bool()>) {}

void SetViewSecretOnScreen(bool) {}

void SetViewSecretLegible(bool) {}

std::optional<ViewWindowGeometry> ReadViewWindowGeometry() {
  return std::nullopt;
}

bool ViewWindowGeometrySteady() {
  return true;
}

bool ViewOnIpad() {
  return false;
}

std::string TakeViewKeyboardEvents() {
  return {};
}

std::string DescribeViewKeyboard() {
  return {};
}

bool WindowChromeEnabled() {
  return false;
}

bool WindowControlsLeading() {
  return false;
}

void InstallWindowChrome() {}

void SetWindowChromeLayout(float, float, float, bool) {}

bool WindowRoundsCorners() {
  return false;
}

void RefreshWindowAppearance() {}

bool WindowMaximized() {
  return false;
}

void MinimizeWindow() {}

void ToggleMaximizeWindow() {}

bool WindowCloseChoiceDue() {
  return false;
}

void CloseWindow() {}

void CloseWindowToBackground() {}

void QuitApp() {}

bool WindowTrayAvailable() {
  return false;
}

} // namespace pp::dude::view
