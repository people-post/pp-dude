#pragma once

#include <functional>
#include <optional>
#include <string>

namespace ui {
class Element;
}

namespace pp::dude::view {

// The window part of what the view needs from the system (view/ViewSystem.h): drawing, the window's geometry and the
// on-screen keyboard, the desktop's own title bar, and the screen's privacy. Defined, like ViewSystem.h, by the target
// `pp_dude_view_system`: the app's from platform, the view's own tests a fake (one window, nothing on screen). UI thread.

// --- drawing and the app ----------------------------------------------------------------------------------------
/** A frame is drawn soon even when nothing else asked for one (a layout settling, a remount, an animation). */
void RequestViewFrame();
/**
 * While a call's chrome is live (the ring's pulse, the meters), a frame at least this often, in seconds: the frame
 * loop's own pacing, which the view does not keep a copy of.
 */
double LiveChromeFrameIntervalSec();
/** A `call-video-tile` element (the platform's) shows its picture filling its box now ("auto" goes by the frame). */
bool VideoTileShowsFill(ui::Element* tile);
/** The app is in front (not in the background, not minimised). */
bool ViewAppInForeground();
/** A system sheet (share sheet, Files / photo picker) is over the window now (iOS; false elsewhere). */
bool ViewSystemModalUp();
/** The system's back / dismiss (Android back, the iOS edge swipe) runs `handler`; true when it handled it. */
void SetViewDismissHandler(std::function<bool()> handler);
/** A secret is on screen (the PIN gate, the recovery phrase): kept out of the OS's copies of the screen. */
void SetViewSecretOnScreen(bool on);
/** That secret can be read now (the recovery phrase shown, not hidden behind its cover). */
void SetViewSecretLegible(bool on);

// --- geometry and the on-screen keyboard --------------------------------------------------------------------------
/** The window as the system sees it, in window units (points on iOS, pixels on Android). */
struct ViewWindowGeometry {
  /** The safe area: what no system bar, notch or window control covers. */
  int safe_x = 0;
  int safe_y = 0;
  int safe_w = 0;
  int safe_h = 0;
  int window_w = 0;
  int window_h = 0;
  /** Framebuffer pixels per window unit, and the display scale (framebuffer pixels per dp). */
  float pixel_density = 1.f;
  float display_scale = 1.f;
  /** iPadOS in a window: how far down content starts to clear the window controls; at least the safe area's top. */
  int controls_top_inset = 0;
  /** The on-screen keyboard's cover of the window's bottom (0 when none). */
  int keyboard_cover = 0;
};
/** None when there is no window, or its sizes cannot be read now. */
std::optional<ViewWindowGeometry> ReadViewWindowGeometry();
/**
 * iOS: the view has its window's size now. Not while the system has just given it a frame of its own (each keyboard
 * change, each caret move): sizes read then are not the window's. true elsewhere.
 */
bool ViewWindowGeometrySteady();
/** The device is an iPad (false elsewhere, and on an iPhone). */
bool ViewOnIpad();
/** The keyboard notifications since the last call, for the log ("" when none). */
std::string TakeViewKeyboardEvents();
/** One line on the keyboard's state, for the log. */
std::string DescribeViewKeyboard();

// --- the desktop's title bar (the app draws its own) --------------------------------------------------------------
/** The app draws the window's title bar (and its buttons) itself. */
bool WindowChromeEnabled();
/** The window buttons sit on the left (macOS's traffic lights). */
bool WindowControlsLeading();
/** Starts the title bar's dragging and resizing on the window. */
void InstallWindowChrome();
/** Where the title bar is (dp): its height, the buttons' band on the leading or trailing side, the resize margin. */
void SetWindowChromeLayout(float titlebar_height_dp, float controls_width_dp, float edge_margin_dp,
                           bool controls_leading);
/** The window system rounds the window's corners itself (Windows 11). */
bool WindowRoundsCorners();
/** The window's own look again (its corners) after it was maximised or restored. */
void RefreshWindowAppearance();
bool WindowMaximized();
void MinimizeWindow();
void ToggleMaximizeWindow();
/** The title bar's close asks first (keep running or quit), unless the user chose for good. */
bool WindowCloseChoiceDue();
/** The title bar's close as the user chose for good (or nothing to choose). */
void CloseWindow();
/** Keeps the app running out of sight: into the tray, or the taskbar without one. */
void CloseWindowToBackground();
/** Ends the app. */
void QuitApp();
/** There is a tray to keep the app in. */
bool WindowTrayAvailable();

/** What the title bar's close question was answered with. */
enum class WindowCloseChoice { Background, Quit };

} // namespace pp::dude::view
