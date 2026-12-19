#include "view/CallChromeSync.h"
#include "view/shell/ShellCallChromePorts.h"

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <vector>
#include "view/types/Names.h"

TEST(CallChromeSyncTest, IdlePollUnchangedIsNone) {
  pp::dude::view::CallChromeLayer layer;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(layer, layer), pp::dude::view::CallChromeUpdate::None);
}

TEST(CallChromeSyncTest, RingAppearRemounts) {
  pp::dude::view::CallChromeLayer synced;
  pp::dude::view::CallChromeLayer next;
  next.ring_active = true;
  next.ring_call_id = "c1";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, RingPricingPresenceRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.ring_active = true;
  synced.ring_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.ring_show_pricing = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

// The awaiting page becomes the real ring in place: every difference between them is a bound value, so it is a dirty
// and never a remount (a remount flashed the page); the ring appearing from nothing still mounts.
TEST(CallChromeSyncTest, AwaitingRingBecomesTheRealRingByDirtyOnly) {
  pp::dude::view::CallChromeLayer awaiting;
  awaiting.ring_active = true;
  awaiting.ring_awaiting_invite = true;
  awaiting.ring_phone_title = "Incoming call, connecting…";
  pp::dude::view::CallChromeLayer real = awaiting;
  real.ring_awaiting_invite = false;
  real.ring_call_id = "c1";
  real.ring_phone_title = "Bob";
  real.ring_phone_subtitle = "PP voice call";
  real.ring_avatar = "photo|bob.png";
  real.ring_steps = "Call received|On the encrypted network|Bob|-d|pme.png|3";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, real), pp::dude::view::CallChromeUpdate::DirtyOnly);
  pp::dude::view::CallChromeLayer only_flag = awaiting;
  only_flag.ring_awaiting_invite = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, only_flag), pp::dude::view::CallChromeUpdate::DirtyOnly);
  // The three lines and our own avatar turning over (the unlock making our photo readable) are dirties too.
  pp::dude::view::CallChromeLayer lines = awaiting;
  lines.ring_steps = "Call received|Joining…|Verifying|c-|p|0";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, lines), pp::dude::view::CallChromeUpdate::DirtyOnly);
  pp::dude::view::CallChromeLayer nothing;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(nothing, awaiting), pp::dude::view::CallChromeUpdate::Remount)
      << "appears from nothing";
  pp::dude::view::CallChromeLayer other = real;
  other.ring_call_id = "c2";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(real, other), pp::dude::view::CallChromeUpdate::Remount)
      << "another call: still a remount";
  pp::dude::view::CallChromeLayer paid = awaiting;
  paid.ring_show_pricing = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, paid), pp::dude::view::CallChromeUpdate::Remount)
      << "pricing is structure";
  pp::dude::view::CallChromeLayer charge = awaiting;
  charge.ring_accept_charge_enabled = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, charge), pp::dude::view::CallChromeUpdate::Remount)
      << "the charge block";
  pp::dude::view::CallChromeLayer guest = awaiting;
  guest.ring_guest_hint = "Joining shows you to everyone";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, guest), pp::dude::view::CallChromeUpdate::Remount)
      << "the guest line";
  // The group blocks and the voice-answer button are switched by bound flags: a change alone is a dirty.
  pp::dude::view::CallChromeLayer group = awaiting;
  group.ring_group = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, group), pp::dude::view::CallChromeUpdate::DirtyOnly)
      << "group";
  pp::dude::view::CallChromeLayer video = awaiting;
  video.ring_video_allowed = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(awaiting, video), pp::dude::view::CallChromeUpdate::DirtyOnly)
      << "video";
}

