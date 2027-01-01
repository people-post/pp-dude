#include "present/chat/VoicePlayback.h"
#include "view/ViewSystem.h"

#include "common/Logger.h"
#include "common/runtime/AppRuntime.h"
#include "present/chat/VoiceBubble.h"
#include "voice_binding/VoiceAudioSession.h"
#include "voice_binding/VoiceDevices.h"
#include "messaging/voice/VoiceFile.h"

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

logging::Logger& Log() {
  static logging::Logger log = logging::getLogger("VoicePlayback");
  return log;
}

} // namespace

VoicePlayback::VoicePlayback(VoicePlaybackPorts ports, MediaDeviceArbiter& devices)
    : ports_(std::move(ports)), devices_(devices) {
  if (!ports_.post_ui) {
    ports_.post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); };
  }
  // The clip thread may outlive this object (Shutdown stops the player without joining): its callbacks hold their
  // own copy of `post` and touch `this` only on the UI thread, after the alive check.
  const auto alive = alive_;
  const auto post = ports_.post_ui;
  VoicePlayerCallbacks callbacks;
  callbacks.on_progress = [this, alive, post](const std::string& id, const uint64_t serial, const int64_t position_ms,
                                              const int64_t duration_ms) {
    post([this, alive, id, serial, position_ms, duration_ms]() {
      if (alive->load()) {
        OnProgress(id, serial, position_ms, duration_ms);
      }
    });
  };
  callbacks.on_ended = [this, alive, post](const std::string& id, const uint64_t serial, const VoicePlayEnd end) {
    post([this, alive, id, serial, end]() {
      if (alive->load()) {
        OnEnded(id, serial, end);
      }
    });
  };
  player_ = std::make_unique<VoicePlayer>([this]() { return voice_binding::CreateArbiterVoicePlaybackSink(devices_); },
                                          std::move(callbacks));
  file_player_ = ports_.make_file_player ? ports_.make_file_player() : CreatePlatformAudioFilePlayer();
  if (!ports_.file_session) {
    ports_.file_session = [](const bool playing) {
      if (playing) {
        voice_binding::VoiceAudioSession::ActivateForPlayback();
      } else {
        voice_binding::VoiceAudioSession::Release();
      }
    };
  }
}

VoicePlayback::~VoicePlayback() {
  Shutdown();
}

void VoicePlayback::Shutdown() {
  EndSeek(false, std::nullopt);
  alive_->store(false);
  player_.reset();
  if (file_player_) {
    StopFile();
    file_player_.reset();
  }
}

void VoicePlayback::StopFile() {
  if (file_player_ && current_is_file_ && !current_.empty()) {
    file_player_->Stop();
    ports_.file_session(false);
  }
}

void VoicePlayback::Say(const std::string& text) const {
  if (ports_.say) {
    ports_.say(text);
  }
}

VoiceBubbleState VoicePlayback::State(const std::string& message_id) const {
  VoiceBubbleState state;
  if (message_id.empty()) {
    return state;
  }
  if (message_id != current_) {
    if (auto it = spots_.find(message_id); it != spots_.end()) {
      state.paused = true; // a sound file stopped before its end: shown paused at its spot
      state.position_ms = it->second.position_ms;
      state.duration_ms = it->second.duration_ms;
    }
    return state;
  }
  state.playing = !paused_;
  state.paused = paused_;
  state.position_ms = position_ms_;
  state.duration_ms = duration_ms_;
  return state;
}

void VoicePlayback::Toggle(const std::string& message_id) {
  ToggleImpl(message_id, /*file=*/false);
}

void VoicePlayback::ToggleFile(const std::string& message_id) {
  if (file_player_) {
    ToggleImpl(message_id, /*file=*/true);
  }
}

