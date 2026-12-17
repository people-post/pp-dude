#pragma once

#include <ui/base/ObserverPtr.h>

#include <cstddef>
#include <optional>

namespace ui {
class Element;
class Event;
} // namespace ui

namespace pp::dude::view {

/**
 * Edit Home's drag, like iOS: the held row is lifted (a little larger, above the others, with a shadow) and follows the
 * finger; a row it passes slides into its new slot; on release it settles into its own. Everything moves on
 * `transform` (layout and the slot maths stay put) and only while a row is held or settling. The order itself is the
 * owner's: this class reads the rows on the page and moves them. UI thread.
 */
class HomeEditDrag {
public:
  /** A new drag: the finger's place on the row is taken on its first move. */
  void Start();
  /**
   * A move of the drag handle (`event`); `held` is the held widget's slot. The slot whose centre is nearest the finger,
   * or none when the rows cannot be read. Call Follow after the owner has moved the widget there.
   */
  std::optional<size_t> Nearest(ui::Event& event, size_t held);
  /**
   * The held widget went from slot `from` to `to` (the list keeps its elements by position: each row in between now
   * shows the widget one slot over, so it starts where that widget was drawn and slides home); the held row, now at
   * `to`, follows the finger.
   */
  void Follow(size_t from, size_t to);
  /** The release: the held row (at slot `held`, if any) settles into its slot and comes back to its size. */
  void End(std::optional<size_t> held);

private:
  ui::ObserverPtr<ui::Element> card_;
  /** Where on the held row the finger is, px from its centre; set on the first move (grabbed_). */
  float grab_px_ = 0.f;
  bool grabbed_ = false;
  /** The finger's row centre from the last move, px, kept between the first and last slots. */
  float held_px_ = 0.f;
};

} // namespace pp::dude::view
