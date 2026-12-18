#pragma once

#include <ui/base/Tween.h>

namespace pp::dude::view {

/**
 * How long one kind of shell motion runs. Every move of that kind reads it here: the slide itself (Slide), a gesture
 * let go, and the wait before the shell takes the page away (ShellHost's dismiss). docs/ui/WINDOW_SHELL.md § Motion.
 */
struct MotionSpec {
  float seconds = 0.f;

  /** How long the shell waits for this motion before it takes what moved out of the page. */
  constexpr int CommitDelayMs() const { return static_cast<int>(seconds * 1000.f + 0.5f); }
};

/** The shell's motions, one place: what moves alike runs alike. All ease out on one curve. */
struct Motion {
  /** A page pushed from the right (a chat, a pushed page, a settings page), and back out. */
  static constexpr MotionSpec kPush{0.3f};
  /** A sheet rising from the bottom, and back down. Its stops move its top edge as long (components.rcss). */
  static constexpr MotionSpec kSheet{0.3f};
  /** The AI drawer in from the left, and back out. */
  static constexpr MotionSpec kDrawer{0.25f};
  /** A dropped floater to its side: the call chip (ShellCallChromeGesture), the AI dot (ShellAiDot). */
  static constexpr MotionSpec kSnap{0.25f};
  /** The phone tab bar's pill to the chosen segment (TabPillMotion), from wherever it is. */
  static constexpr MotionSpec kTabSlide{0.28f};
  /** A press's swell under the finger (components.rcss, Press, runs it: its :active transition, cubic-out). A round
   *  button's action waits for it on a quick tap (RoundButtonPress), so the press is seen before the button goes. */
  static constexpr MotionSpec kPress{0.1f};
  /** The phone's "+" card growing out of its button, a little past its size, and settling (components.rcss runs it:
   *  context-menu-pop). Its own curve: the overshoot is the point. */
  static constexpr MotionSpec kMenuPop{0.4f};
  /** The "+" card shrinking back into its button (components.rcss: context-menu-pop-out); ContextMenuHost takes its
   *  layer away after it. */
  static constexpr MotionSpec kMenuClose{0.16f};

  /** The one curve: fast off the mark, settling at the end. */
  static ui::Tween Curve() { return ui::Tween(ui::Tween::Cubic, ui::Tween::Out); }
};

} // namespace pp::dude::view
