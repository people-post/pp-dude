#pragma once

#include "messaging/types/TranscriptViews.h"
#include "media/MediaDeviceArbiter.h"
#include "messaging/voice/AudioFilePlayer.h"
#include "messaging/voice/VoicePlayer.h"
#include "view/chat/VoiceBubbleDom.h"

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** What the voice bubbles' playback needs from the chat screen. All called on the UI thread. */
struct VoicePlaybackPorts {
  /** The voice limit: a clip longer than it is not played. */
  std::function<int()> max_seconds;
  /** The plaintext file of a voice message (made off the UI thread); `done(nullopt)` when it is not there. */
  std::function<void(const std::string& message_id, std::function<void(std::optional<std::string> path)> done)> resolve;
  /** Shows the bubble keyed `key` (VoiceElementKey) in place; nothing when the message is not on screen. */
  std::function<void(const std::string& key, const ::pp::dude::view::VoiceBubbleShown& shown)> show;
  /** Stops following the pointer of a drag on a sound file's bar (VoiceSeekDrag), without a report. */
  std::function<void()> cancel_drag;
  /** A line to tell the person (a toast). */
  std::function<void(const std::string& text)> say;
  /** A call is ringing here or going on: the call stack's own state. Nothing plays then. */
  std::function<bool()> call_live;
  /** Default: the app's UI queue. */
  std::function<void(std::function<void()>)> post_ui;
  /** The system's player for sound files sent as attachments. Default: CreatePlatformAudioFilePlayer (null: none). */
  std::function<std::unique_ptr<IAudioFilePlayer>()> make_file_player;
  /** Puts the audio session in playback before a sound file plays / hands it back after. Default: VoiceAudioSession. */
  std::function<void(bool playing)> file_session;
  /** The platform plays on once the app leaves the screen (the screen off, another app). None: it does not. */
  std::function<bool()> plays_off_screen;
};

/**
 * Plays the voice bubbles: one at a time, never during a call, stopped by an incoming call. A tap on the
 * playing bubble pauses it, on a paused one resumes it, on another one starts that one. The bubble the clip
 * belongs to is updated in place (fill width, time, play / pause icon), not redrawn.
 *
 * A sound file stopped before its end (a call, another chat or tab, another clip) keeps its spot while the app runs: its
 * card shows it paused there, and a tap goes on from there. A voice message starts again from its beginning.
 */
class VoicePlayback {
public:
  VoicePlayback(VoicePlaybackPorts ports, MediaDeviceArbiter& devices = MediaDeviceArbiter::Default());
  ~VoicePlayback();
  VoicePlayback(const VoicePlayback&) = delete;
  VoicePlayback& operator=(const VoicePlayback&) = delete;

  /** The play / pause button of `message_id` was tapped. */
  void Toggle(const std::string& message_id);
  /**
   * The same for a sound file sent as an attachment (an MP3): played by the system's player in place, one at a time
   * with the voice messages, on the loudspeaker. Only when PlaysFiles().
   */
  void ToggleFile(const std::string& message_id);
  /**
   * `mousedown` on a sound-file card's bar (`audio_seek_press`): the card whose bar may be dragged now (the one playing
   * or paused), empty when none. A drag still going is dropped first. While the pointer is followed (VoiceSeekDrag) the
   * bar and the time show the spot; on release the file jumps there once.
   */
  std::string SeekTarget();
  /** The drag on the bar of `message_id` started with the pointer at `fraction` (0..1). */
  void SeekStarted(const std::string& message_id, double fraction);
  /** The pointer moved to `fraction`: shown only, the player is not asked. */
  void SeekMoved(double fraction);
  /** The pointer was released (at `fraction`; nullopt: at the last spot shown). */
  void SeekReleased(std::optional<double> fraction);
  /** The page went away during the drag: forget it. */
  void SeekLost();
  /** Jumps the sound file of `message_id` to `fraction` (0..1) of its length. False when it is not the one playing. */
  bool SeekFile(const std::string& message_id, double fraction);
  /** This platform plays sound files in the app (else they open in the system's app). */
  bool PlaysFiles() const { return file_player_ != nullptr; }
  /** What the bubble of `message_id` shows now (for a redraw of the transcript). */
  VoiceBubbleState State(const std::string& message_id) const;
  /** Stops the clip (a tap that is still waiting for its file is forgotten too). Never waits. */
  void Stop();
  /** Stop, then run `then` once the clip has let go of the speaker (at once when nothing plays). */
  void StopThen(std::function<void()> then);
  /** A call is live: stop at once. */
  void OnCallLive();
  /**
   * The app left the screen (the screen off, another app): where the platform plays on (plays_off_screen) the clip
   * goes on; elsewhere it pauses where it is, and a tap goes on from there. A tap still waiting for its file is dropped.
   */
  void OnLeftScreen();
  /** The sound's output went away (headphones pulled out, a Bluetooth set gone): the clip pauses where it is. */
  void OnOutputLost();
  /** A clip plays or a tap is waiting for its file. */
  bool Active() const { return !current_.empty() || !resolving_.empty(); }
  void Shutdown();

private:
  void ToggleImpl(const std::string& message_id, bool file);
  void Start(const std::string& message_id, const std::string& path, bool file);
  /** Ends the sound file playing (no report comes from the system's player after a Stop). */
  void StopFile();
  void OnProgress(const std::string& message_id, uint64_t serial, int64_t position_ms, int64_t duration_ms);
  void OnEnded(const std::string& message_id, uint64_t serial, VoicePlayEnd end);
  /** `idle_text`: what the time line says once the bubble is not playing (its length), when known. */
  void Update(const std::string& message_id, const std::string& idle_text = {});
  void Say(const std::string& text) const;
  /** A drag on the bar ends where the player is, and a tap waiting for its file is dropped. */
  void DropWaiting();
  /** Pauses the clip where it is (a tap goes on), after DropWaiting. */
  void PauseHere();
  /** A sound file stopped before its end: its spot, kept for a later tap (the oldest go past kMaxSpots). */
  void KeepSpot(const std::string& message_id, int64_t position_ms, int64_t duration_ms);
  /** Shows `fraction` in the bar and the time line while dragging (the player is not asked). */
  void ShowSeekPreview(double fraction);
  void EndSeek(bool apply, std::optional<double> fraction);

  VoicePlaybackPorts ports_;
  MediaDeviceArbiter& devices_;
  std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
  std::unique_ptr<VoicePlayer> player_;
  std::unique_ptr<IAudioFilePlayer> file_player_;
  bool current_is_file_ = false; // `current_` plays through `file_player_`
  uint64_t file_serial_ = 0;     // serials of file plays: kept apart from the voice player's
  std::string current_;          // the clip started or being started
  std::string resolving_;        // a tap is waiting for its file
  uint64_t resolve_generation_ = 0;
  uint64_t serial_ = 0; // the Play() whose events count
  bool stopped_by_user_ = false;
  std::vector<std::function<void()>> after_stop_;
  bool paused_ = false;
  std::string seek_id_; // the message whose bar is dragged
  double seek_fraction_ = 0.0;
  int64_t position_ms_ = 0;
  int64_t duration_ms_ = 0;
  struct Spot {
    int64_t position_ms = 0;
    int64_t duration_ms = 0;
  };
  static constexpr size_t kMaxSpots = 32;
  std::unordered_map<std::string, Spot> spots_; // sound files stopped before their end, by message
  std::deque<std::string> spot_order_;          // spots_' keys, oldest first
};

} // namespace pp::dude::present
