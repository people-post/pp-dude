#pragma once

#include "media/AudioSession.h"
#include "media/types/IMediaView.h"

#include <cstdint>
#include <optional>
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
