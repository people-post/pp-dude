#include "present/CallEndTonePlayer.h"

#include "platform/IAssetLocator.h"
#include "platform/OneShotSound.h"
#include "common/Logger.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

constexpr const char* kToneAsset = "sounds/call_end.wav";

/**
 * A line from the worker, unless it was told to stop: a worker let go at quit may outlive the logger, so nothing is
 * logged once its stop flag is set (a logger made fresh here, never a static kept past the app's).
 */
template <typename Worker>
void Say(const Worker& worker, const std::string& text) {
  if (!worker.stop.load()) {
    logging::getLogger("CallEndTone").info << text;
  }
}

uint32_t Le32(const unsigned char* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t Le16(const unsigned char* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

} // namespace

Pcm16Sound ParsePcm16Wav(const std::vector<unsigned char>& bytes) {
  if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
    return {};
  }
  int freq = 0;
  bool format_ok = false;
  size_t pos = 12;
  while (pos + 8 <= bytes.size()) {
    const unsigned char* chunk = bytes.data() + pos;
    const size_t size = Le32(chunk + 4);
    const size_t body = pos + 8;
    if (body + size > bytes.size()) {
      return {};
    }
    if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
      const uint16_t tag = Le16(bytes.data() + body);
      const uint16_t channels = Le16(bytes.data() + body + 2);
      const uint16_t bits = Le16(bytes.data() + body + 14);
      freq = static_cast<int>(Le32(bytes.data() + body + 4));
      format_ok = tag == 1 && channels == 1 && bits == 16;
    } else if (std::memcmp(chunk, "data", 4) == 0) {
      if (!format_ok || freq <= 0 || size < 2) {
        return {};
      }
      Pcm16Sound sound;
      sound.freq = freq;
      sound.samples.resize(size / 2);
      for (size_t i = 0; i < sound.samples.size(); ++i) {
        sound.samples[i] = static_cast<int16_t>(Le16(bytes.data() + body + i * 2));
      }
      return sound;
    }
    pos = body + size + (size & 1U); // chunks are padded to an even size
  }
  return {};
}

CallEndTonePlayer::CallEndTonePlayer(pp::media::MediaDeviceArbiter& devices, CallEndToneOptions options)
    : devices_(devices), options_(std::make_shared<const CallEndToneOptions>(std::move(options))) {}

CallEndTonePlayer::~CallEndTonePlayer() {
  (void)StopAndJoin(std::chrono::milliseconds(500));
}

bool CallEndTonePlayer::Available() {
  return CurrentOneShotSoundRoute() != OneShotSoundRoute::None;
}

void CallEndTonePlayer::Play() {
  const OneShotSoundRoute route = options_->route ? options_->route() : CurrentOneShotSoundRoute();
  if (route == OneShotSoundRoute::None) {
    return;
  }
  try {
    std::lock_guard lock(mutex_);
    if (closed_ || (worker_ && !worker_->done.load())) {
      return; // quitting, or one tone at a time
    }
    if (thread_.joinable()) {
      thread_.join(); // the last tone's worker is done
    }
    auto worker = std::make_shared<Worker>();
    worker->route = route;
    worker->asked_at = options_->wall_clock ? options_->wall_clock() : std::chrono::system_clock::now();
    worker->path = options_->sound_path ? options_->sound_path() : IAssetLocator::Instance().Resolve(kToneAsset);
    thread_ = std::thread(&CallEndTonePlayer::Run, worker, &devices_, options_);
    worker_ = std::move(worker);
  } catch (...) {
    // A tone that cannot start is no reason to fail the hang-up that asked for it.
    logging::getLogger("CallEndTone").warning << "call end tone: could not start";
  }
}

void CallEndTonePlayer::Stop() {
  std::lock_guard lock(mutex_);
  if (worker_) {
    worker_->stop.store(true);
  }
}

bool CallEndTonePlayer::Busy() {
  std::lock_guard lock(mutex_);
  return worker_ && !worker_->done.load();
}

