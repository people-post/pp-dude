#pragma once

#include "media/MediaDeviceArbiter.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "common/PbrCompat.h"

namespace pbr {

/** A WAV file's sound as the speaker takes it: signed 16-bit PCM, one channel. */
struct Pcm16Sound {
  int freq = 0;
  std::vector<int16_t> samples;
  bool Valid() const { return freq > 0 && !samples.empty(); }
  double Seconds() const { return freq > 0 ? static_cast<double>(samples.size()) / freq : 0.0; }
};

/** Reads a RIFF/WAVE file's bytes: 16-bit PCM, mono. Empty (not Valid) for any other file. */
Pcm16Sound ParsePcm16Wav(const std::vector<unsigned char>& bytes);

/**
 * The short "call ended" tone (assets/sounds/call_end.wav), played once after a connected call ended. Per platform
 * (OneShotSoundRoute): iOS asks the system to play it as a system sound, which follows the ring / silent switch and
 * never touches the app's audio session; desktop leases the shared speaker from the media device arbiter for the
 * tone's length (the arbiter's device thread runs the lease's open after the call's own device closes, and the lease
 * never opens the microphone); Android plays nothing.
 *
 * Play() on the UI thread; it never blocks (the speaker lease is taken on a short worker thread).
 */
class CallEndTonePlayer {
public:
  explicit CallEndTonePlayer(pp::media::MediaDeviceArbiter& devices = pp::media::MediaDeviceArbiter::Default());
  ~CallEndTonePlayer();
  CallEndTonePlayer(const CallEndTonePlayer&) = delete;
  CallEndTonePlayer& operator=(const CallEndTonePlayer&) = delete;

  /** This platform has a way to play the tone. */
  static bool Available();

  /** Plays the tone once, over whatever else sounds. A second call while one plays is ignored. */
  void Play();

  /** Ends a tone still playing; waits at most `budget` for its worker (then lets it go: it only closes a lease). */
  bool StopAndJoin(std::chrono::milliseconds budget);

private:
  struct Worker {
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};
  };
  static void Run(std::shared_ptr<Worker> worker, pp::media::MediaDeviceArbiter* devices, Pcm16Sound sound);

  pp::media::MediaDeviceArbiter& devices_;
  std::mutex mutex_;
  std::shared_ptr<Worker> worker_;
  std::thread thread_;
  /** The decoded file, read on the first Play. */
  Pcm16Sound sound_;
  bool sound_read_ = false;
};

} // namespace pbr
