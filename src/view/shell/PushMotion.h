#pragma once

#include <ui/dom/Element.h>

namespace pp::dude::view {

/**
 * A page pushed on phones (a chat, a pushed page, a settings page) and the page it covers, if any (the Chats list
 * under a chat): docs/ui/WINDOW_SHELL.md § Pushed pages. The page slides in from the right edge (0.3s, ease out) while
 * the page under drifts 30% of the width to the left and dims (its `.shell-under-dim` child), so the push reads as one
 * page sliding over another; back, by the button or a swipe, runs the same way out, from wherever the page is.
 *
 * Explicit animations in dp (Element::Animate, with the start given): the engine runs a CSS transition only when an
 * element's classes change, never for an inline style, and turns a percent transform into pixels from the element's
 * width when a motion starts, which a page just built does not have yet. Neither can move these pages. The window's
 * width comes from the shell. A running animation keeps frames coming by itself (Context::GetNextUpdateDelay).
 */
class PushMotion {
public:
  static constexpr float kSeconds = 0.3f;
  /** How far to the left a covered page sits, in percent of the width (components.rcss's resting style, the same). */
  static constexpr float kUnderShiftPercent = 30.f;

  /** `page` was just built: it slides in from the right edge, over `under` (null: none). */
  static void SlideIn(ui::Element* page, ui::Element* under, float width_dp);

  /** `page` slides out to the right from `from_dp` (where it is now), and `under` comes back with it. */
  static void SlideOut(ui::Element* page, ui::Element* under, float from_dp, float width_dp);

  /** `page` slides back home from `from_dp` (a swipe let go short), covering `under` again. */
  static void SlideBack(ui::Element* page, ui::Element* under, float from_dp, float width_dp);

  /** Both where a finger has the page, `dx_dp` from home, at once (any running slide stops). */
  static void Follow(ui::Element* page, ui::Element* under, float dx_dp, float width_dp);

  /** Where the page under sits while the pushed page is `dx_dp` from home: -30% covered, 0 uncovered. */
  static float UnderOffsetDp(float dx_dp, float width_dp);
};

} // namespace pp::dude::view