void VoicePlayback::ToggleImpl(const std::string& message_id, const bool file) {
  if (message_id.empty() || !player_ || message_id == resolving_) {
    return;
  }
  if (message_id == current_) {
    if (paused_) {
      current_is_file_ ? file_player_->Resume() : player_->Resume();
      paused_ = false;
    } else {
      current_is_file_ ? file_player_->Pause() : player_->Pause();
      paused_ = true;
    }
    Update(message_id);
    return;
  }
  if (ports_.call_live && ports_.call_live()) {
    if (file) {
      Log().info << "sound attachment tap: route=in-app player, not played: a call is live";
    }
    Say(ViewText("chat.voice.play_in_call")); // not during a call
    return;
  }
  if (!ports_.resolve) {
    return;
  }
  if (file) {
    // The next device log tells a tap that never got here from one the player could not start (#111).
    Log().info << "sound attachment tap: route=in-app player";
  }
  resolving_ = message_id;
  const uint64_t generation = ++resolve_generation_;
  const auto alive = alive_;
  ports_.resolve(message_id, [this, alive, message_id, generation, file](std::optional<std::string> path) {
    if (!alive->load()) {
      return;
    }
    // A Stop (or another tap) in the meantime cancelled this one: its file is not played late.
    if (generation != resolve_generation_ || resolving_ != message_id) {
      return;
    }
    resolving_.clear();
    if (!path) {
      if (file) {
        Log().warning << "sound attachment: no file to play (the stored copy could not be opened)";
      }
      Say(ViewText(file ? "chat.attachment.audio_cannot_play" : "chat.voice.cannot_play"));
      return;
    }
    Start(message_id, *path, file);
  });
}

void VoicePlayback::Start(const std::string& message_id, const std::string& path, const bool file) {
  const std::string before = current_;
  const std::string before_length = duration_ms_ > 0 ? FormatVoiceDuration(duration_ms_) : std::string();
  if (!before.empty() && before != message_id && current_is_file_) {
    KeepSpot(before, position_ms_, duration_ms_); // replaced before its end: StopFile reports nothing
  }
  // One at a time across both players: a file playing goes now; a voice clip is replaced by the voice player itself,
  // or stopped here when a file takes over (its late end is ignored: another id is current by then).
  StopFile();
  if (file && !before.empty() && !current_is_file_) {
    player_->Stop();
  }
  current_is_file_ = file;
  current_ = message_id;
  stopped_by_user_ = false;
  paused_ = false;
  position_ms_ = 0;
  duration_ms_ = 0;
  if (!before.empty() && before != message_id) {
    Update(before, before_length); // the clip it replaces goes back to idle
  }
  Update(message_id);
  if (!file) {
    serial_ = player_->Play(message_id, path, ports_.max_seconds ? ports_.max_seconds() : 120);
    return;
  }
  serial_ = (uint64_t{1} << 63) | ++file_serial_;
  const uint64_t serial = serial_;
  const auto alive = alive_;
  const auto post = ports_.post_ui;
  AudioFilePlayerCallbacks callbacks;
  callbacks.on_progress = [this, alive, post, message_id, serial](const int64_t position_ms,
                                                                  const int64_t duration_ms) {
    post([this, alive, message_id, serial, position_ms, duration_ms]() {
      if (alive->load()) {
        OnProgress(message_id, serial, position_ms, duration_ms);
      }
    });
  };
  callbacks.on_ended = [this, alive, post, message_id, serial](const VoicePlayEnd end) {
    post([this, alive, message_id, serial, end]() {
      if (alive->load()) {
        OnEnded(message_id, serial, end);
      }
    });
  };
  ports_.file_session(true); // loudspeaker, also with the silent switch on (not the earpiece a call left)
  if (!file_player_->Play(path, std::move(callbacks))) {
    Log().warning << "sound attachment: the player did not start";
    OnEnded(message_id, serial, VoicePlayEnd::Unplayable);
    return;
  }
  auto spot = spots_.find(message_id);
  if (spot == spots_.end()) {
    return;
  }
  const Spot from = spot->second;
  spots_.erase(spot);
  std::erase(spot_order_, message_id);
  // On from where it stopped; a refused jump plays it from its start.
  if (auto sought = file_player_->Seek(static_cast<double>(from.position_ms) / 1000.0); !sought) {
    Log().warning << "sound attachment: its spot could not be taken up again";
    return;
  }
  position_ms_ = from.position_ms;
  duration_ms_ = from.duration_ms;
  Update(message_id);
}

