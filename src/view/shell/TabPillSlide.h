#pragma once

#include <string>

namespace pp::dude::view {

/**
 * The phone tab bar's sliding pill (docs/ui/WINDOW_SHELL.md § Phone tabs): the glass capsule's pill moves from the
 * segment it showed to the one just chosen. The decisions, without any DOM.
 *
 * The shell rebuilds the bar's markup on every tab switch, so the pill is a new element each time, and the engine
 * starts a transition only when a class changes on an element it has already styled. So a new pill is drawn with a
 * "from" class at the segment it last showed, held there for kHoldFrames frames, and then the class goes: that change
 * slides it to the chosen segment. A bar drawn again on the same segment (any other rebuild) starts where it is.
 */
class TabPillSlide {
public:
  /** Frames a new pill stays at its old segment before it slides: one styled frame is needed; the second covers the
   *  frame the bar was built in. */
  static constexpr int kHoldFrames = 2;

  /** The bar was drawn showing `tab` (a `nav_bar_tab` value: home, sessions, me). The segment the new pill starts at,
   *  "" when it starts where it belongs (the first bar, or the same segment again). */
  std::string OnBarDrawn(const std::string& tab) {
    from_.clear();
    hold_ = 0;
    if (!shown_.empty() && shown_ != tab) {
      from_ = shown_;
      hold_ = kHoldFrames;
    }
    shown_ = tab;
    return from_;
  }

  /** One frame went by. The segment whose "from" class goes now, once, else "". */
  std::string OnFrame() {
    if (hold_ <= 0 || --hold_ > 0) {
      return {};
    }
    std::string done;
    done.swap(from_);
    return done;
  }

  /** A pill waits at its old segment: frames must keep coming until it slides. */
  bool Waiting() const { return hold_ > 0; }

private:
  std::string shown_;
  std::string from_;
  int hold_ = 0;
};

} // namespace pp::dude::view