// The story page: a stage advance (the reached row, the step words, the scroll) is bound, so it only dirties and keeps
// the pair's spark and the spinner running; a change of the list's shape (rows, lead rows, spark side) remounts.
TEST(CallChromeSyncTest, AStoryStageAdvanceWithTheSameShapeIsDirtyOnlyAndAShapeChangeRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_story_active = true;
  synced.in_call_story_shape = "4in|Call received|On the encrypted network|Wang";
  synced.in_call_story_stage = 0;
  synced.in_call_story_steps = "Answered|Finding the most secure line…|Opening your line to them…|Connected";
  synced.in_call_story_scroll = "0dp|auto";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_story_stage = 1;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly)
      << "the reached row";
  next.in_call_story_steps = "Answered|Found: direct line|Opening your line to them…|Connected";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly)
      << "the words swap";
  next.in_call_story_scroll = "-34dp|170dp";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly)
      << "the scroll";
  pp::dude::view::CallChromeLayer shape = synced;
  shape.in_call_story_shape = "5out";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, shape), pp::dude::view::CallChromeUpdate::Remount)
      << "another list";
  pp::dude::view::CallChromeLayer ended = synced;
  ended.in_call_story_active = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, ended), pp::dude::view::CallChromeUpdate::Remount)
      << "the hero page takes over";
}

// The 1:1 story page shows no status line: the status word changing mid-story does not remount it (that restarted the
// spark); the group card shows it and still does.
TEST(CallChromeSyncTest, AStatusWordChangeDoesNotRemountTheOneToOneStoryPage) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_story_active = true;
  synced.in_call_subtitle = "Calling…";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_subtitle = "Connecting…";
  EXPECT_NE(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  synced.in_call_show_roster = true;
  next.in_call_show_roster = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, RingDisappearRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.ring_active = true;
  synced.ring_call_id = "c1";
  pp::dude::view::CallChromeLayer next;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, StatusSubtitleRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_subtitle = "Connecting…";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_subtitle = "Connected";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

// The clock ticking dirties the clock alone, not the whole call group (B146; the phone page idles between ticks).
TEST(CallChromeSyncTest, ElapsedSubtitleTicksArePartsOnly) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_subtitle = "0:01";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_subtitle = "0:02";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
}

TEST(CallChromeSyncTest, MicLevelOnlyIsLevelsOnlyWhileMetersShow) {
  pp::dude::view::CallChromeLayer synced;
  synced.meters_drawn = true; // a markup that binds the meters (none does today: the next test)
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_mic_level = 0;
  synced.in_call_mic_hint = "Silent";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_mic_level = 3;
  next.in_call_mic_hint = "Speaking";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::LevelsOnly);
}

// No markup draws the meters any more (the desktop's Expanded bar that had them is gone, the phone page
// never had them), so a 1:1 desktop call's level change - every frame - is no update at all, not a LevelsOnly that
// ran the whole ApplyCallChromeSnapshot for four unbound variables.
TEST(CallChromeSyncTest, ALevelChangeIsNoUpdateWhileNoMarkupDrawsTheMeters) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_mode = pp::dude::view::CallChromeMode::Expanded; // a 1:1 call on the desktop
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_mic_level = 3;
  next.in_call_peer_level = 2;
  next.in_call_mic_hint = "Speaking";
  EXPECT_FALSE(next.meters_drawn) << "what CallController sends";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None);
}

// Our video paused by the network is one bound note (the picture's chip): a part, dirtied alone, not a
// DirtyOnly that re-dirties every call variable.
TEST(CallChromeSyncTest, OurVideoPausedIsAPartDirtiedAlone) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_video_paused = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
  pp::dude::view::CallInProgressState before;
  pp::dude::view::CallInProgressState after = before;
  after.video_paused = true;
  const std::vector<const char*> changed = pp::dude::view::CallChromeChangedVariables(before, after);
  EXPECT_EQ(std::vector<std::string>(changed.begin(), changed.end()),
            std::vector<std::string>{"call_in_progress_video_paused"});
}

