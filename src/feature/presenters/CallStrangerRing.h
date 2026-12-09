#pragma once

#include <functional>
#include <optional>
#include <string>

namespace pbr {

/** A 1:1 ring from someone who is not a contact (yet), followed from the moment it rang until it ended. */
struct StrangerRing {
  std::string call_id;
  std::string caller;
  bool video = false;
  /** We pressed Decline (else it was missed: they hung up, or nobody answered in time). */
  bool declined = false;
};

/** What the app does for the chat of a stranger's ring (the app layer fills both from the messaging hub). */
struct StrangerCallPorts {
  /** The caller's direct chat is shown in the chat list (made if there is none). */
  std::function<void(const std::string& caller)> keep_chat_listed;
  /** One local "missed call" line in the caller's chat; written once per call id. */
  std::function<void(const StrangerRing& ring)> record_missed_call;
};

/**
 * "A stranger's call counts like a message": the ring's chat is listed when it rings (Begin), and a ring that ended
 * without being answered here is told once (Observe) so the chat gets its "missed call" line. Pure: the call
 * presenter says what the call surface shows each time it looks; one ring at a time (a second ring replaces the first,
 * which is then over).
 */
class StrangerRingLedger {
public:
  /** A ring from a stranger is on screen. False: this call is followed already (the chat was listed then). */
  bool Begin(const std::string& call_id, const std::string& caller, bool video);

  /**
   * One look at the call surface: `ringing_id` is the call ringing now, `live_id` the call answered / in progress,
   * `answered_id` the one Accept was pressed for, `declined_id` the one Decline was pressed for (each empty for none).
   * The followed ring when it just ended without us answering; none while it rings, once answered (never told then),
   * and once it was told (told once).
   */
  std::optional<StrangerRing> Observe(const std::string& ringing_id, const std::string& live_id,
                                      const std::string& answered_id, const std::string& declined_id);

private:
  std::optional<StrangerRing> ring_;
};

} // namespace pbr
