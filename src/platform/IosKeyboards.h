#pragma once

namespace pp::dude::platform {

/**
 * iOS: the app takes text from the system keyboard only (docs/architecture/PLATFORMS.md § Keyboards). A third-party
 * keyboard with full access can send what is typed off the device, so the app refuses the keyboard extension point;
 * the system keyboard, its emoji and dictation stay. There is no setting to allow them.
 *
 * Anchors IosKeyboards.mm: nothing else references it, so the linker would drop it from the static library.
 */
void LinkIosKeyboards();

} // namespace pp::dude::platform
