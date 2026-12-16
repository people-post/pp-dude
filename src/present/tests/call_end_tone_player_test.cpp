// The "call ended" tone's file and the WAV reading around it. No audio device is opened.
#include "present/CallEndTonePlayer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

std::vector<unsigned char> ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<unsigned char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void Put32(std::vector<unsigned char>& b, const uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    b.push_back(static_cast<unsigned char>((v >> (8 * i)) & 0xff));
  }
}

void Put16(std::vector<unsigned char>& b, const uint16_t v) {
  b.push_back(static_cast<unsigned char>(v & 0xff));
  b.push_back(static_cast<unsigned char>(v >> 8));
}

/** A WAV with `samples` (16-bit) in `channels` at `freq`; `tag` 1 is PCM. */
std::vector<unsigned char> MakeWav(const std::vector<int16_t>& samples, const int freq = 24000,
                                   const uint16_t channels = 1, const uint16_t bits = 16, const uint16_t tag = 1) {
  std::vector<unsigned char> b = {'R', 'I', 'F', 'F'};
  Put32(b, static_cast<uint32_t>(36 + samples.size() * 2));
  for (const char c : std::string("WAVEfmt ")) {
    b.push_back(static_cast<unsigned char>(c));
  }
  Put32(b, 16);
  Put16(b, tag);
  Put16(b, channels);
  Put32(b, static_cast<uint32_t>(freq));
  Put32(b, static_cast<uint32_t>(freq * channels * bits / 8));
  Put16(b, static_cast<uint16_t>(channels * bits / 8));
  Put16(b, bits);
  for (const char c : std::string("data")) {
    b.push_back(static_cast<unsigned char>(c));
  }
  Put32(b, static_cast<uint32_t>(samples.size() * 2));
  for (const int16_t s : samples) {
    Put16(b, static_cast<uint16_t>(s));
  }
  return b;
}

TEST(CallEndTonePlayerTest, ReadsA16BitMonoWav) {
  const Pcm16Sound sound = ParsePcm16Wav(MakeWav({0, 100, -100, 32767}, 24000));
  ASSERT_TRUE(sound.Valid());
  EXPECT_EQ(sound.freq, 24000);
  EXPECT_EQ(sound.samples, (std::vector<int16_t>{0, 100, -100, 32767}));
}

TEST(CallEndTonePlayerTest, RefusesWhatTheSpeakerWouldNotTake) {
  EXPECT_FALSE(ParsePcm16Wav({}).Valid());
  EXPECT_FALSE(ParsePcm16Wav(MakeWav({1, 2, 3, 4}, 24000, /*channels=*/2)).Valid());
  EXPECT_FALSE(ParsePcm16Wav(MakeWav({1, 2, 3, 4}, 24000, 1, /*bits=*/8)).Valid());
  EXPECT_FALSE(ParsePcm16Wav(MakeWav({1, 2, 3, 4}, 24000, 1, 16, /*tag=*/3)).Valid());
  std::vector<unsigned char> cut = MakeWav({1, 2, 3, 4});
  cut.resize(cut.size() - 3); // a data chunk running past the file
  EXPECT_FALSE(ParsePcm16Wav(cut).Valid());
  std::vector<unsigned char> not_riff = MakeWav({1, 2, 3, 4});
  not_riff[0] = 'X';
  EXPECT_FALSE(ParsePcm16Wav(not_riff).Valid());
}

