#pragma once

#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {

/**
 * How a short one-shot sound that is not a call's (the "call ended" tone) reaches the speaker on this platform.
 * Chosen per platform so it never fights a call's audio (DEV/PLAN: the tone is played after the call's devices closed).
 */
enum class OneShotSoundRoute {
  /** Nowhere safe to play it: silent (Android: its call route and mic are released on the OS's own schedule). */
  None,
  /** The OS's system sound (iOS): follows the ring / silent switch and never touches the app's audio session. */
  SystemSound,
  /** A lease on the shared speaker through the media device arbiter, like the ringtone (desktop: the OS volume and mute). */
  SharedSpeaker,
};

OneShotSoundRoute CurrentOneShotSoundRoute();

/**
 * OneShotSoundRoute::SystemSound only: plays the sound file `path` (WAV / CAF, up to 30 s) once, without waiting for it.
 * False when it cannot be played (no such route, no file, the system refused). Any thread.
 */
bool PlaySystemSoundOnce(const std::string& path);

} // namespace pp::dude::platform
