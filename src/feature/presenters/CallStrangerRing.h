#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pbr {

/** A 1:1 ring followed from the moment it rang until it left the screen. */
struct StrangerRing {
  std::string call_id;
  std::string caller;
  bool video = false;
  /** The caller has no contact record (a blocked person is a contact). None: not looked up yet. */
  std::optional<bool> stranger;
  /** We pressed Decline for it (set when it ended). */
  bool declined = false;
};

/** What the app does for the chat of a stranger's ring (the app layer fills these from the messaging hub). */
struct StrangerCallPorts {
  /** The caller's direct chat is shown in the chat list (made if there is none). Never inside a ring's frame. */
  std::function<void(const std::string& caller)> keep_chat_listed;
  /**
   * Prepared on the UI thread, run on a worker: whether the ring ran out here (the call store's row for us says
   * Missed). A caller who hung up first, a call another of our devices took, and a ring that just left the screen leave
   * no such sign: no line then. Unset, or returns an empty function: no evidence.
   */
  std::function<std::function<bool()>(const std::string& call_id)> ring_timed_out;
  /** One local "missed" / "declined" line in the caller's chat; written once per call id. On the UI thread. */
  std::function<void(const StrangerRing& ring)> record_missed_call;
};

/**
 * A stranger's ring: its chat is listed when it rings (so the person can be added), and a ring that ended without
 * being answered here may leave a display-only line (CallPresenter decides on evidence). Pure: the presenter says what the call
 * surface shows each time it looks. A few rings at a time (a second ring may replace the first on screen).
 */
class StrangerRingLedger {
public:
  /** A ring is on screen. False: followed already (so nothing is asked of the store again for it). */
  bool Follow(const std::string& call_id, const std::string& caller, bool video);
  /** The followed ring `call_id`, if any (to set what the lookup found). */
  StrangerRing* Find(const std::string& call_id);

  /**
   * One look at the call surface: `ringing_id` is the call ringing now, `live_id` the call answered / in progress,
   * `answered_id` the one Accept was pressed for, `declined_id` the one Decline was pressed for (each empty for none).
   * The followed rings that just left without us answering, each once. Answered ones are dropped and never told.
   */
  std::vector<StrangerRing> Observe(const std::string& ringing_id, const std::string& live_id,
                                    const std::string& answered_id, const std::string& declined_id);

private:
  std::vector<StrangerRing> rings_;
};

} // namespace pbr
