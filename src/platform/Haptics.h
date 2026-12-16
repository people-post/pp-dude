#pragma once

#include "platform/types/Names.h"

namespace pp::dude::platform {

/** What a haptic says; each platform plays its own feel for it. */
enum class Haptic {
  /** Something the user did went through (a message sent). Light. */
  Confirm,
  /** A long press took hold (its menu opened, a hold-to-talk recording started). Firmer. */
  LongPress,
  /** A line was crossed while the finger moves (into or out of hold-to-talk's cancel area). The lightest. */
  Tick,
};

/**
 * A short tap felt in the hand: iOS UIFeedbackGenerator, Android View.performHapticFeedback (both follow the user's
 * own system haptics setting); nothing on desktops. Fire and forget. UI thread.
 */
void PlayHaptic(Haptic kind);

} // namespace pp::dude::platform
