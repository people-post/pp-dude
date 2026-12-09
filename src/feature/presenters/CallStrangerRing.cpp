#include "feature/presenters/CallStrangerRing.h"

#include <algorithm>

namespace pbr {

namespace {
constexpr size_t kMostFollowed = 4;
}

bool StrangerRingLedger::Follow(const std::string& call_id, const std::string& caller, const bool video) {
  if (call_id.empty() || caller.empty() || Find(call_id)) {
    return false;
  }
  if (rings_.size() >= kMostFollowed) {
    rings_.erase(rings_.begin());
  }
  rings_.push_back(StrangerRing{.call_id = call_id, .caller = caller, .video = video});
  return true;
}

StrangerRing* StrangerRingLedger::Find(const std::string& call_id) {
  const auto it = std::find_if(rings_.begin(), rings_.end(),
                               [&call_id](const StrangerRing& ring) { return ring.call_id == call_id; });
  return it == rings_.end() ? nullptr : &*it;
}

std::vector<StrangerRing> StrangerRingLedger::Observe(const std::string& ringing_id, const std::string& live_id,
                                                      const std::string& answered_id,
                                                      const std::string& declined_id) {
  std::vector<StrangerRing> ended;
  std::erase_if(rings_, [&](StrangerRing& ring) {
    const std::string& id = ring.call_id;
    if (live_id == id || answered_id == id) {
      return true; // answered here: the caller's own summary records it
    }
    if (ringing_id == id && declined_id != id) {
      return false; // still ringing
    }
    ring.declined = declined_id == id;
    ended.push_back(ring);
    return true;
  });
  return ended;
}

} // namespace pbr
