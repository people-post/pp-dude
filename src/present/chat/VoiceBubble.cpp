#include "present/chat/VoiceBubble.h"

#include <algorithm>
#include <cstdint>
#include "present/types/Names.h"

namespace pp::dude::present {

std::string VoiceBubbleTimeText(const VoiceBubbleState& state, const int64_t named_duration_ms) {
  if (!state.playing && !state.paused) {
    return FormatVoiceDuration(named_duration_ms);
  }
  const int64_t total = state.duration_ms > 0 ? state.duration_ms : named_duration_ms;
  // Position counts up from 0:00 (not rounded up like a length).
  const int64_t seconds = std::max<int64_t>(0, state.position_ms) / 1000;
  const std::string position =
      std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
  return position + " / " + FormatVoiceDuration(total);
}

int VoiceBubbleFillPercent(const VoiceBubbleState& state) {
  if ((!state.playing && !state.paused) || state.duration_ms <= 0) {
    return 0;
  }
  return static_cast<int>(std::clamp<int64_t>(state.position_ms * 100 / state.duration_ms, 0, 100));
}

std::string VoiceBubbleRml(const std::string& message_id, const std::string& click_arg, const int64_t duration_ms,
                           const VoiceBubbleState& state, const VoiceBubbleFace& face,
                           const std::string& pending_overlay_rml) {
  return VoiceCardRml(message_id, click_arg,
                      {.running = state.playing && !state.paused,
                       .fill_percent = VoiceBubbleFillPercent(state),
                       .time_text = VoiceBubbleTimeText(state, duration_ms)},
                      face, pending_overlay_rml);
}

std::string AudioFileBubbleRml(const std::string& message_id, const std::string& click_arg, const AudioCardFace& face,
                               const VoiceBubbleState& state) {
  const bool started = state.playing || state.paused;
  return AudioCardRml(
      message_id, click_arg,
      {.title = face.title, .subtitle = face.subtitle, .cover_path = face.cover_path, .clock_rml = face.clock_rml},
      {.running = state.playing && !state.paused,
       .fill_percent = VoiceBubbleFillPercent(state),
       .time_text = started ? VoiceBubbleTimeText(state, face.duration_ms)
                            : (face.duration_ms > 0 ? FormatVoiceDuration(face.duration_ms) : std::string())});
}

} // namespace pp::dude::present
