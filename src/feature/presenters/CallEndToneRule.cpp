#include "feature/presenters/CallEndToneRule.h"

#include <algorithm>

namespace pbr {

bool CallEndToneWanted(const CallEndToneFacts& facts) {
  if (!facts.was_connected || !facts.sounds_allowed || facts.other_call_live) {
    return false;
  }
  // A group goes on without us when someone else leaves: its tone is our own leaving only.
  return !facts.group || facts.cause == CallEndCause::LeftHere;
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

} // namespace pbr
