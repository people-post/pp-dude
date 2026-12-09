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
  /** The line counted as one unread in its chat (kept in the row, for the caller's summary that may follow). */
  bool counted = false;
  /** A notice was raised for it (the user was away). */
  bool noticed = false;
};
/** The stable id of a call's one local line, so it is written at most once. */
std::string MissedCallLineId(const std::string& call_id);
/**
 * Write the one local line for `missed` in `thread_id`: a local system row (control_type `call_missed`, its detail has
 * the call id so the transcript can leave it out when the caller's own call summary for that call is there), never
 * sent, never model history (kLocalActionGeneration); `counted` / `noticed` are what the caller already did for it. Returns the preview words when it
 * was written; none when the line was there already (nothing changes).
 */
Roe<std::optional<std::string>> RecordMissedCallLine(IThreadStore& store, const std::string& thread_id,
                                                     const MissedCall& missed, int64_t now_ms);
/** What a missed line's row says it added when written; the row is cleared of it (read once, see below). */
struct MissedLineMarks {
  bool counted = false;
  bool noticed = false;
};
/**
 * The caller's own summary of `call_id` arrived (a missed or cancelled call is news to its callee, so the chat counted
 * it and may have raised a notice too): read the marks of the line already written for that call and clear them, so
 * a second look finds none. Both false: no line, a declined one, or already taken.
 */
Roe<MissedLineMarks> TakeMissedLineMarks(IThreadStore& store, const std::string& thread_id, const std::string& call_id);
/** What the arrival of that summary must undo so the call is one unread and one notice, not two. */
struct SummaryAfterMissedLine {
  bool take_back_unread = false;
  bool swallow_notice = false;
};
/**
 * `summary_counts_unread`: the chat counted the summary (CountsAsUnread now); `user_attentive`: no notice comes for it
 * now. Nothing is undone for what the summary did not itself add or what the line did not add first.
 */
SummaryAfterMissedLine DecideAfterSummary(const MissedLineMarks& marks, bool summary_counts_unread,
                                          bool user_attentive);
/** What a ring ended unanswered asks the app to show: the notice for the chat (empty when none is due). */
struct MissedCallNotice {
  std::string thread_id;
  std::string body;
};
/** What a missed line adds for `missed` in a chat: counted unless declined or the open chat in front of the user. */
MissedLineMarks MissedLineMarksFor(bool declined, bool chat_is_open, bool user_attentive);
/**
 * The summary of `call_id` (the chat counted it already, as `summary_counts_unread` says) reached `thread_id`: takes
 * back the one unread the line had counted, once; what it did is returned (nothing: no such line, or settled).
 */
SummaryAfterMissedLine SettleSummaryAfterMissedLine(IThreadStore& store, const std::string& thread_id,
                                                    const std::string& call_id, bool summary_counts_unread,
                                                    bool user_attentive);
/**
 * A call summary (or any message id: the arguments are the inbound-message callback's) reached `thread_id`:
 * SettleSummaryAfterMissedLine, asked with the app's own state. True: its notice is swallowed.
 */
bool NoteCallSummaryAfterMissedLine(ConversationsHub& hub, const std::string& id, const std::string& thread_id);
/** A stranger rings: its caller's chat (made if there is none) is shown in the chat list, with the Add / Block bar. */
void KeepStrangerCallChatListed(ConversationsHub& hub, const std::string& caller);
/**
 * The ring ended unanswered: the line in the caller's chat, which is listed too. Missed (not declined): it counts as
 * unread like any missed call, unless that chat is open in front of the user, and the notice is returned when the user
 * is away; declined: the preview only, no unread (a declined call's summary is quiet too).
 */
std::optional<MissedCallNotice> RecordMissedStrangerCall(ConversationsHub& hub, const std::string& caller,
                                                         const MissedCall& missed);

} // namespace pbr