TEST(CallChromeSyncTest, LevelChangeWithoutMetersOnScreenIsNone) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_peer_level = 4;
  next.in_call_peer_hint = "Loud";

  synced.in_call_show_roster = next.in_call_show_roster = true; // group call
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None);

  synced.in_call_show_roster = next.in_call_show_roster = false;
  synced.in_call_mode = next.in_call_mode = pp::dude::view::CallChromeMode::Immersive;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None);

  synced.in_call_mode = next.in_call_mode = pp::dude::view::CallChromeMode::Minimized;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None);
}

TEST(CallChromeSyncTest, LevelAndTimerTogetherArePartsOnly) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_elapsed = "0:05";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_elapsed = "0:06";
  next.in_call_mic_level = 2;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
}

namespace {

pp::dude::view::CallChromeLayer OneToOneCall(int mic_level) {
  pp::dude::view::CallChromeLayer layer;
  layer.meters_drawn = true; // the gate's throttle, for a markup that binds the meters
  layer.in_call_active = true;
  layer.in_call_id = "c1";
  layer.in_call_mic_level = mic_level;
  return layer;
}

} // namespace

TEST(CallChromeSyncGateTest, MetersArePushedAtMostEveryIntervalAndTheHeldLevelCatchesUp) {
  using std::chrono::milliseconds;
  const auto t0 = std::chrono::steady_clock::time_point{} + std::chrono::hours(1);
  pp::dude::view::CallChromeSyncGate gate;
  ASSERT_EQ(gate.Decide(OneToOneCall(0), t0), pp::dude::view::CallChromeUpdate::Remount); // call appears

  EXPECT_EQ(gate.Decide(OneToOneCall(2), t0 + milliseconds(10)), pp::dude::view::CallChromeUpdate::LevelsOnly);
  // Inside the interval: held back.
  EXPECT_EQ(gate.Decide(OneToOneCall(4), t0 + milliseconds(100)), pp::dude::view::CallChromeUpdate::None);
  // The level then stays at 4; once the interval has passed the same poll pushes it.
  EXPECT_EQ(gate.Decide(OneToOneCall(4), t0 + milliseconds(150)), pp::dude::view::CallChromeUpdate::None);
  EXPECT_EQ(gate.Decide(OneToOneCall(4), t0 + milliseconds(260)), pp::dude::view::CallChromeUpdate::LevelsOnly);
  // Pushed: nothing left to do.
  EXPECT_EQ(gate.Decide(OneToOneCall(4), t0 + milliseconds(600)), pp::dude::view::CallChromeUpdate::None);
}

TEST(CallChromeSyncGateTest, OtherChangesAreNeverHeldBack) {
  const auto t0 = std::chrono::steady_clock::time_point{} + std::chrono::hours(1);
  pp::dude::view::CallChromeSyncGate gate;
  gate.Decide(OneToOneCall(0), t0);
  ASSERT_EQ(gate.Decide(OneToOneCall(3), t0), pp::dude::view::CallChromeUpdate::LevelsOnly);
  pp::dude::view::CallChromeLayer muted = OneToOneCall(0);
  muted.in_call_muted = true;
  EXPECT_EQ(gate.Decide(muted, t0 + std::chrono::milliseconds(5)), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

TEST(CallChromeSyncGateTest, MetersComingBackOnScreenShowTheNewestLevel) {
  const auto t0 = std::chrono::steady_clock::time_point{} + std::chrono::hours(1);
  pp::dude::view::CallChromeSyncGate gate;
  pp::dude::view::CallChromeLayer group = OneToOneCall(0);
  group.in_call_show_roster = true;
  gate.Decide(group, t0);
  for (int level = 1; level <= 5; ++level) {
    group.in_call_mic_level = level;
    EXPECT_EQ(gate.Decide(group, t0 + std::chrono::milliseconds(level)), pp::dude::view::CallChromeUpdate::None);
  }
  // Leaving the roster remounts the chrome, which binds the whole snapshot (level 5 included).
  EXPECT_EQ(gate.Decide(OneToOneCall(5), t0 + std::chrono::milliseconds(10)),
            pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, SwitchCallIdRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.ring_active = true;
  synced.ring_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.ring_call_id = "c2";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, CameraPresenceRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_show_camera = true;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_show_camera = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, FlipPresenceRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_show_flip = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, MuteSpeakerCameraDirties) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_muted = false;
  synced.in_call_speaker_on = true;
  synced.in_call_camera_on = false;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_muted = true;
  next.in_call_speaker_on = false;
  next.in_call_camera_on = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

// The speaker button's pending state and label (the headset heard, a switch that did not take) are bound: they dirty.
TEST(CallChromeSyncTest, SpeakerPendingAndLabelDirty) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_output_control = pp::dude::view::CallOutputControl::Toggle;
  synced.in_call_speaker_label = "Speaker";
  pp::dude::view::CallChromeLayer pending = synced;
  pending.in_call_speaker_pending = true;
  pending.in_call_speaker_label = "Not switched";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, pending), pp::dude::view::CallChromeUpdate::DirtyOnly);
  pp::dude::view::CallChromeLayer headset = synced;
  headset.in_call_speaker_label = "Bluetooth";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, headset), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

