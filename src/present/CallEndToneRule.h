#pragma once

#include "calls/CallScreen.h"

#include <deque>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/** How a call this device was in came to an end. */
enum class CallEndCause {
  /** The user hung up here (End, the ongoing-call notification, the phone's call screen), or this device left by itself. */
  LeftHere,
  /** The other side ended it (hung up). */
  RemoteEnded,
  /** The call vanished from the screen by itself: its path was lost for good, or the stack gave up. */
  WentAway,
};

/** What decides whether the short "call ended" tone plays. */
struct CallEndToneFacts {
  /** Media was live at some point in this call (CallScreen::was_connected). */
  bool was_connected = false;
  /** A group's call. */
  bool group = false;
  CallEndCause cause = CallEndCause::LeftHere;
  /** The platform can play it now (it has a way to play it, and nothing silences it). */
  bool sounds_allowed = true;
  /** Another call is live, ringing or being answered on this device: its sounds are not disturbed. */
  bool other_call_live = false;
};

/**
 * The hang-up tone (three short soft beeps) when a call that was connected ends (the other side hangs up, it drops, or the user hangs up).
 * None for a call that never connected (declined, missed, cancelled, failed to connect), none while another call is
 * live or ringing, none where sounds are not allowed. A group's call: when this device leaves it, and when it drops
 * (as a dropped 1:1 call does); never when another member leaves or the other side ends it (RemoteEnded). Another
 * member leaving does not end this device's call at all, so it never reaches this rule.
 */
bool CallEndToneWanted(const CallEndToneFacts& facts);

/** How a connected call's page went: the stack reported the other side ending it, or this device's alone wait ran out. */
CallEndCause CallEndCauseOf(bool remote_ended, bool ended_alone);

/**
 * The screen showed a call that was connected (`before`) and now shows neither it nor any in-call page of it (`after`:
 * nothing, a ring, another call): it ended on this device.
 */
bool EndsConnectedCall(const CallScreen& before, const CallScreen& after);

/**
 * Once per call id: a call's end is seen more than once (the user's Leave clears the screen, then the engine reaches
 * Idle; a remote end is followed by the screen going), and the tone plays only on the first.
 */
class CallEndToneOnce {
public:
  /** True the first time `call_id` is taken with `facts` that want the tone; false after that, and with no call id. */
  bool Take(const std::string& call_id, const CallEndToneFacts& facts);

private:
  static constexpr size_t kRemembered = 16;
  std::deque<std::string> played_;
};

} // namespace pp::dude::present
