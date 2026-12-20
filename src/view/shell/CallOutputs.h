#pragma once

#include "view/ShellTypes.h"

#include <string>
#include <string_view>
#include "view/types/Names.h"

namespace pp::dude::view {

/**
 * The call's audio outputs as the view draws them: the Audio key and its menu (CallOutputControl::Menu), the outputs
 * the device has now with the one the call is heard on. One icon and one name per kind (CallOutputEntry::kind).
 */

/** The icon for an output kind: the phone for the earpiece, headphones, Bluetooth; the loudspeaker otherwise. */
inline const char* CallOutputIcon(const std::string_view kind) {
  if (kind == "earpiece") {
    return "../icons/v2/phone.svg";
  }
  if (kind == "wired") {
    return "../icons/v2/headphones.svg";
  }
  if (kind == "bluetooth") {
    return "../icons/v2/bluetooth.svg";
  }
  return "../icons/v2/speaker.svg"; // the loudspeaker, and an output the OS names no further
}

/** The text key naming an output kind in the Audio menu. */
inline const char* CallOutputTextKey(const std::string_view kind) {
  if (kind == "earpiece") {
    return "call.output.earpiece";
  }
  if (kind == "speaker") {
    return "call.output.speaker";
  }
  if (kind == "wired") {
    return "call.output.wired";
  }
  if (kind == "bluetooth") {
    return "call.output.bluetooth";
  }
  return "call.output.other";
}

/** The output the call is heard on now; nullptr when the OS reports none of the listed ones. */
inline const CallOutputEntry* CurrentCallOutput(const CallInProgressState& call) {
  for (const CallOutputEntry& entry : call.outputs) {
    if (entry.current) {
      return &entry;
    }
  }
  return nullptr;
}

/** The Audio key's icon: the output heard now (the loudspeaker's while the OS reports none). */
inline const char* CallAudioKeyIcon(const CallInProgressState& call) {
  const CallOutputEntry* current = CurrentCallOutput(call);
  return CallOutputIcon(current ? std::string_view{current->kind} : std::string_view{"speaker"});
}

/** The Audio key is lit while the call is heard anywhere but the earpiece (as the speaker toggle is on the speaker). */
inline bool CallAudioKeyLit(const CallInProgressState& call) {
  const CallOutputEntry* current = CurrentCallOutput(call);
  return current && current->kind != "earpiece";
}

/** A key for the output control shows: the speaker toggle or the Audio key (a kept failed page has neither). */
inline bool CallShowsOutputKey(const CallInProgressState& call) {
  return !call.failed_kept && call.output_control != CallOutputControl::None;
}

} // namespace pp::dude::view