// assets/sounds/call_end.wav is what ships: three hang-up beeps, soft, mono 16-bit (scripts/ui/gen_call_end_tone.py).
TEST(CallEndTonePlayerTest, TheShippedToneIsThreeSoftBeeps) {
  const Pcm16Sound sound = ParsePcm16Wav(ReadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/sounds/call_end.wav"));
  ASSERT_TRUE(sound.Valid()) << "assets/sounds/call_end.wav is missing or not 16-bit mono PCM";
  EXPECT_GT(sound.Seconds(), 0.7);
  EXPECT_LT(sound.Seconds(), 1.2);
  int peak = 0;
  for (const int16_t s : sound.samples) {
    peak = std::max(peak, std::abs(static_cast<int>(s)));
  }
  const double dbfs = 20.0 * std::log10(peak / 32768.0);
  EXPECT_LT(dbfs, -9.0) << "soft: well under full scale";
  EXPECT_GT(dbfs, -20.0) << "still audible";
  // Bursts: runs of sound apart by at least 50 ms of quiet (a sine dips through zero many times inside a beep).
  const int quiet = peak / 20;
  const int gap = sound.freq / 20;
  int bursts = 0;
  int last_loud = -gap - 1;
  for (int i = 0; i < static_cast<int>(sound.samples.size()); ++i) {
    if (std::abs(static_cast<int>(sound.samples[i])) > quiet) {
      if (i - last_loud > gap) {
        ++bursts;
      }
      last_loud = i;
    }
  }
  EXPECT_EQ(bursts, 3) << "three beeps";
  // It starts and ends at silence (faded), so it never clicks.
  EXPECT_LT(std::abs(static_cast<int>(sound.samples.front())), 200);
  EXPECT_LT(std::abs(static_cast<int>(sound.samples.back())), 200);
}

// --- The player over a fake arbiter backend: no real audio device is ever opened. ----------------------------------

using pp::media::AudioDeviceFormat;
using pp::media::AudioLeaseRequest;
using pp::media::IAudioEndpoint;
using pp::media::IMediaDeviceBackend;
using pp::media::MediaDeviceArbiter;
using pp::media::MediaDeviceKind;

/** What the fake backend saw, in the order it saw it. */
struct BackendLog {
  std::atomic<int> seq{0};
  std::atomic<int> mic_opens{0};
  std::atomic<int> speaker_opens{0};
  std::atomic<int> speaker_closes{0};
  std::atomic<int> speaker_clears{0};
  std::atomic<int> speaker_bytes{0};
  std::atomic<int> mic_closed_at{0};
  std::atomic<int> speaker_opened_at{0};
};

class FakeEndpoint : public IAudioEndpoint {
public:
  FakeEndpoint(BackendLog& log, const MediaDeviceKind kind) : log_(log), kind_(kind) {}
  ~FakeEndpoint() override {
    if (kind_ == MediaDeviceKind::Mic) {
      log_.mic_closed_at = ++log_.seq;
    } else {
      ++log_.speaker_closes;
    }
  }
  int Read(void*, int) override { return 0; }
  bool Write(const void*, const int bytes) override {
    log_.speaker_bytes += bytes;
    return true;
  }
  int Queued() const override { return 0; }
  void Clear() override {
    if (kind_ == MediaDeviceKind::Speaker) {
      ++log_.speaker_clears;
    }
  }

private:
  BackendLog& log_;
  MediaDeviceKind kind_;
};

class FakeBackend : public IMediaDeviceBackend {
public:
  explicit FakeBackend(BackendLog& log) : log_(log) {}
  std::unique_ptr<IAudioEndpoint> OpenAudio(const MediaDeviceKind kind, const AudioDeviceFormat&,
                                            const std::function<bool()>&, std::string*) override {
    if (kind == MediaDeviceKind::Mic) {
      ++log_.mic_opens;
    } else {
      ++log_.speaker_opens;
      log_.speaker_opened_at = ++log_.seq;
    }
    return std::make_unique<FakeEndpoint>(log_, kind);
  }

private:
  BackendLog& log_;
};

class CallEndTonePlayerOverFakeTest : public ::testing::Test {
protected:
  void SetUp() override { arbiter_ = std::make_unique<MediaDeviceArbiter>(std::make_unique<FakeBackend>(log_)); }
  void TearDown() override {
    mic_.reset();
    player_.reset();
    (void)arbiter_->DrainAudio(std::chrono::milliseconds(1000));
    arbiter_.reset();
  }

  void MakePlayer(const OneShotSoundRoute route, const int mic_wait_ms = 1500) {
    CallEndToneOptions options;
    options.wall_clock = [this]() { return Wall(); };
    options.route = [route]() { return route; };
    options.play_system = [this](const std::string& path) {
      std::lock_guard lock(mu_);
      system_paths_.push_back(path);
      return true;
    };
    options.sound_path = []() { return std::string(PP_BROWSER_ASSETS_DIR) + "/sounds/call_end.wav"; };
    options.mic_wait = std::chrono::milliseconds(mic_wait_ms);
    options.tail = std::chrono::milliseconds(0);
    player_ = std::make_unique<CallEndTonePlayer>(*arbiter_, options);
  }

  /** The call's microphone, held. */
  void HoldMic() {
    AudioLeaseRequest request;
    request.kind = MediaDeviceKind::Mic;
    request.holder = "call:test";
    auto lease = arbiter_->AcquireAudio(request);
    ASSERT_TRUE(static_cast<bool>(lease));
    mic_ = std::move(*lease);
    ASSERT_EQ(arbiter_->Holders(MediaDeviceKind::Mic).size(), 1U);
  }

  bool WaitUntil(const std::function<bool()>& done, const int max_ms = 4000) {
    for (int i = 0; i < max_ms / 5; ++i) {
      if (done()) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
  }
  /** The wall clock the player reads: real time plus whatever the test makes pass (a sleep, a suspended app). */
  std::chrono::system_clock::time_point Wall() {
    return std::chrono::system_clock::now() + std::chrono::milliseconds(skew_ms_.load());
  }
  int SystemPlays() {
    std::lock_guard lock(mu_);
    return static_cast<int>(system_paths_.size());
  }

  BackendLog log_;
  std::atomic<int> skew_ms_{0};
  std::unique_ptr<MediaDeviceArbiter> arbiter_;
  std::unique_ptr<pp::media::AudioDeviceLease> mic_;
  std::unique_ptr<CallEndTonePlayer> player_;
  std::mutex mu_;
  std::vector<std::string> system_paths_;
};

TEST_F(CallEndTonePlayerOverFakeTest, PlaysOnTheSpeakerOnlyAndReleasesTheLease) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker);
  player_->Play();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_EQ(log_.speaker_opens.load(), 1);
  EXPECT_EQ(log_.mic_opens.load(), 0) << "never the microphone";
  EXPECT_GT(log_.speaker_bytes.load(), 0) << "the tone was written";
  ASSERT_TRUE(arbiter_->DrainAudio(std::chrono::milliseconds(2000)));
  EXPECT_EQ(log_.speaker_closes.load(), 1) << "the lease was released";
  EXPECT_TRUE(arbiter_->Holders(MediaDeviceKind::Speaker).empty());
}

