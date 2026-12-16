#if defined(__APPLE__)

#include "platform/desktop/WindowChrome_Darwin.h"

#include <TargetConditionals.h>

#if !TARGET_OS_IPHONE

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

#include "common/Logger.h"

#include <SDL3/SDL.h>

#include <string>

#import <objc/runtime.h>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace desktop {
namespace {

/**
 * The window's outer corner radius: ours (the window is borderless and transparent; this layer mask is its shape), softer
 * than the system's 10pt. This one layer owns the whole edge: it clips the content and draws the hairline outline, so
 * there is one curve, not two. `.shell-body--framed.shell-body--round` in components.rcss therefore draws no border of
 * its own on the Mac; change the radius here only (the one-line change).
 */
constexpr CGFloat kWindowCornerRadiusPt = 18.0;

/**
 * The outline colour, the same as the shell's `.shell-body--framed` border in colors-light.rcss / colors-dark.rcss
 * (`#3c3c434a` / `#54545899`): keep them equal (a test compares the numbers).
 */
constexpr CGFloat kOutlineLightRgb[3] = {0x3c / 255.0, 0x3c / 255.0, 0x43 / 255.0};
constexpr CGFloat kOutlineLightAlpha = 0x4a / 255.0;
constexpr CGFloat kOutlineDarkRgb[3] = {0x54 / 255.0, 0x54 / 255.0, 0x58 / 255.0};
constexpr CGFloat kOutlineDarkAlpha = 0x99 / 255.0;

} // namespace

void ApplyMacWindowRoundedCorners(SDL_Window* window, bool square_corners, bool dark) {
  if (!window) {
    return;
  }
  const SDL_PropertiesID props = SDL_GetWindowProperties(window);
  void* cocoa = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (!cocoa) {
    return;
  }

  NSWindow* nswindow = (__bridge NSWindow*)cocoa;
  NSView* content = [nswindow contentView];
  if (!content) {
    return;
  }

  const CGFloat radius = square_corners ? 0.0 : kWindowCornerRadiusPt;

  // Transparent outside the rounded clip so the desktop shows through.
  // Requires SDL_WINDOW_TRANSPARENT at create time (NSOpenGLCPSurfaceOpacity=0,
  // clear layer fill); otherwise WindowServer treats the full rect as opaque black.
  [nswindow setOpaque:NO];
  [nswindow setBackgroundColor:[NSColor clearColor]];
  // SDL disables the shadow for transparent windows; restore a system-like drop shadow.
  [nswindow setHasShadow:YES];

  content.wantsLayer = YES;
  CALayer* layer = content.layer;
  if (!layer) {
    return;
  }
  layer.opaque = NO;
  layer.backgroundColor = CGColorGetConstantColor(kCGColorClear);
  layer.cornerRadius = radius;
  layer.masksToBounds = YES;
  if (@available(macOS 10.13, *)) {
    layer.maskedCorners =
        kCALayerMinXMinYCorner | kCALayerMaxXMinYCorner | kCALayerMinXMaxYCorner | kCALayerMaxXMaxYCorner;
  }
  if (@available(macOS 10.15, *)) {
    layer.cornerCurve = kCACornerCurveContinuous; // the system windows' corner shape
  }

  // The hairline outline, on the same layer as the clip. One device pixel wide (0.5pt on a Retina screen); none when the
  // window is square (maximized / full screen). Re-applied when the theme, the screen scale or the window state changes.
  const CGFloat scale = nswindow.backingScaleFactor > 0.0 ? nswindow.backingScaleFactor : 1.0;
  layer.borderWidth = square_corners ? 0.0 : 1.0 / scale;
  const CGFloat* rgb = dark ? kOutlineDarkRgb : kOutlineLightRgb;
  NSColor* outline = [NSColor colorWithSRGBRed:rgb[0]
                                         green:rgb[1]
                                          blue:rgb[2]
                                         alpha:(dark ? kOutlineDarkAlpha : kOutlineLightAlpha)];
  layer.borderColor = outline.CGColor;
  [nswindow invalidateShadow];
}

namespace {

// The window by id, not by pointer: SDL answers null once the window is destroyed, so a late activation never touches
// a dead window.
SDL_WindowID g_reopen_window_id = 0;
bool g_reopen_installed = false;
IMP g_original_reopen = nullptr; // the delegate's own handler when it has one: it runs first
id g_activation_observer = nil;  // retained (this file is not ARC)

void ShowWindowIfHidden() {
  SDL_Window* window = g_reopen_window_id != 0 ? SDL_GetWindowFromID(g_reopen_window_id) : nullptr;
  if (window && (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0) {
    SDL_ShowWindow(window);
  }
}

// The Dock icon clicked while the app has no visible window (the app stays active when the close button hides the
// window, so no activation notification comes then: this request is the one that does).
BOOL ApplicationShouldHandleReopen(id self, SEL cmd, NSApplication* app, BOOL has_visible_windows) {
  BOOL result = YES;
  if (g_original_reopen) {
    result = reinterpret_cast<BOOL (*)(id, SEL, NSApplication*, BOOL)>(g_original_reopen)(self, cmd, app,
                                                                                          has_visible_windows);
  }
  ShowWindowIfHidden();
  return result;
}

} // namespace

void InstallShowHiddenWindowOnReopen(SDL_Window* window) {
  if (!window) {
    return;
  }
  g_reopen_window_id = SDL_GetWindowID(window);
  if (g_reopen_installed) {
    return;
  }
  g_reopen_installed = true;
  id delegate = NSApp.delegate;
  const SEL selector = @selector(applicationShouldHandleReopen:hasVisibleWindows:);
  bool hooked = false;
  if (delegate) {
    Class delegate_class = [delegate class];
    // BOOL is a char on Intel and a bool on Apple silicon: the encoding comes from the compiler.
    const std::string types = std::string(@encode(BOOL)) + "@:@" + @encode(BOOL);
    if (class_addMethod(delegate_class, selector, reinterpret_cast<IMP>(ApplicationShouldHandleReopen),
                        types.c_str())) {
      hooked = true;
    } else if (Method existing = class_getInstanceMethod(delegate_class, selector)) {
      // The delegate already answers it (class_addMethod does not replace): ours goes in, the old one runs first.
      g_original_reopen = method_setImplementation(existing, reinterpret_cast<IMP>(ApplicationShouldHandleReopen));
      hooked = true;
    }
  }
  if (!hooked) {
    ::pp::logging::getLogger("Window").error << "Dock reopen hook not installed: no app delegate or no method to hook";
  }
  // Cmd+Tab (or any other activation) brings a hidden window back too.
  g_activation_observer =
      [[[NSNotificationCenter defaultCenter] addObserverForName:NSApplicationDidBecomeActiveNotification
                                                         object:nil
                                                          queue:nil
                                                     usingBlock:^(NSNotification* /*note*/) {
                                                       ShowWindowIfHidden();
                                                     }] retain];
}

void RemoveShowHiddenWindowOnReopen() {
  g_reopen_window_id = 0;
  if (g_activation_observer) {
    [[NSNotificationCenter defaultCenter] removeObserver:g_activation_observer];
    [g_activation_observer release];
    g_activation_observer = nil;
  }
}

} // namespace desktop
} // namespace pp::dude::platform

#endif // !TARGET_OS_IPHONE
#endif // __APPLE__
