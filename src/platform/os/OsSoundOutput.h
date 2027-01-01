#pragma once

#include <functional>

#include "platform/types/Names.h"

namespace pp::dude::platform::os {

/**
 * Whether a sound the app plays goes on once the app leaves the screen (the screen off, another app). iOS: yes (the
 * audio background mode, the playback session); Android: no (SDL pauses its sound there); desktops: yes.
 */
bool PlaysSoundOffScreen();

/**
 * `on_lost` runs on the UI thread when the phone's sound output went away (headphones pulled out, a Bluetooth set gone:
 * the sound would move to the loudspeaker). iOS only; elsewhere it never runs. One listener: a new one replaces it, an
 * empty one clears it.
 */
void SetOnSoundOutputLost(std::function<void()> on_lost);

} // namespace pp::dude::platform::os