// The review's blocker: the tone's open must not queue ahead of the call's microphone close.
TEST_F(CallEndTonePlayerOverFakeTest, TheSpeakerOpensOnlyAfterTheMicrophoneWasReleased) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker);
  ASSERT_NO_FATAL_FAILURE(HoldMic());
  player_->Play();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  EXPECT_EQ(log_.speaker_opens.load(), 0) << "nothing opened while the call still holds the microphone";
  EXPECT_TRUE(player_->Busy()) << "it waits";
  mic_.reset(); // the call's engine lets go
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_EQ(log_.speaker_opens.load(), 1);
  EXPECT_GT(log_.mic_closed_at.load(), 0);
  EXPECT_GT(log_.speaker_opened_at.load(), log_.mic_closed_at.load()) << "the microphone closed first";
}

TEST_F(CallEndTonePlayerOverFakeTest, TheSystemSoundWaitsForTheMicrophoneToo) {
  MakePlayer(OneShotSoundRoute::SystemSound);
  ASSERT_NO_FATAL_FAILURE(HoldMic());
  player_->Play();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  EXPECT_EQ(SystemPlays(), 0) << "the system mutes its sounds while the call records";
  mic_.reset();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_EQ(SystemPlays(), 1);
  EXPECT_EQ(log_.speaker_opens.load(), 0) << "the system route opens no device of ours";
  EXPECT_EQ(log_.mic_opens.load(), 1) << "only the call's own";
}

