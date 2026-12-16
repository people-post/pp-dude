#pragma once

#include "messaging/types/TranscriptViews.h"
#include "messaging/voice/VoiceFile.h"
#include "view/chat/TranscriptMarkup.h"
#include "view/chat/VoiceBubbleMarkup.h"

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** What the bubble's number line says: the length, or "position / length" while it is playing or paused. */
std::string VoiceBubbleTimeText(const VoiceBubbleState& state, int64_t named_duration_ms);

/** Fill width in percent (0..100) for a playing / paused bubble, 0 when idle. */
int VoiceBubbleFillPercent(const VoiceBubbleState& state);

/**
 * The play / pause bubble of a voice message (VoiceCardRml) as `state` shows it. `duration_ms`: the length from the file name, already clamped to the voice limit. `click_arg`: the message id escaped
 * for a click handler's argument (the transcript's JsArgInAttribute). `state`: what is playing now, so a redraw keeps
 * the progress. VoicePlayback moves the played layer (`vf-`) and the knob (`vn-`) by percent.
 * `pending_overlay_rml`: a voice message being sent: the upload disc (and the ✕ of a failure), laid over the play button's
 * place and the card's corner without taking any room, so the bubble is the size of the sent one.
 */
std::string VoiceBubbleRml(const std::string& message_id, const std::string& click_arg, int64_t duration_ms,
                           const VoiceBubbleState& state, const VoiceBubbleFace& face,
                           const std::string& pending_overlay_rml = std::string());

/** What a sound file's music card shows besides its controls. */
struct AudioCardFace {
  std::string title;       // the file's own title, else its name
  std::string subtitle;    // "Artist · 10.3 MB", or the size alone
  std::string cover_path;  // a small JPEG of its embedded picture ("": the music-note placeholder)
  int64_t duration_ms = 0; // its length from its tags (0: unknown, the time stays empty until it plays)
  std::string clock_rml;   // the send time at the card's bottom right (built by the transcript; "": none)
};

/**
 * A sound file's music card (AudioCardRml) as `state` shows it: the time is the length from its tags until it plays.
 * The button, bar and time keep the voice message's element ids, so VoicePlayback updates them.
 */
std::string AudioFileBubbleRml(const std::string& message_id, const std::string& click_arg, const AudioCardFace& face,
                               const VoiceBubbleState& state);

} // namespace pp::dude::present
