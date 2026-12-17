#pragma once

#include "view/shell/Motion.h"

#include <vector>

namespace ui {
class Element;
}

namespace pp::dude::view {

/**
 * One surface sliding between shown and hidden, and what moves with it: a page pushed from the right and the page it
 * covers, the AI drawer from the left and its scrim, a sheet from the bottom and its scrim (docs/ui/WINDOW_SHELL.md
 * § Motion). Progress 0 is shown, 1 hidden. A button plays it (Play), a finger holds it where it is (Hold) and lets go
 * by playing on from there.
 *
 * Shown is where the stylesheet puts everything, and a slide that comes to rest there gives every value back to it,
 * so a page at rest has no inline transform or opacity of its own. Hidden values stay until the shell takes the page
 * away.
 *
 * Explicit animations in dp (Element::Animate, with the start given): the engine runs a CSS transition only when an
 * element's classes change, never for an inline style, and turns a percent transform into pixels from the element's
 * width when a motion starts, which a page just built does not have yet. Neither can move these pages. A running
 * animation keeps frames coming by itself (Context::GetNextUpdateDelay).
 */
class Slide {
public:
  /** How far to the left a covered page sits, in percent of the width (components.rcss, the same). */
  static constexpr float kUnderShiftPercent = 30.f;

  enum class Channel { TranslateX, TranslateY, Opacity };
  /** One thing that moves: its value (dp or opacity) when shown and when hidden. */
  struct Track {
    ui::Element* element = nullptr;
    Channel channel = Channel::TranslateX;
    float shown = 0.f;
    float hidden = 0.f;

    float At(float progress) const;
  };

  /** A page pushed from the right over `under` (null: nothing), which sits 30% left and dimmed while covered. */
  static Slide Push(ui::Element* page, ui::Element* under, float width_dp);
  /** The AI drawer in from the left over its scrim; out of sight, edge shadow and all, a window's width away. */
  static Slide Drawer(ui::Element* drawer, ui::Element* scrim, float window_width_dp);
  /** A sheet up from the bottom (`travel_dp`: the window's height) over `scrim` (null: none). */
  static Slide Sheet(ui::Element* sheet, ui::Element* scrim, float travel_dp);
  /** A page sheet (ShellLayoutRml) over its layer's `.shell-scrim`. */
  static Slide Sheet(ui::Element* sheet, float travel_dp);

  explicit Slide(MotionSpec spec) : spec_(spec) {}

  /** Adds one more thing that moves (a null element: nothing). */
  Slide& With(ui::Element* element, Channel channel, float shown, float hidden);

  /** Slides from `from` to `to` over the spec's time. */
  void Play(float from, float to) const;
  /** Holds everything at `progress` at once (a finger has it); a running slide stops. */
  void Hold(float progress) const;

  MotionSpec Spec() const { return spec_; }
  const std::vector<Track>& Tracks() const { return tracks_; }

private:
  void Run(float from, float to, float seconds) const;

  MotionSpec spec_;
  std::vector<Track> tracks_;
};

} // namespace pp::dude::view
