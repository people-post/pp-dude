#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pp::dude::view {

// A voice message's bubble and a sound file's music card (markup). What plays now is the presenter's (VoicePlayShown).

/** An id safe to use in markup and element lookups: letters, digits, '-' and '_' only. */
std::string VoiceElementKey(const std::string& message_id);

/** Bars in a voice message's waveform. */
inline constexpr int kVoiceWaveBars = 42;

/**
 * Bar heights in dp (4..28) of a voice message's waveform. The file is not decoded to draw the bubble, so the shape is
 * synthetic: a smooth random walk seeded by the message id, so the same message always draws the same bars.
 */
std::vector<int> VoiceWaveformHeights(const std::string& message_id, int count = kVoiceWaveBars);

/** How a bubble's player shows: playing (not paused), how much is played, and the number line. */
struct VoicePlayShown {
  bool running = false;
  int fill_percent = 0; // 0..100
  std::string time_text;
};

/** Who sent a voice message and when: the bubble's avatar, mic badge colours and clock. */
struct VoiceBubbleFace {
  bool ours = false;
  std::string letter = "?"; // the letter avatar's letter
  int tone = 0;             // its colour (avatar-tone-N)
  std::string icon_path;    // the cached profile photo ("": the letter shows)
  std::string clock;        // "14:05" (empty: no time shown)
  std::string route_icon;   // the "how it travelled" icon markup shown before the clock (empty: none)
};

/**
 * The play / pause bubble of a voice message, WhatsApp-like: the sender's avatar with a mic badge, a play button and a
 * waveform with a knob on one row, the number line under the waveform and the clock at the bottom right. `click_arg`:
 * the message id escaped for a click handler's argument (JsArgInAttribute). The played layer (`vf-`) and the knob
 * (`vn-`) move by percent (ShowVoiceBubble). `pending_overlay_rml`: a voice message being sent: the upload disc (and
 * the ✕ of a failure), laid over the play button's place and the card's corner without taking any room, so the bubble
 * is the size of the sent one.
 */
std::string VoiceCardRml(const std::string& message_id, const std::string& click_arg, const VoicePlayShown& shown,
                         const VoiceBubbleFace& face, const std::string& pending_overlay_rml = std::string());

/** What a sound file's music card shows besides its controls. */
struct AudioCardLook {
  std::string title;      // the file's own title, else its name
  std::string subtitle;   // "Artist · 10.3 MB", or the size alone
  std::string cover_path; // a small JPEG of its embedded picture ("": the music-note placeholder)
  std::string clock_rml;  // the send time at the card's bottom right ("": none)
};

/**
 * A sound file sent as an attachment (an MP3), played in place: a small music card. The cover on the left, the title
 * and subtitle (one line each, ellipsised) on the right; under them the play / pause button, a bar that takes the
 * room left and the time in a fixed width ("0:12 / 3:40"), so nothing runs past the card. The button, bar and time
 * keep the voice message's element ids; the click calls play_audio_file.
 */
std::string AudioCardRml(const std::string& message_id, const std::string& click_arg, const AudioCardLook& face,
                         const VoicePlayShown& shown);

} // namespace pp::dude::view
