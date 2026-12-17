#pragma once

#include <chrono>
#include <optional>

namespace pp::dude::view {

/**
 * Where the phone tab bar's pill is, and how big, at any moment (docs/ui/WINDOW_SHELL.md § Phone tabs). The decisions,
 * without any DOM: TabPill writes the pose onto whichever pill element the bar has now.
 *
 * The shell rebuilds the bar's markup on every tab switch and on many other changes, so the pill element comes and goes
 * while it moves. The motion is a function of time kept here, not a CSS transition on one element: a new pill is drawn
 * at the pose of the moment, and a slide or a press goes on through any rebuild. A slide starts from wherever the pill
 * is when the chosen segment changes, also in the middle of another slide.
 */
class TabPillMotion {
public:
  using Clock = std::chrono::steady_clock;

  /** The pill's left edge as a share of its track (0 = the first segment), and its scale (1 = at rest). */
  struct Pose {
    float left = 0.f;
    float scale = 1.f;
  };

  /** How much a press swells the pill: less than a round button's 112 % (docs/ui/INPUT.md), as the pill is wide. */
  static constexpr float kPressScale = 1.08f;

  /** The pill belongs at `left` (a share of the track). The first place is taken at once; a new one is slid to from
   *  the pose at `now`; the same one changes nothing. */
  void MoveTo(float left, Clock::time_point now);

  /** A tap on the chosen segment: the pill swells as a round button does under the finger, and settles back. */
  void Press(Clock::time_point now);

  Pose At(Clock::time_point now) const;

  /** Still sliding or swelling at `now`: frames must keep coming. */
  bool Moving(Clock::time_point now) const;

private:
  float SlideLeft(Clock::time_point now) const;
  float PressScale(Clock::time_point now) const;

  bool placed_ = false;
  float from_ = 0.f;
  float to_ = 0.f;
  Clock::time_point slide_started_{};
  std::optional<Clock::time_point> pressed_at_;
};

} // namespace pp::dude::view
