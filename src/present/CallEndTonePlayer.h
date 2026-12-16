#pragma once

#include "platform/OneShotSound.h"
#include "media/MediaDeviceArbiter.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** A WAV file's sound as the speaker takes it: signed 16-bit PCM, one channel. */
struct Pcm16Sound {
  int freq = 0;
  std::vector<int16_t> samples;
  bool Valid() const { return freq > 0 && !samples.empty(); }
  double Seconds() const { return freq > 0 ? static_cast<double>(samples.size()) / freq : 0.0; }
};

/** Reads a RIFF/WAVE file's bytes: 16-bit PCM, mono. Empty (not Valid) for any other file. */
Pcm16Sound ParsePcm16Wav(const std::vector<unsigned char>& bytes);

/** What the player asks of the platform; tests replace them. Unset: the platform's own. */
struct CallEndToneOptions {
  std::function<OneShotSoundRoute()> route;
  /** SystemSound route: plays the file once. */
  std::function<bool(const std::string& path)> play_system;
  /** The tone's file. */
  std::function<std::string()> sound_path;
  /** How long the call's microphone may still be held before the tone is given up (a new call took it, or it is stuck). */
  std::chrono::milliseconds mic_wait{1500};
  /** How long the speaker is held after the tone's own length has played (a Bluetooth route plays its last buffer late). */
  std::chrono::milliseconds tail{300};
  /** The wall clock (not the steady one: that stands still while the Mac sleeps or the app is suspended). */
  std::function<std::chrono::system_clock::time_point()> wall_clock;
  /** A tone asked for longer ago than this (the app was suspended meanwhile) is a stale one: not played. */
  std::chrono::milliseconds max_age{3000};
};

/**
 * The short "call ended" tone (assets/sounds/call_end.wav), played once after a connected call ended.
 *
 * The call's own devices go first. Leave() only posts the stop to the calls owner; the media engine releases its audio
 * leases after joining its threads, and the arbiter runs every open and close of mic and speaker on one audio thread.
 * A tone opened at once would queue its open ahead of the call's close and delay the microphone closing (the mic
 * indicator stays on, with Bluetooth for hundreds of ms). So the worker waits until no microphone holder is left, then
 * for the arbiter's audio thread to run what is queued, and only then plays; when the wait runs out (a new call took the
 * microphone, a device is stuck) it plays nothing.
 *
 * The tone is three short beeps (about 0.9 s). Per platform (OneShotSoundRoute): iOS asks the system to play it as a
 * system sound, which follows the ring / silent switch and never touches the app's audio session (the system mutes
 * system sounds while the call's audio unit records, which is why it waits for the microphone to be closed). A system
 * sound already started cannot be cut (AudioServicesDisposeSystemSoundID lets it finish, and the app keeps its sound ids),
 * so there Stop() only prevents one that has not started. Desktop leases the shared speaker from the arbiter for the
 * tone's length plus a tail and never the microphone; Stop() there clears the stream and releases the lease within
 * about 10 ms. Android plays nothing. A tone asked for more than `max_age` of wall-clock time before it would play (the
 * app slept in between) is dropped.
 *
 * Play() / Stop() on the UI thread; neither blocks (the worker waits, and reads the file, off the UI thread).
 */
class CallEndTonePlayer {
public:
  explicit CallEndTonePlayer(pp::media::MediaDeviceArbiter& devices = pp::media::MediaDeviceArbiter::Default(),
                             CallEndToneOptions options = {});
  ~CallEndTonePlayer();
  CallEndTonePlayer(const CallEndTonePlayer&) = delete;
  CallEndTonePlayer& operator=(const CallEndTonePlayer&) = delete;

  /** This platform has a way to play the tone. */
  static bool Available();

  /** Plays the tone once, after the call's devices closed. Ignored while one is on its way, and once closed. */
  void Play();

  /** Ends a tone on its way, also one still waiting for the microphone. Never waits: a ring must not. */
  void Stop();

  /** A tone is waiting or playing. */
  bool Busy();

  /** Stop, and never play again; waits at most `budget` for the worker (then lets it go: it only closes a lease). */
  bool StopAndJoin(std::chrono::milliseconds budget);

private:
  struct Worker {
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};
    OneShotSoundRoute route = OneShotSoundRoute::None;
    std::string path;
    /** Wall-clock time of the Play() that asked for it. */
    std::chrono::system_clock::time_point asked_at;
  };
  static void Run(std::shared_ptr<Worker> worker, pp::media::MediaDeviceArbiter* devices,
                  std::shared_ptr<const CallEndToneOptions> options);

  pp::media::MediaDeviceArbiter& devices_;
  std::shared_ptr<const CallEndToneOptions> options_;
  std::mutex mutex_;
  std::shared_ptr<Worker> worker_;
  std::thread thread_;
  /** Set by StopAndJoin (the app is quitting): nothing plays after it. */
  bool closed_ = false;
};

} // namespace pp::dude::present
