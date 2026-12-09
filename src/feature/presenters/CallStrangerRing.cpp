#include "feature/presenters/CallStrangerRing.h"

namespace pbr {

bool StrangerRingLedger::Begin(const std::string& call_id, const std::string& caller, const bool video) {
  if (call_id.empty() || caller.empty() || (ring_ && ring_->call_id == call_id)) {
    return false;
  }
  ring_ = StrangerRing{.call_id = call_id, .caller = caller, .video = video};
  return true;
}

std::optional<StrangerRing> StrangerRingLedger::Observe(const std::string& ringing_id, const std::string& live_id,
                                                        const std::string& answered_id,
                                                        const std::string& declined_id) {
  if (!ring_) {
    return std::nullopt;
  }
  const std::string& id = ring_->call_id;
  if (live_id == id || answered_id == id) {
    ring_.reset(); // answered here: the caller's own summary records it
    return std::nullopt;
  }
  if (ringing_id == id && declined_id != id) {
    return std::nullopt; // still ringing
  }
  StrangerRing ended = *ring_;
  ended.declined = declined_id == id;
  ring_.reset();
  return ended;
}

} // namespace pbr
