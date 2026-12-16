#include "present/CallPresenter.h"

#include "i18n/LocalizationService.h"
#include "media/AudioSession.h"

#include <gtest/gtest.h>

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

using Output = AudioSession::AudioOutput;

/** The presenter's reads of the speaker choice and the OS's output, set by the test. */
class CallSpeakerViewPresenterTest : public ::testing::Test {
protected:
  void SetUp() override {
    presenter_.SetSpeakerReadsForTest([this]() { return choice_; }, [this]() { return output_; });
  }

  CallSpeakerView ViewFor(const bool choice, const Output output) {
    choice_ = choice;
    output_ = output;
    return presenter_.SpeakerView();
  }

  bool choice_ = false;
  Output output_ = Output::Unknown;
  CallPresenter presenter_;
};

TEST_F(CallSpeakerViewPresenterTest, SpeakerChosenAndHeardIsLit) {
  const CallSpeakerView view = ViewFor(true, Output::Speaker);
  EXPECT_TRUE(view.on);
  EXPECT_FALSE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker");
  EXPECT_TRUE(presenter_.SpeakerShownOn());
}

// The iOS bug this shows: the speaker chosen, the call stuck on the earpiece. The button is unlit (what is heard) and
// pending, so the tap that follows asks for the speaker again.
TEST_F(CallSpeakerViewPresenterTest, SpeakerChosenButHeardOnTheEarpieceIsPending) {
  const CallSpeakerView view = ViewFor(true, Output::Earpiece);
  EXPECT_FALSE(view.on);
  EXPECT_TRUE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker_not_switched");
  EXPECT_FALSE(presenter_.SpeakerShownOn());
}

TEST_F(CallSpeakerViewPresenterTest, NobodyHoldingTheSessionShowsTheChoice) {
  EXPECT_TRUE(ViewFor(true, Output::Unknown).on);
  EXPECT_FALSE(ViewFor(true, Output::Unknown).pending);
  EXPECT_FALSE(ViewFor(false, Output::Unknown).on);
}

TEST_F(CallSpeakerViewPresenterTest, WiredHeadphonesAreNamed) {
  const CallSpeakerView view = ViewFor(false, Output::Wired);
  EXPECT_FALSE(view.on);
  EXPECT_FALSE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker_headphones");
}

TEST_F(CallSpeakerViewPresenterTest, ABluetoothHeadsetIsNamed) {
  const CallSpeakerView view = ViewFor(false, Output::Bluetooth);
  EXPECT_FALSE(view.on);
  EXPECT_FALSE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker_bluetooth");
}

// The button's labels are worded in English and Chinese.
TEST(CallSpeakerViewWordsTest, TheLabelsExistInEnglishAndChinese) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  for (const char* key : {"call.control.speaker", "call.control.speaker_not_switched",
                          "call.control.speaker_headphones", "call.control.speaker_bluetooth"}) {
    LocalizationService::Instance().SetPreferredLanguage("en");
    const std::string en = Tr(key);
    LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
    const std::string zh = Tr(key);
    EXPECT_FALSE(en.empty()) << key;
    EXPECT_NE(en, key);
    EXPECT_NE(zh, en) << key << ": no Chinese words (English fallback)";
  }
  LocalizationService::Instance().SetPreferredLanguage("en");
}

} // namespace
} // namespace pp::dude::present
