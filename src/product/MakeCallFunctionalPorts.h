#pragma once

#include "calls/hub/CallFunctionalPorts.h"
#include "calls/ICallSessionStore.h"
#include "messaging/hub/ConversationsHub.h"
#include "product/types/Names.h"

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace pp::calls {
class CallUiBackend;
} // namespace pp::calls

namespace pp::dude::product {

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

/** A stranger's ring that ended without us answering (the caller's own summary of the call may or may not arrive). */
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
/**
 * Whether the incoming ring `call_id` ran out here: the call store's row for `local_identity` says Missed (the invite's
 * time ran out, or the call was left over from before a restart). The one sign of an unanswered ring the app can read:
 * a caller who hung up first, or another device of ours taking the call, leave our row as it was (invited / ringing),
 * and the library's end reason is not exposed. Nothing found or unreadable: false.
 */
bool RingRanOutHere(const pp::calls::ICallSessionStore& sessions, const std::string& call_id,
                    const std::string& local_identity);
/**
 * The ring ended unanswered (declined here or ran out here): the caller's direct chat is made if there is none, the
 * local line is written, and the chat is listed with the line as its preview. Nothing is made or listed before this
 * (a ring that was cancelled or answered elsewhere writes no line, so it leaves no chat). Written once per call.
 */
void RecordMissedStrangerCall(IThreadStore& store, ContactsStore& contacts, InboxController& inbox,
                              const std::string& caller, const MissedCall& missed);
void RecordMissedStrangerCall(ConversationsHub& hub, const std::string& caller, const MissedCall& missed);

} // namespace pp::dude::product