// #83: the flip button's lit state (front camera) only re-binds its class, it does not rebuild the page.
TEST(CallChromeSyncTest, CameraFacingDirtiesOnly) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_show_flip = true;
  synced.in_call_camera_front = true;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_camera_front = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

// B225: "Restoring video…" in the small picture's place only re-binds a data-if.
TEST(CallChromeSyncTest, CameraResumingDirtiesOnly) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_camera_resuming = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

TEST(CallChromeSyncTest, StagePresenceRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_stage_visible = false;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_stage_visible = true;
  next.in_call_local_preview = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, GroupRosterPresenceRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_show_roster = true;
  next.in_call_participant_count = 3;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

TEST(CallChromeSyncTest, ModeChangeRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_mode = pp::dude::view::CallChromeMode::Expanded;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_mode = pp::dude::view::CallChromeMode::Immersive;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  next.in_call_mode = pp::dude::view::CallChromeMode::Minimized;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

// #166: the chip's place is written into its markup (ShellCallChromeRml): a new side or a new height remounts.
TEST(CallChromeSyncTest, MinimizedPlaceRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_mode = pp::dude::view::CallChromeMode::Minimized;
  synced.in_call_minimized_side = 0;
  synced.in_call_minimized_y_permille = 0;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_minimized_side = 1;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount)
      << "first drop";

  synced = next;
  next.in_call_minimized_side = 2;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount)
      << "the other side";

  synced = next;
  next.in_call_minimized_y_permille = 640;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount)
      << "same side, new height";

  synced = next;
  next.in_call_minimized_tucked = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount)
      << "bar <-> handle (#189)";

  synced = next;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None)
      << "unchanged";
}

TEST(CallChromeSyncTest, MuteUnderSameModeDirties) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_mode = pp::dude::view::CallChromeMode::Immersive;
  synced.in_call_muted = false;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_muted = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

TEST(CallChromeSyncTest, DefaultModeFromRoster) {
  EXPECT_EQ(pp::dude::view::DefaultCallChromeMode(false), pp::dude::view::CallChromeMode::Expanded);
  EXPECT_EQ(pp::dude::view::DefaultCallChromeMode(true), pp::dude::view::CallChromeMode::Immersive);
}

TEST(CallChromeSyncTest, RingConflictDirties) {
  pp::dude::view::CallChromeLayer synced;
  synced.ring_active = true;
  synced.ring_call_id = "c1";
  synced.ring_conflict = false;
  synced.ring_accept_label = "Accept";
  synced.ring_decline_label = "Decline";
  pp::dude::view::CallChromeLayer next = synced;
  next.ring_conflict = true;
  next.ring_eyebrow = "You're already calling";
  next.ring_conflict_hint = "Accepting ends your call with Bob.";
  next.ring_accept_label = "End & Accept";
  next.ring_decline_label = "Ignore";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

TEST(CallChromeSyncTest, QualityChipIsPartsOnly) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_quality_bars = 4;
  synced.in_call_quality_ok = true;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_quality_bars = 1;
  next.in_call_quality_ok = false;
  next.in_call_quality_error = true;
  next.in_call_quality_label = "Poor";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
}