TEST_F(CallEndTonePlayerOverFakeTest, AMicrophoneThatStaysHeldGivesNoTone) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker, /*mic_wait_ms=*/100);
  ASSERT_NO_FATAL_FAILURE(HoldMic());
  player_->Play();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_EQ(log_.speaker_opens.load(), 0);
}

TEST_F(CallEndTonePlayerOverFakeTest, StopEndsTheWaitAtOnce) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker, /*mic_wait_ms=*/20000);
  ASSERT_NO_FATAL_FAILURE(HoldMic());
  player_->Play();
  ASSERT_TRUE(player_->Busy());
  player_->Stop();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }, 1000)) << "a ring does not wait for the tone";
  mic_.reset();
  EXPECT_EQ(log_.speaker_opens.load(), 0);
}

// The three beeps are about 0.9 s: a ring starting meanwhile cuts them, flushing the stream, not only ending the feed.
TEST_F(CallEndTonePlayerOverFakeTest, StopCutsTheTonePromptlyAndFlushesTheStream) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker);
  player_->Play();
  ASSERT_TRUE(WaitUntil([&]() { return log_.speaker_bytes.load() > 0; })) << "it started";
  const auto before = std::chrono::steady_clock::now();
  player_->Stop();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }, 1000));
  EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::milliseconds(300)) << "well before 0.9 s";
  EXPECT_EQ(log_.speaker_clears.load(), 1) << "the stream was flushed";
  ASSERT_TRUE(arbiter_->DrainAudio(std::chrono::milliseconds(2000)));
  EXPECT_EQ(log_.speaker_closes.load(), 1) << "and the lease released";
}

TEST_F(CallEndTonePlayerOverFakeTest, ThePlayedToneHoldsTheSpeakerForItsOwnLength) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker);
  const auto before = std::chrono::steady_clock::now();
  player_->Play();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_GE(std::chrono::steady_clock::now() - before, std::chrono::milliseconds(850))
      << "the file's 0.9 s, not a constant";
  EXPECT_EQ(log_.speaker_clears.load(), 0) << "played to its end: nothing to flush";
}

// The app slept (or the Mac did) between the hang-up and the moment the tone would play: it is dropped.
TEST_F(CallEndTonePlayerOverFakeTest, AToneAskedForLongAgoIsNotPlayed) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker);
  ASSERT_NO_FATAL_FAILURE(HoldMic());
  player_->Play();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  skew_ms_ = 10'000; // the wall clock jumps while the worker waits for the microphone
  mic_.reset();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_EQ(log_.speaker_opens.load(), 0);
}

TEST_F(CallEndTonePlayerOverFakeTest, ASystemSoundAskedForLongAgoIsNotPlayed) {
  MakePlayer(OneShotSoundRoute::SystemSound);
  ASSERT_NO_FATAL_FAILURE(HoldMic());
  player_->Play();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  skew_ms_ = 10'000;
  mic_.reset();
  ASSERT_TRUE(WaitUntil([&]() { return !player_->Busy(); }));
  EXPECT_EQ(SystemPlays(), 0);
}

TEST_F(CallEndTonePlayerOverFakeTest, NothingPlaysAfterStopAndJoin) {
  MakePlayer(OneShotSoundRoute::SharedSpeaker);
  EXPECT_TRUE(player_->StopAndJoin(std::chrono::milliseconds(500)));
  player_->Play();
  EXPECT_FALSE(player_->Busy());
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  EXPECT_EQ(log_.speaker_opens.load(), 0);
}

TEST_F(CallEndTonePlayerOverFakeTest, NoRouteNoTone) {
  MakePlayer(OneShotSoundRoute::None);
  player_->Play();
  EXPECT_FALSE(player_->Busy());
  EXPECT_EQ(log_.speaker_opens.load(), 0);
  EXPECT_EQ(SystemPlays(), 0);
}

} // namespace
} // namespace pp::dude::present
