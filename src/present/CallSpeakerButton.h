#pragma once

#include "media/AudioSession.h"
#include "media/types/IMediaView.h"

#include "view/ShellTypes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** A speaker tap whose route change the media engine runs later (Android: around the mic). */
struct CallSpeakerTap {
  bool on = false;
  int64_t at_ms = 0;
};

/** A tap whose route change has not started is shown at most this long, then the route as it is. */
inline constexpr int64_t kSpeakerTapShownMs = 1500;

/**
 * A tap handed to the media engine is shown (its value, not the choice) while its route change runs, while it waits
 * behind the engine reopening or rebuilding the audio devices (`reopening`: that can take seconds, and the button must
 * not flicker back), or while it waits at most kSpeakerTapShownMs.
 */
inline bool CallSpeakerTapShown(const std::optional<CallSpeakerTap>& tap, const IMediaView::AudioRouteChange state,
                                const bool reopening, const int64_t now_ms) {
  if (!tap) {
    return false;
  }
  return state == IMediaView::AudioRouteChange::Running ||
         (state == IMediaView::AudioRouteChange::Queued && (reopening || now_ms - tap->at_ms < kSpeakerTapShownMs));
}

/** The tapped value while CallSpeakerTapShown, else the speaker choice (`route_on`, AudioSession::IsSpeakerphoneOn). */
inline bool CallSpeakerButtonOn(const std::optional<CallSpeakerTap>& tap, const IMediaView::AudioRouteChange state,
                                const bool reopening, const int64_t now_ms, const bool route_on) {
  return CallSpeakerTapShown(tap, state, reopening, now_ms) ? tap->on : route_on;
}

/**
 * After a speaker tap the OS's output follows within a moment (Android reads it back once a second): until then the
 * button shows the tap, and a difference between the two is not yet a switch that did not take.
 */
inline constexpr int64_t kSpeakerOutputSettleMs = 2000;

/** What the speaker button shows. */
struct CallSpeakerView {
  /** Lit: the call is heard on the loudspeaker. A tap asks for the other route. */
  bool on = false;
  /** The choice and the output differ (Speaker chosen, heard on the earpiece; or the reverse): the switch did not
   *  take. The button reads as pending and its label says so; a tap asks again. */
  bool pending = false;
  /** The button's label, a catalog key: Speaker, the headset heard instead (by name), or "not switched". */
  const char* label_key = "call.control.speaker";
};

/**
 * The button from the speaker choice (`wanted`: the tap being applied, else IsSpeakerphoneOn) and where the call is
 * heard (AudioSession::CurrentOutput). `settling`: a tap is being applied, or was made under kSpeakerOutputSettleMs
 * ago. Unknown (no call or ringback holds the session; desktop), or settling: the choice. Speaker / Earpiece: the
 * output, pending when the choice differs. Wired / Bluetooth: unlit (the sound is not on the loudspeaker), the label
 * names the headset; a tap asks for the loudspeaker. Other (AirPlay, a car): unlit, the plain label.
 */
inline CallSpeakerView CallSpeakerViewFor(const bool wanted, const bool settling,
                                          const AudioSession::AudioOutput output) {
  using Output = AudioSession::AudioOutput;
  if (settling || output == Output::Unknown) {
    return {.on = wanted};
  }
  switch (output) {
    case Output::Speaker:
    case Output::Earpiece: {
      const bool on = output == Output::Speaker;
      if (on != wanted) {
        return {.on = on, .pending = true, .label_key = "call.control.speaker_not_switched"};
      }
      return {.on = on};
    }
    case Output::Wired:
      return {.label_key = "call.control.speaker_headphones"};
    case Output::Bluetooth:
      return {.label_key = "call.control.speaker_bluetooth"};
    case Output::Unknown:
    case Output::Other:
      break;
  }
  return {};
}

/** A word for the log line of the speaker button's change. */
inline const char* AudioOutputName(const AudioSession::AudioOutput output) {
  using Output = AudioSession::AudioOutput;
  switch (output) {
    case Output::Earpiece:
      return "earpiece";
    case Output::Speaker:
      return "speaker";
    case Output::Wired:
      return "wired";
    case Output::Bluetooth:
      return "bluetooth";
    case Output::Other:
      return "other";
    case Output::Unknown:
      break;
  }
  return "unknown";
}

/** AudioOutputName's inverse, for the Audio menu's choice; nothing for a word that names no output. */
inline std::optional<AudioSession::AudioOutput> AudioOutputFromName(const std::string& name) {
  using Output = AudioSession::AudioOutput;
  for (const Output output : {Output::Earpiece, Output::Speaker, Output::Wired, Output::Bluetooth, Output::Other}) {
    if (name == AudioOutputName(output)) {
      return output;
    }
  }
  return std::nullopt;
}

/**
 * The call's output control from the outputs the device has now (the audio owner's, read from the OS): none with one
 * output (a tablet with no earpiece), the Audio menu when a headset, Bluetooth or another output is among them, else
 * the speaker toggle. A platform that lists no outputs keeps the toggle where it has one (`supports_toggle`).
 */
inline CallOutputControl CallOutputControlFor(const std::vector<AudioSession::AudioOutput>& outputs,
                                              const bool supports_toggle) {
  using Output = AudioSession::AudioOutput;
  if (outputs.empty()) {
    return supports_toggle ? CallOutputControl::Toggle : CallOutputControl::None;
  }
  int known = 0;
  bool other = false;
  for (const Output output : outputs) {
    if (output == Output::Unknown) {
      continue;
    }
    ++known;
    other = other || (output != Output::Earpiece && output != Output::Speaker);
  }
  if (known <= 1) {
    return CallOutputControl::None;
  }
  return other ? CallOutputControl::Menu : CallOutputControl::Toggle;
}

/** The Audio menu's entries: each output there is, in the OS's order, `current` where the call is heard now. */
inline std::vector<CallOutputEntry> CallOutputEntriesFor(const std::vector<AudioSession::AudioOutput>& outputs,
                                                         const AudioSession::AudioOutput current) {
  std::vector<CallOutputEntry> entries;
  for (const AudioSession::AudioOutput output : outputs) {
    if (output != AudioSession::AudioOutput::Unknown) {
      entries.push_back({.kind = AudioOutputName(output), .current = output == current});
    }
  }
  return entries;
}

/** How a speaker tap changes the route (CallPresenter::ToggleSpeaker). */
struct CallSpeakerTapPlan {
  /** The media engine changes the route around the mic (closed first, reopened after): Android with media up. */
  bool around_the_mic = false;
  /** The route changes now, then the engine reopens its devices (the old order; developer check of the rebuild). */
  bool reopen_after = false;
};

/**
 * `needs_reopen`: the platform loses the mic on a route change and media is up (Android). `dev_old_order`: the
 * developer trigger asks for the old order this once. Elsewhere the route just changes.
 */
inline CallSpeakerTapPlan PlanCallSpeakerTap(const bool needs_reopen, const bool dev_old_order) {
  if (!needs_reopen) {
    return {};
  }
  return dev_old_order ? CallSpeakerTapPlan{.reopen_after = true} : CallSpeakerTapPlan{.around_the_mic = true};
}

} // namespace pp::dude::present
