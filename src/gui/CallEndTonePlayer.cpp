#include "gui/CallEndTonePlayer.h"

#include "foundation/platform/IAssetLocator.h"
#include "foundation/platform/OneShotSound.h"
#include "common/Logger.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

namespace pbr {

namespace {

logging::Logger& Log() {
  static logging::Logger log = logging::getLogger("CallEndTone");
  return log;
}

constexpr const char* kToneAsset = "sounds/call_end.wav";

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

CallEndTonePlayer::CallEndTonePlayer(pp::media::MediaDeviceArbiter& devices) : devices_(devices) {}

CallEndTonePlayer::~CallEndTonePlayer() {
  (void)StopAndJoin(std::chrono::milliseconds(500));
}

bool CallEndTonePlayer::Available() {
  return CurrentOneShotSoundRoute() != OneShotSoundRoute::None;
}

void CallEndTonePlayer::Play() {
  const OneShotSoundRoute route = CurrentOneShotSoundRoute();
  if (route == OneShotSoundRoute::None) {
    return;
  }
  const std::string path = IAssetLocator::Instance().Resolve(kToneAsset);
  if (route == OneShotSoundRoute::SystemSound) {
    if (!PlaySystemSoundOnce(path)) {
      Log().warning << "call end tone: the system would not play " << path;
    }
    return;
  }
  std::lock_guard lock(mutex_);
  if (worker_ && !worker_->done.load()) {
    return; // one tone at a time
  }
  if (!sound_read_) {
    sound_read_ = true;
    std::ifstream in(path, std::ios::binary);
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    sound_ = ParsePcm16Wav(bytes);
    if (!sound_.Valid()) {
      Log().warning << "call end tone: not a 16-bit mono WAV, or missing: " << path;
    }
  }
  if (!sound_.Valid()) {
    return;
  }
  if (thread_.joinable()) {
    thread_.join(); // the last tone's worker is done
  }
  worker_ = std::make_shared<Worker>();
  thread_ = std::thread(&CallEndTonePlayer::Run, worker_, &devices_, sound_);
}

bool CallEndTonePlayer::StopAndJoin(const std::chrono::milliseconds budget) {
  std::shared_ptr<Worker> worker;
  std::thread thread;
  {
    std::lock_guard lock(mutex_);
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
  Log().warning << "call end tone: its worker is still closing the speaker after " << budget.count()
                << "ms; left to finish";
  thread.detach();
  return false;
}

void CallEndTonePlayer::Run(std::shared_ptr<Worker> worker, pp::media::MediaDeviceArbiter* devices, Pcm16Sound sound) {
  using namespace std::chrono;
  pp::media::AudioLeaseRequest request;
  request.kind = pp::media::MediaDeviceKind::Speaker; // only the speaker: this never opens the microphone
  request.holder = "call_end_tone";
  request.format = pp::media::AudioDeviceFormat{sound.freq, 1};
  request.still_wanted = [worker]() { return !worker->stop.load(); };
  { // the lease's close is queued on the arbiter's device thread when this scope ends; never waited for here
    auto lease = devices->AcquireAudio(request);
    if (!lease || !(*lease)->HasDevice()) {
      Log().info << "call end tone: no speaker: " << (lease ? (*lease)->OpenError() : lease.error().message);
    } else if (!worker->stop.load()) {
      pp::media::AudioDeviceLease& speaker = **lease;
      const int bytes = static_cast<int>(sound.samples.size() * sizeof(int16_t));
      if (speaker.Write(sound.samples.data(), bytes)) {
        // Until the stream has handed everything to the device, then a moment for the device to play its last buffer.
        const auto deadline = steady_clock::now() + milliseconds(static_cast<int>(sound.Seconds() * 1000) + 1000);
        while (!worker->stop.load() && speaker.Queued() > 0 && steady_clock::now() < deadline) {
          std::this_thread::sleep_for(milliseconds(10));
        }
        for (int i = 0; i < 12 && !worker->stop.load(); ++i) {
          std::this_thread::sleep_for(milliseconds(10));
        }
      }
    }
  }
  worker->done.store(true);
}

} // namespace pbr
