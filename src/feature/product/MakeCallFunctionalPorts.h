#pragma once

#include "calls/hub/CallFunctionalPorts.h"
#include "messaging/hub/ConversationsHub.h"

namespace pp::calls {
class CallUiBackend;
} // namespace pp::calls

namespace pbr {

class SessionStore;

/** Optional session_store wires profile `call_diagnostics` (CLI `--debug` still ORs in). */
CallFunctionalPorts MakeCallFunctionalPorts(CallUiBackend& backend, ConversationsHub& hub,
                                            SessionStore* session_store = nullptr);

/** The one grey line per caller for calls "who can call me" dropped (DEV/PLAN-call-stranger-declined.md). */
std::string BlockedCallLineId(const std::string& caller);
/** How many counted call ids the line keeps (a redelivered invite, after a restart too, is not counted again). */
inline constexpr size_t kBlockedCallIdsKept = 20;
/**
 * Count the dropped call `blocked` in its caller's line in `thread_id` (the line is made on the first): a local
 * system row (control_type `call_blocked`, words made by the transcript), never sent, no unread, never model history
 * (kLocalActionGeneration). Its time is this call's (`now_ms`; an expired invite's own time), never earlier than it
 * was. Returns the preview words to show with the chat moved up to now; none when the list stays as it is (this call
 * counted already, or an expired invite — its first write places the chat by the line's own time).
 */
Roe<std::optional<std::string>> RecordBlockedCallLine(IThreadStore& store, const std::string& thread_id,
                                                      const BlockedCallInvite& blocked, int64_t now_ms);

/** A stranger's ring that ended without us answering (the callee's device keeps no record of it otherwise). */
struct MissedCall {
  std::string call_id;
  bool video = false;
  /** We pressed Decline (the line says "Declined"); else missed. */
  bool declined = false;
};
/** The stable id of a call's one local line, so it is written at most once. */
std::string MissedCallLineId(const std::string& call_id);
/**
 * Write the one local line for `missed` in `thread_id`: a local system row (control_type `call_missed`, its detail has
 * the call id so the transcript can leave it out when the caller's own call summary for that call is there), never
 * sent, no unread (as call_blocked), never model history (kLocalActionGeneration). Returns the preview words when it
 * was written; none when the line was there already (nothing changes).
 */
Roe<std::optional<std::string>> RecordMissedCallLine(IThreadStore& store, const std::string& thread_id,
                                                     const MissedCall& missed, int64_t now_ms);
/** A stranger rings: its caller's chat (made if there is none) is shown in the chat list, with the Add / Block bar. */
void KeepStrangerCallChatListed(ConversationsHub& hub, const std::string& caller);
/** The ring ended unanswered: the line in the caller's chat, which is listed too; the list shows it as the preview. */
void RecordMissedStrangerCall(ConversationsHub& hub, const std::string& caller, const MissedCall& missed);

} // namespace pbr
