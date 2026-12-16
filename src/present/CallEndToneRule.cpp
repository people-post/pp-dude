#include "present/CallEndToneRule.h"

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {

bool CallEndToneWanted(const CallEndToneFacts& facts) {
  if (!facts.was_connected || !facts.sounds_allowed || facts.other_call_live) {
    return false;
  }
  // A group's call ended by the other side is not ours to mark; our own leaving and a drop (as in a 1:1 call) are.
  return !facts.group || facts.cause != CallEndCause::RemoteEnded;
}

CallEndCause CallEndCauseOf(const bool remote_ended, const bool ended_alone) {
  if (remote_ended) {
    return CallEndCause::RemoteEnded;
  }
  return ended_alone ? CallEndCause::LeftHere : CallEndCause::WentAway;
}

bool EndsConnectedCall(const CallScreen& before, const CallScreen& after) {
  if (before.kind != CallScreen::Kind::InCall || !before.was_connected || before.call_id.empty()) {
    return false;
  }
  return !(after.kind == CallScreen::Kind::InCall && after.call_id == before.call_id);
}

bool CallEndToneOnce::Take(const std::string& call_id, const CallEndToneFacts& facts) {
  if (call_id.empty() || !CallEndToneWanted(facts)) {
    return false;
  }
  if (std::find(played_.begin(), played_.end(), call_id) != played_.end()) {
    return false;
  }
  played_.push_back(call_id);
  if (played_.size() > kRemembered) {
    played_.pop_front();
  }
  return true;
}

} // namespace pp::dude::present