// The phone page's signal bar, result line and top pill are bound parts: a change dirties only them.
TEST(CallChromeSyncTest, PhoneStoryPartsArePartsOnly) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.phone = true;
  synced.in_call_mode = pp::dude::view::CallChromeMode::Immersive;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_signal_bars = 2;
  next.in_call_signal_tone = 1;
  next.in_call_signal_word = "Fair";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
  next = synced;
  next.in_call_result_text = "Connected directly · connected in 0.9 s";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
  next = synced;
  next.in_call_notice_text = "Found a closer way and moved to it";
  next.in_call_notice_fading = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);
}

// What the phone page writes into its markup remounts it: the story's steps going, the failure page, the sheet.
TEST(CallChromeSyncTest, PhoneMarkupChangesRemountAndAStageAdvanceDirties) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.phone = true;
  synced.in_call_story_active = true;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_story_active = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  next = synced;
  next.in_call_story_stage = 1; // bound: a stage advance only dirties
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
  next = synced;
  next.in_call_story_shape = "5out";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  next = synced;
  next.in_call_phone_failed = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  next = synced;
  next.in_call_story_sheet_open = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  // A new timeline line remounts only while the sheet shows it.
  synced.in_call_story_sheet_open = true;
  next = synced;
  next.in_call_story_lines.push_back({.time = "1:05", .text = "Found a closer way", .secure = true});
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  synced.in_call_story_sheet_open = next.in_call_story_sheet_open = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None);
}

// The phone page has no audio meters: a level change there pushes nothing.
TEST(CallChromeSyncTest, LevelChangeOnThePhonePageIsNone) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.phone = true;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_mic_level = 3;
  next.in_call_mic_hint = "Speaking";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::None);
}

// A roster row's mute or camera change still reaches the screen now that the clock tick no longer dirties all.
TEST(CallChromeSyncTest, RosterRowChangeDirties) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_roster = "Ana|11|--";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_roster = "Ana|11|m-";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::DirtyOnly);
}

// PartsOnly / LevelsOnly dirty exactly the variables whose value changed.
TEST(CallChromeSyncTest, ChangedVariablesAreOnlyTheOnesThatChanged) {
  pp::dude::view::CallInProgressState before;
  pp::dude::view::CallInProgressState after = before;
  EXPECT_TRUE(pp::dude::view::CallChromeChangedVariables(before, after).empty());
  after.signal_bars = 2;
  after.subtitle = "0:07";
  after.notice_fading = true;
  after.title = "not a part"; // labels go through DirtyOnly, never here
  const std::vector<const char*> changed = pp::dude::view::CallChromeChangedVariables(before, after);
  std::vector<std::string> names(changed.begin(), changed.end());
  EXPECT_EQ(names, (std::vector<std::string>{"call_in_progress_subtitle", "call_in_progress_signal_bars",
                                             "call_in_progress_notice_fading"}));
}

TEST(CallChromePortsTest, MuteClassifyNotifiesDirtyOnly) {
  // CallController path: classify mute → apply_snapshot(..., DirtyOnly), never DirtyWindow.
  std::vector<pp::dude::view::CallChromeUpdate> applied;
  pp::dude::view::ShellCallChromePorts ports;
  ports.apply_snapshot = [&](const pp::dude::view::CallChromeSnapshot&, pp::dude::view::CallChromeUpdate u) {
    applied.push_back(u);
  };

  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.in_call_muted = false;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_muted = true;

  const pp::dude::view::CallChromeUpdate update = pp::dude::view::ClassifyCallChromeUpdate(synced, next);
  ASSERT_EQ(update, pp::dude::view::CallChromeUpdate::DirtyOnly);
  ASSERT_TRUE(ports.apply_snapshot);
  pp::dude::view::CallChromeSnapshot snap;
  snap.in_progress.active = true;
  snap.in_progress.muted = true;
  ports.apply_snapshot(snap, update);
  ASSERT_EQ(applied.size(), 1u);
  EXPECT_EQ(applied[0], pp::dude::view::CallChromeUpdate::DirtyOnly);
}