bool CallEndTonePlayer::StopAndJoin(const std::chrono::milliseconds budget) {
  std::shared_ptr<Worker> worker;
  std::thread thread;
  {
    std::lock_guard lock(mutex_);
    closed_ = true;
    worker = worker_;
    thread = std::move(thread_);
  }
  if (worker) {
    worker->stop.store(true);
  }
  if (!thread.joinable()) {
    return true;
  }
  const auto deadline = std::chrono::steady_clock::now() + budget;
  while (worker && !worker->done.load() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  if (!worker || worker->done.load()) {
    thread.join();
    return true;
  }
  thread.detach(); // it only closes a lease now; it logs nothing once stopped
  return false;
}

void CallEndTonePlayer::Run(std::shared_ptr<Worker> worker, pp::media::MediaDeviceArbiter* devices,
                            std::shared_ptr<const CallEndToneOptions> options) {
  using namespace std::chrono;
  const auto finish = [&worker]() { worker->done.store(true); };
  const auto stale = [&]() {
    const auto now = options->wall_clock ? options->wall_clock() : system_clock::now();
    return now - worker->asked_at > options->max_age;
  };
  const auto mic_held = [&]() { return !devices->Holders(pp::media::MediaDeviceKind::Mic).empty(); };

  // The call's microphone closes first (see the class comment): nothing is opened or played before it has.
  const auto give_up = steady_clock::now() + options->mic_wait;
  while (!worker->stop.load() && mic_held() && steady_clock::now() < give_up) {
    std::this_thread::sleep_for(milliseconds(10));
  }
  if (worker->stop.load()) {
    return finish();
  }
  if (mic_held()) {
    Say(*worker, "call end tone: the microphone is still held; no tone");
    return finish();
  }
  // A lease's holder is dropped before its close is posted: what is queued on the audio thread runs first.
  if (!devices->DrainAudio(milliseconds(500)) || worker->stop.load() || mic_held()) {
    Say(*worker, "call end tone: the audio devices are busy; no tone");
    return finish();
  }

  if (stale()) {
    // The app slept between the hang-up and now: a tone long after the call would only confuse.
    Say(*worker, "call end tone: asked too long ago; no tone");
    return finish();
  }

  if (worker->route == OneShotSoundRoute::SystemSound) {
    const bool played = options->play_system ? options->play_system(worker->path) : PlaySystemSoundOnce(worker->path);
    if (!played) {
      Say(*worker, "call end tone: the system would not play " + worker->path);
    }
    return finish();
  }

  std::ifstream in(worker->path, std::ios::binary);
  const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const Pcm16Sound sound = ParsePcm16Wav(bytes);
  if (!sound.Valid()) {
    Say(*worker, "call end tone: not a 16-bit mono WAV, or missing: " + worker->path);
    return finish();
  }
  { // the lease's close is queued on the arbiter's device thread when this scope ends; never waited for here
    pp::media::AudioLeaseRequest request;
    request.kind = pp::media::MediaDeviceKind::Speaker; // only the speaker: this never opens the microphone
    request.holder = "call_end_tone";
    request.format = pp::media::AudioDeviceFormat{sound.freq, 1};
    request.still_wanted = [worker]() { return !worker->stop.load(); };
    auto lease = devices->AcquireAudio(request);
    if (!lease || !(*lease)->HasDevice()) {
      Say(*worker, "call end tone: no speaker: " + (lease ? (*lease)->OpenError() : lease.error().message));
    } else if (!worker->stop.load()) {
      pp::media::AudioDeviceLease& speaker = **lease;
      const int bytes_to_play = static_cast<int>(sound.samples.size() * sizeof(int16_t));
      if (speaker.Write(sound.samples.data(), bytes_to_play)) {
        // Held for the tone's own length and until the stream has handed everything to the device, then the tail for
        // the device to play its last buffer (a Bluetooth route is late). Stop() cuts in at any point.
        const auto started = steady_clock::now();
        const auto length = milliseconds(static_cast<int>(sound.Seconds() * 1000));
        const auto give_up_at = started + 2 * length + milliseconds(1000);
        while (!worker->stop.load() && steady_clock::now() < give_up_at &&
               (steady_clock::now() < started + length || speaker.Queued() > 0)) {
          std::this_thread::sleep_for(milliseconds(10));
        }
        const auto tail_end = steady_clock::now() + options->tail;
        while (!worker->stop.load() && steady_clock::now() < tail_end) {
          std::this_thread::sleep_for(milliseconds(10));
        }
        if (worker->stop.load()) {
          speaker.Clear(); // flush what the stream still holds: the sound ends now, not when the buffer has played
        }
      }
    }
  }
  finish();
}

} // namespace pp::dude::present
