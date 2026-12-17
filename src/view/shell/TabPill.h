#pragma once

#include "view/shell/TabPillMotion.h"

#include <ui/dom/Element.h>

#include <functional>
#include <string>

namespace pp::dude::view {

/**
 * The phone tab bar's pill in the document (docs/ui/WINDOW_SHELL.md § Phone tabs): writes TabPillMotion's pose onto
 * the pill the bar has now, as its inline `left`, `width` and `transform`. The segments say where it goes: each
 * `.shell-nav-tab` in the capsule carries `tab="<nav_tab>"`, and the pill takes the chosen one's share of the track, so
 * another segment is one more button. The shell calls it; it says when frames must keep coming, since an idle phone
 * draws none of its own.
 */
class TabPill {
public:
  using Clock = TabPillMotion::Clock;

  explicit TabPill(std::function<Clock::time_point()> now);

  /** The bar was mounted into `document` showing `tab` (a `nav_tab` value), before the engine styled it: the new pill
   *  takes the pose of the moment, and slides on if `tab` is a new segment. True while frames must keep coming. */
  bool OnBarMounted(ui::Element* document, const std::string& tab);

  /** The chosen segment was tapped again: the pill swells and settles, a round button's press. True as OnBarMounted. */
  bool OnPressedAgain(ui::Element* document);

  /** One frame went by. True while frames must keep coming. */
  bool OnFrame(ui::Element* document);

private:
  /** Writes the pose at `now` onto the pill; true while it still moves. */
  bool Apply(ui::Element* document, Clock::time_point now);

  std::function<Clock::time_point()> now_;
  TabPillMotion motion_;
  float share_ = 1.f;   // one segment's share of the track, from the bar last mounted
  bool moving_ = false; // the last pose written was not the resting one
};

} // namespace pp::dude::view