// V059: the spotlight (who, and fill / fit) changes the Immersive markup: a remount, like a mode change.
TEST(CallChromeSyncTest, ASpotlightChangeRemounts) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_mode = pp::dude::view::CallChromeMode::Immersive;
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_spotlight = "22";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
  synced = next;
  next.in_call_spotlight_fill = false;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::Remount);
}

// The phone page's speaking rings are bound parts (B146): a ring going on or off dirties only the roster arrays
// whose rows changed, never the whole call group nor a remount.
TEST(CallChromeSyncTest, ASpeakingRingIsPartsOnlyAndDirtiesOnlyItsRows) {
  pp::dude::view::CallChromeLayer synced;
  synced.in_call_active = true;
  synced.in_call_id = "c1";
  synced.phone = true;
  synced.in_call_show_roster = true;
  synced.in_call_mode = pp::dude::view::CallChromeMode::Immersive;
  synced.in_call_roster = "Ana|11|--;Bo|22|--";
  pp::dude::view::CallChromeLayer next = synced;
  next.in_call_speaking = "22;";
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(synced, next), pp::dude::view::CallChromeUpdate::PartsOnly);

  pp::dude::view::CallInProgressState before;
  before.roster.resize(2);
  before.roster[0].stream_id = "11";
  before.roster[1].stream_id = "22";
  before.spotlight_rows = {before.roster[1]};
  before.strip_rows = {before.roster[0]};
  pp::dude::view::CallInProgressState after = before;
  after.roster[1].speaking = true;
  after.spotlight_rows[0].speaking = true;
  const std::vector<const char*> changed = pp::dude::view::CallChromeChangedVariables(before, after);
  std::vector<std::string> names(changed.begin(), changed.end());
  EXPECT_EQ(names, (std::vector<std::string>{"call_in_progress_roster", "call_in_progress_spotlight_rows"}))
      << "the strip's rows did not change";
}

// The output control and the outputs are written into the markup (the Audio key's icon and lit state): a change
// remounts. Our mic's silence is a bound pill: parts only, and that variable alone.
TEST(CallChromeSyncTest, TheOutputsRemountAndASilentMicIsPartsOnly) {
  using pp::dude::view::CallChromeLayer;
  using pp::dude::view::CallChromeUpdate;
  using pp::dude::view::CallOutputControl;
  CallChromeLayer toggle;
  toggle.in_call_active = true;
  toggle.in_call_id = "c1";
  toggle.in_call_output_control = CallOutputControl::Toggle;
  CallChromeLayer menu = toggle;
  menu.in_call_output_control = CallOutputControl::Menu;
  menu.in_call_outputs = {{.kind = "earpiece", .current = true}, {.kind = "speaker"}, {.kind = "wired"}};
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(toggle, menu), CallChromeUpdate::Remount);
  CallChromeLayer moved = menu;
  moved.in_call_outputs[0].current = false;
  moved.in_call_outputs[2].current = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(menu, moved), CallChromeUpdate::Remount)
      << "the key's icon is the output heard now";
  CallChromeLayer silent = toggle;
  silent.in_call_mic_silent = true;
  EXPECT_EQ(pp::dude::view::ClassifyCallChromeUpdate(toggle, silent), CallChromeUpdate::PartsOnly);
  pp::dude::view::CallInProgressState before;
  pp::dude::view::CallInProgressState after = before;
  after.mic_silent = true;
  const std::vector<const char*> changed = pp::dude::view::CallChromeChangedVariables(before, after);
  EXPECT_EQ(std::vector<std::string>(changed.begin(), changed.end()),
            std::vector<std::string>{"call_in_progress_mic_silent"});
}