void VoicePlayback::KeepSpot(const std::string& message_id, const int64_t position_ms, const int64_t duration_ms) {
  if (message_id.empty() || position_ms <= 0 || duration_ms <= 0) {
    return; // nothing heard yet, or the length not known: it starts again from the beginning
  }
  if (spots_.insert_or_assign(message_id, Spot{.position_ms = position_ms, .duration_ms = duration_ms}).second) {
    spot_order_.push_back(message_id);
  }
  while (spot_order_.size() > kMaxSpots) {
    spots_.erase(spot_order_.front());
    spot_order_.pop_front();
  }
}

void VoicePlayback::Stop() {
  EndSeek(false, std::nullopt);
  resolving_.clear();
  ++resolve_generation_;
  if (player_ && !current_.empty()) {
    stopped_by_user_ = true;
    if (current_is_file_) {
      // The system's player says nothing after a Stop: its end is reported here, on the next UI turn (after a
      // StopThen has queued what waits for it). That end hands the session back, once: not here too (a second
      // release could end a session a call took in between).
      file_player_->Stop();
      const auto alive = alive_;
      ports_.post_ui([this, alive, id = current_, serial = serial_]() {
        if (alive->load()) {
          OnEnded(id, serial, VoicePlayEnd::Stopped);
        }
      });
      return;
    }
    player_->Stop();
  }
}

void VoicePlayback::StopThen(std::function<void()> then) {
  const bool playing = !current_.empty();
  Stop();
  if (!playing) {
    if (then) {
      then();
    }
    return;
  }
  after_stop_.push_back(std::move(then)); // runs when the clip has ended: its speaker is closed by then
}

void VoicePlayback::OnCallLive() {
  Stop();
}

void VoicePlayback::OnLeftScreen() {
  // With nobody there: a drag's release may never come, and a file arriving late does not start by itself.
  DropWaiting();
  if (ports_.plays_off_screen && ports_.plays_off_screen()) {
    if (!current_.empty() && !paused_) {
      Log().info << "playback goes on off screen file=" << (current_is_file_ ? 1 : 0);
    }
    return;
  }
  PauseHere();
}

void VoicePlayback::OnOutputLost() {
  if (!current_.empty() && !paused_) {
    Log().info << "playback paused: its output went away";
  }
  PauseHere();
}

void VoicePlayback::DropWaiting() {
  EndSeek(false, std::nullopt);
  if (!resolving_.empty()) {
    resolving_.clear(); // its file is not played late
    ++resolve_generation_;
  }
}

void VoicePlayback::PauseHere() {
  DropWaiting();
  if (current_.empty() || paused_ || !player_) {
    return;
  }
  current_is_file_ ? file_player_->Pause() : player_->Pause();
  paused_ = true;
  Update(current_);
}

void VoicePlayback::OnProgress(const std::string& message_id, const uint64_t serial, const int64_t position_ms,
                               const int64_t duration_ms) {
  if (message_id != current_ || serial != serial_) {
    return;
  }
  position_ms_ = position_ms;
  duration_ms_ = duration_ms;
  if (seek_id_ == message_id) {
    return; // the person is dragging the bar: it follows the finger, not the player
  }
  Update(message_id);
}

void VoicePlayback::OnEnded(const std::string& message_id, const uint64_t serial, const VoicePlayEnd end) {
  if (message_id != current_ || serial != serial_) {
    return; // a clip that was replaced: its bubble was already reset
  }
  EndSeek(false, std::nullopt);
  const std::string length = duration_ms_ > 0 ? FormatVoiceDuration(duration_ms_) : std::string();
  const bool by_user = stopped_by_user_;
  const bool was_file = current_is_file_;
  if (was_file && (end == VoicePlayEnd::Finished || end == VoicePlayEnd::Unplayable)) {
    spots_.erase(message_id);
    std::erase(spot_order_, message_id);
  } else if (was_file) {
    KeepSpot(message_id, position_ms_, duration_ms_); // stopped before its end: a later tap goes on from here
  }
  if (current_is_file_) {
    if (end != VoicePlayEnd::Interrupted) {
      ports_.file_session(false); // taken over by another player: the session is that one's now
    }
    current_is_file_ = false;
  }
  current_.clear();
  serial_ = 0;
  stopped_by_user_ = false;
  paused_ = false;
  position_ms_ = 0;
  duration_ms_ = 0;
  Update(message_id, length);
  // A clip the person (or a call, or a recording) stopped says nothing: a stop is not a device error.
  if (!by_user) {
    switch (end) {
      case VoicePlayEnd::Unplayable:
        Say(ViewText(was_file ? "chat.attachment.audio_cannot_play" : "chat.voice.cannot_play"));
        break;
      case VoicePlayEnd::Busy:
        Say(ViewText("chat.voice.play_in_call"));
        break;
      case VoicePlayEnd::NoDevice:
        Say(ViewText("chat.voice.no_speaker"));
        break;
      case VoicePlayEnd::Finished:
      case VoicePlayEnd::Stopped:
      case VoicePlayEnd::Interrupted:
        break;
    }
  }
  auto then = std::move(after_stop_);
  after_stop_.clear();
  for (auto& task : then) {
    if (task) {
      task();
    }
  }
}

