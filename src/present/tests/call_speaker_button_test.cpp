#include "present/CallSpeakerButton.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

using Change = IMediaView::AudioRouteChange;

// No tap handed to the engine: the choice.
TEST(CallSpeakerButtonTest, WithoutATapItShowsTheRoute) {
  EXPECT_TRUE(CallSpeakerButtonOn(std::nullopt, Change::None, false, 0, true));
  EXPECT_FALSE(CallSpeakerButtonOn(std::nullopt, Change::Running, false, 0, false));
}

// A tap whose route change waits shows the tapped value for a while, then the real route (it may not be applied yet).
TEST(CallSpeakerButtonTest, AWaitingTapIsShownForALimitedTime) {
  const CallSpeakerTap tap{.on = true, .at_ms = 1'000};
  EXPECT_TRUE(CallSpeakerButtonOn(tap, Change::Queued, false, 1'000 + kSpeakerTapShownMs - 1, false));
  EXPECT_FALSE(CallSpeakerButtonOn(tap, Change::Queued, false, 1'000 + kSpeakerTapShownMs, false));
}

// Once the engine runs the change the tapped value holds, however long it takes, until it is applied or dropped.
TEST(CallSpeakerButtonTest, ARunningChangeHoldsTheTappedValue) {
  const CallSpeakerTap tap{.on = true, .at_ms = 1'000};
  EXPECT_TRUE(CallSpeakerButtonOn(tap, Change::Running, false, 60'000, false));
  EXPECT_FALSE(CallSpeakerButtonOn(tap, Change::None, false, 60'000, false))
      << "dropped by the stop path: the real route";
  EXPECT_TRUE(CallSpeakerButtonOn(tap, Change::None, false, 60'000, true)) << "applied: the route is the tapped one";
}

// A tap waiting behind the engine's reopen or audio rebuild keeps the tapped value however long that takes: the
// button does not flicker back to the old route and then forward again.
TEST(CallSpeakerButtonTest, AWaitingTapHoldsWhileTheDevicesReopen) {
  const CallSpeakerTap tap{.on = true, .at_ms = 1'000};
  EXPECT_TRUE(CallSpeakerButtonOn(tap, Change::Queued, true, 1'000 + 10 * kSpeakerTapShownMs, false));
  EXPECT_FALSE(CallSpeakerButtonOn(tap, Change::Queued, false, 1'000 + 10 * kSpeakerTapShownMs, false));
}

// Android with media up: the engine changes the route around the mic. The developer trigger asks for the old order
// once (route now, reopen after). Elsewhere, or with no media, the route just changes.
TEST(CallSpeakerButtonTest, ATapIsPlannedAroundTheMicOnlyWhereTheMicWouldBeLost) {
  const CallSpeakerTapPlan around = PlanCallSpeakerTap(/*needs_reopen=*/true, /*dev_old_order=*/false);
  EXPECT_TRUE(around.around_the_mic);
  EXPECT_FALSE(around.reopen_after);
  const CallSpeakerTapPlan old_order = PlanCallSpeakerTap(true, true);
  EXPECT_FALSE(old_order.around_the_mic);
  EXPECT_TRUE(old_order.reopen_after);
  for (const bool dev : {false, true}) {
    const CallSpeakerTapPlan plain = PlanCallSpeakerTap(false, dev);
    EXPECT_FALSE(plain.around_the_mic);
    EXPECT_FALSE(plain.reopen_after);
  }
}

using Output = AudioSession::AudioOutput;

// The speaker chosen and heard on it: lit, the plain label.
TEST(CallSpeakerViewTest, ChosenAndHeardOnTheSpeakerIsLit) {
  const CallSpeakerView view = CallSpeakerViewFor(/*wanted=*/true, /*settling=*/false, Output::Speaker);
  EXPECT_TRUE(view.on);
  EXPECT_FALSE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker");
}

// The speaker chosen, the call still heard on the earpiece: the switch did not take. The button shows what is heard
// (unlit, so a tap asks for the speaker again) and says so.
TEST(CallSpeakerViewTest, ChosenButHeardOnTheEarpieceIsASwitchThatDidNotTake) {
  const CallSpeakerView view = CallSpeakerViewFor(true, false, Output::Earpiece);
  EXPECT_FALSE(view.on);
  EXPECT_TRUE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker_not_switched");
}

// The reverse: the earpiece chosen, the call heard on the speaker.
TEST(CallSpeakerViewTest, EarpieceChosenButHeardOnTheSpeakerIsASwitchThatDidNotTake) {
  const CallSpeakerView view = CallSpeakerViewFor(false, false, Output::Speaker);
  EXPECT_TRUE(view.on);
  EXPECT_TRUE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker_not_switched");
}

TEST(CallSpeakerViewTest, EarpieceChosenAndHeardIsPlainAndUnlit) {
  const CallSpeakerView view = CallSpeakerViewFor(false, false, Output::Earpiece);
  EXPECT_FALSE(view.on);
  EXPECT_FALSE(view.pending);
  EXPECT_STREQ(view.label_key, "call.control.speaker");
}

// Nothing holds the session (no call audio, no ringback) or the platform cannot tell (desktop): the choice.
TEST(CallSpeakerViewTest, AnUnknownOutputFallsBackToTheChoice) {
  for (const bool wanted : {false, true}) {
    const CallSpeakerView view = CallSpeakerViewFor(wanted, false, Output::Unknown);
    EXPECT_EQ(view.on, wanted);
    EXPECT_FALSE(view.pending);
    EXPECT_STREQ(view.label_key, "call.control.speaker");
  }
}

// Headphones or a Bluetooth headset: not the loudspeaker (unlit: a tap asks for it), the label names the headset.
TEST(CallSpeakerViewTest, AHeadsetIsNamedAndNeverPending) {
  for (const bool wanted : {false, true}) {
    const CallSpeakerView wired = CallSpeakerViewFor(wanted, false, Output::Wired);
    EXPECT_FALSE(wired.on);
    EXPECT_FALSE(wired.pending);
    EXPECT_STREQ(wired.label_key, "call.control.speaker_headphones");
    const CallSpeakerView bluetooth = CallSpeakerViewFor(wanted, false, Output::Bluetooth);
    EXPECT_FALSE(bluetooth.on);
    EXPECT_FALSE(bluetooth.pending);
    EXPECT_STREQ(bluetooth.label_key, "call.control.speaker_bluetooth");
  }
  const CallSpeakerView other = CallSpeakerViewFor(true, false, Output::Other);
  EXPECT_FALSE(other.on);
  EXPECT_FALSE(other.pending);
  EXPECT_STREQ(other.label_key, "call.control.speaker");
}

// Just after a tap the OS's output may still be the old one: the tap shows, never "not switched".
TEST(CallSpeakerViewTest, WhileATapSettlesTheChoiceShows) {
  for (const Output output : {Output::Earpiece, Output::Speaker, Output::Wired, Output::Bluetooth}) {
    const CallSpeakerView view = CallSpeakerViewFor(true, /*settling=*/true, output);
    EXPECT_TRUE(view.on) << AudioOutputName(output);
    EXPECT_FALSE(view.pending) << AudioOutputName(output);
    EXPECT_STREQ(view.label_key, "call.control.speaker");
  }
}

// A tap is shown (and the output settles) only while its route change is being applied.
TEST(CallSpeakerButtonTest, ATapIsShownOnlyWhileItIsBeingApplied) {
  const CallSpeakerTap tap{.on = true, .at_ms = 1'000};
  EXPECT_FALSE(CallSpeakerTapShown(std::nullopt, Change::Running, false, 1'000));
  EXPECT_TRUE(CallSpeakerTapShown(tap, Change::Running, false, 60'000));
  EXPECT_TRUE(CallSpeakerTapShown(tap, Change::Queued, false, 1'000));
  EXPECT_FALSE(CallSpeakerTapShown(tap, Change::Queued, false, 1'000 + kSpeakerTapShownMs));
  EXPECT_FALSE(CallSpeakerTapShown(tap, Change::None, false, 1'000));
}

// The speaker toggle with the built-in earpiece and loudspeaker; the Audio menu once a headset,
// Bluetooth or another output is there; nothing with one output (a tablet with no earpiece).
TEST(CallOutputControlTest, TheControlFollowsTheOutputsTheDeviceHasNow) {
  using Output = AudioSession::AudioOutput;
  EXPECT_EQ(CallOutputControlFor({Output::Earpiece, Output::Speaker}, true), CallOutputControl::Toggle);
  EXPECT_EQ(CallOutputControlFor({Output::Earpiece, Output::Speaker, Output::Bluetooth}, true),
            CallOutputControl::Menu);
  EXPECT_EQ(CallOutputControlFor({Output::Speaker, Output::Wired}, true), CallOutputControl::Menu);
  EXPECT_EQ(CallOutputControlFor({Output::Speaker}, false), CallOutputControl::None) << "one output: no choice";
  EXPECT_EQ(CallOutputControlFor({Output::Speaker, Output::Unknown}, true), CallOutputControl::None);
}

TEST(CallOutputControlTest, APlatformThatListsNoOutputsKeepsItsToggle) {
  EXPECT_EQ(CallOutputControlFor({}, true), CallOutputControl::Toggle);
  EXPECT_EQ(CallOutputControlFor({}, false), CallOutputControl::None) << "a computer";
}

TEST(CallOutputControlTest, TheMenuListsEachOutputWithTheOneHeardChecked) {
  using Output = AudioSession::AudioOutput;
  const std::vector<CallOutputEntry> entries =
      CallOutputEntriesFor({Output::Earpiece, Output::Speaker, Output::Unknown, Output::Bluetooth}, Output::Bluetooth);
  EXPECT_EQ(entries, (std::vector<CallOutputEntry>{
                         {.kind = "earpiece", .current = false},
                         {.kind = "speaker", .current = false},
                         {.kind = "bluetooth", .current = true},
                     }));
  for (const CallOutputEntry& entry : entries) {
    EXPECT_EQ(AudioOutputFromName(entry.kind).has_value(), true) << entry.kind << ": the menu's choice routes there";
  }
  EXPECT_FALSE(AudioOutputFromName("unknown").has_value());
  EXPECT_FALSE(AudioOutputFromName("").has_value());
}

} // namespace
} // namespace pp::dude::present
