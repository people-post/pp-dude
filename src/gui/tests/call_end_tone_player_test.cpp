// The "call ended" tone's file and the WAV reading around it. No audio device is opened.
#include "gui/CallEndTonePlayer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace pbr {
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

// assets/sounds/call_end.wav is what ships: a short, soft, mono 16-bit file (scripts/ui/gen_call_end_tone.py).
TEST(CallEndTonePlayerTest, TheShippedToneIsShortAndSoft) {
  const Pcm16Sound sound = ParsePcm16Wav(ReadFile(std::string(PP_BROWSER_ASSETS_DIR) + "/sounds/call_end.wav"));
  ASSERT_TRUE(sound.Valid()) << "assets/sounds/call_end.wav is missing or not 16-bit mono PCM";
  EXPECT_GT(sound.Seconds(), 0.15);
  EXPECT_LT(sound.Seconds(), 0.5);
  int peak = 0;
  for (const int16_t s : sound.samples) {
    peak = std::max(peak, std::abs(static_cast<int>(s)));
  }
  const double dbfs = 20.0 * std::log10(peak / 32768.0);
  EXPECT_LT(dbfs, -9.0) << "soft: well under full scale";
  EXPECT_GT(dbfs, -20.0) << "still audible";
  // It starts and ends at silence (faded), so it never clicks.
  EXPECT_LT(std::abs(static_cast<int>(sound.samples.front())), 200);
  EXPECT_LT(std::abs(static_cast<int>(sound.samples.back())), 200);
}

} // namespace
} // namespace pbr