bool VoicePlayback::SeekFile(const std::string& message_id, const double fraction) {
  if (message_id.empty() || message_id != current_ || !current_is_file_ || !file_player_ || duration_ms_ <= 0) {
    return false;
  }
  const double f = std::clamp(fraction, 0.0, 1.0);
  const int64_t target_ms = static_cast<int64_t>(f * static_cast<double>(duration_ms_));
  if (auto sought = file_player_->Seek(static_cast<double>(target_ms) / 1000.0); !sought) {
    Log().warning << "sound attachment: seek refused";
    return false;
  }
  position_ms_ = target_ms;
  Update(message_id);
  return true;
}

std::string VoicePlayback::SeekTarget() {
  EndSeek(false, std::nullopt);
  // The bar belongs to the card playing (or paused); a tap on any other card's bar does nothing.
  if (current_.empty() || !current_is_file_ || duration_ms_ <= 0 || file_player_ == nullptr) {
    return {};
  }
  return current_;
}

void VoicePlayback::SeekStarted(const std::string& message_id, const double fraction) {
  seek_id_ = message_id;
  ShowSeekPreview(fraction);
}

void VoicePlayback::SeekMoved(const double fraction) {
  if (!seek_id_.empty()) {
    ShowSeekPreview(fraction);
  }
}

void VoicePlayback::SeekReleased(const std::optional<double> fraction) {
  EndSeek(true, fraction);
}

void VoicePlayback::SeekLost() {
  seek_id_.clear();
}

void VoicePlayback::ShowSeekPreview(const double fraction) {
  seek_fraction_ = fraction;
  VoiceBubbleState shown = State(seek_id_);
  shown.position_ms = static_cast<int64_t>(fraction * static_cast<double>(shown.duration_ms));
  if (ports_.show) {
    ports_.show(VoiceElementKey(seek_id_),
                {.fill_percent = VoiceBubbleFillPercent(shown), .time = VoiceBubbleTimeText(shown, shown.duration_ms)});
  }
}

void VoicePlayback::EndSeek(const bool apply, const std::optional<double> fraction) {
  if (seek_id_.empty()) {
    return;
  }
  const std::string id = std::move(seek_id_);
  seek_id_.clear();
  if (ports_.cancel_drag) {
    ports_.cancel_drag();
  }
  if (apply) {
    SeekFile(id, fraction.value_or(seek_fraction_));
  } else {
    Update(id); // back to where the player is
  }
}

void VoicePlayback::Update(const std::string& message_id, const std::string& idle_text) {
  if (!ports_.show) {
    return;
  }
  const VoiceBubbleState state = State(message_id);
  ::pp::dude::view::VoiceBubbleShown shown{.fill_percent = VoiceBubbleFillPercent(state), .playing = state.playing};
  // The length from the name is only known to the bubble's first draw; back to idle, the clip's own length shows.
  if (state.playing || state.paused) {
    shown.time = VoiceBubbleTimeText(state, state.duration_ms);
  } else if (!idle_text.empty()) {
    shown.time = idle_text;
  }
  ports_.show(VoiceElementKey(message_id), shown);
}

} // namespace pp::dude::present
