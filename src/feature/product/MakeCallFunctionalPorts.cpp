#include "feature/product/MakeCallFunctionalPorts.h"

#include "foundation/data/SessionStore.h"
#include "live/types/LiveHealth.h"
#include "calls/hub/CallUiBackend.h"
#include "conversation/LiveSessionConversation.h"
#include "core/types/Localized.h"
#include "common/ValueJson.h"
#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "common/MeshAlias.h"
#include "core/runtime/AppLifecycle.h"
#include "messaging/hub/InboxController.h"

#include <algorithm>

namespace pbr {

std::string BlockedCallLineId(const std::string& caller) {
  return "call-blocked:" + caller;
}

Roe<std::optional<std::string>> RecordBlockedCallLine(IThreadStore& store, const std::string& thread_id,
                                                      const BlockedCallInvite& blocked, const int64_t now_ms) {
  using Words = std::optional<std::string>;
  const std::string id = BlockedCallLineId(blocked.sender_identity);
  auto existing = store.GetMessage(thread_id, id);
  if (!existing) {
    return existing.error();
  }
  int64_t count = 0;
  std::vector<std::string> call_ids;
  const int64_t call_time = blocked.expired ? blocked.created_at_ms.value_or(now_ms) : now_ms;
  int64_t line_time = call_time;
  if (existing->has_value()) {
    line_time = std::max(line_time, (*existing)->timestamp); // an old invite fetched late never moves it back
    const auto payload = TryParseObject((*existing)->payload_json);
    const auto detail = payload ? TryParseObject(payload->getString("detail").value_or("")) : std::nullopt;
    if (detail) {
      count = static_cast<int64_t>(detail->getNonNegInt("count").value_or(0));
      if (const Array* ids = detail->getArray("call_ids")) {
        for (const Value& value : ids->elements) {
          if (const auto* call_id = std::get_if<std::string>(&value)) {
            call_ids.push_back(*call_id);
          }
        }
      }
    }
  }
  if (std::find(call_ids.begin(), call_ids.end(), blocked.call_id) != call_ids.end()) {
    return Words{}; // counted already (the same invite again, e.g. redelivered after a restart)
  }
  ++count;
  call_ids.push_back(blocked.call_id);
  if (call_ids.size() > kBlockedCallIdsKept) {
    call_ids.erase(call_ids.begin(), call_ids.end() - static_cast<std::ptrdiff_t>(kBlockedCallIdsKept));
  }

  const std::string words = count == 1 ? Localized("call.blocked.row.one")
                                       : Localized("call.blocked.row.many", {{"n", std::to_string(count)}});
  // The transcript words the line from its payload, in the reader's language; the stored words stand in where no
  // line is drawn (the chat list's preview on the first write, which places the chat by the line's own time).
  std::vector<Value> ids;
  for (const std::string& call_id : call_ids) {
    ids.emplace_back(call_id);
  }
  Object detail;
  detail.set("count", count);
  detail.set("setting", mesh::InboundAudienceName(blocked.audience));
  detail.set("call_ids", makeArray(std::move(ids)));
  Object payload;
  payload.set("control_type", "call_blocked");
  payload.set("detail", DumpJson(detail));
  ThreadMessage line;
  line.id = id;
  line.thread_id = thread_id;
  line.sender_contact_id = kLocalSelfContactId;
  line.content_type = ChatContentType::System;
  line.text = words;
  line.payload_json = DumpJson(payload);
  line.timestamp = line_time;
  line.delivery = MessageDelivery::Local;
  line.relay_visible = false;
  line.generation = kLocalActionGeneration; // a local note: never part of what a model is sent
  if (auto written = store.UpsertMessage(line); !written) {
    return written.error();
  }
  if (blocked.expired) {
    return Words{}; // a call long over does not move the chat up the list to now
  }
  return Words{words};
}

std::string MissedCallLineId(const std::string& call_id) {
  return "call-missed:" + call_id;
}

Roe<std::optional<std::string>> RecordMissedCallLine(IThreadStore& store, const std::string& thread_id,
                                                     const MissedCall& missed, const int64_t now_ms) {
  const std::string id = MissedCallLineId(missed.call_id);
  auto existing = store.GetMessage(thread_id, id);
  if (!existing) {
    return existing.error();
  }
  if (existing->has_value()) {
    return std::optional<std::string>{}; // written already (the end seen twice, a restart)
  }
  const std::string words = Localized(std::string(missed.declined ? "call.summary.declined" : "call.summary.missed") +
                                      (missed.video ? "_video" : "_voice"));
  Object detail;
  detail.set("call_id", missed.call_id);
  detail.set("video", static_cast<int64_t>(missed.video ? 1 : 0));
  detail.set("declined", static_cast<int64_t>(missed.declined ? 1 : 0));
  detail.set("counted", static_cast<int64_t>(missed.counted ? 1 : 0));
  detail.set("noticed", static_cast<int64_t>(missed.noticed ? 1 : 0));
  Object payload;
  payload.set("control_type", "call_missed");
  payload.set("detail", DumpJson(detail));
  ThreadMessage line;
  line.id = id;
  line.thread_id = thread_id;
  line.sender_contact_id = kLocalSelfContactId;
  line.content_type = ChatContentType::System;
  line.text = words; // the stored words stand in for the chat list's preview; the transcript words it from the payload
  line.payload_json = DumpJson(payload);
  line.timestamp = now_ms;
  line.delivery = MessageDelivery::Local;
  line.relay_visible = false;
  line.generation = kLocalActionGeneration; // a local note: never part of what a model is sent
  if (auto written = store.UpsertMessage(line); !written) {
    return written.error();
  }
  return std::optional<std::string>{words};
}

void KeepStrangerCallChatListed(ConversationsHub& hub, const std::string& caller) {
  if (!hub.IsInitialized()) {
    return;
  }
  auto resolved = ResolveSessionThread(hub.Store(), hub.Contacts(), caller, std::nullopt);
  if (!resolved || !*resolved) {
    return;
  }
  hub.Inbox().KeepListed(**resolved);
  hub.Inbox().NotifyThreadChanged();
}

Roe<MissedLineMarks> TakeMissedLineMarks(IThreadStore& store, const std::string& thread_id,
                                         const std::string& call_id) {
  auto row = store.GetMessage(thread_id, MissedCallLineId(call_id));
  if (!row) {
    return row.error();
  }
  if (!row->has_value()) {
    return MissedLineMarks{};
  }
  ThreadMessage line = **row;
  auto payload = TryParseObject(line.payload_json);
  auto detail = payload ? TryParseObject(payload->getString("detail").value_or("")) : std::nullopt;
  if (!payload || !detail) {
    return MissedLineMarks{};
  }
  MissedLineMarks marks;
  marks.counted = detail->getNonNegInt("counted").value_or(0) != 0;
  marks.noticed = detail->getNonNegInt("noticed").value_or(0) != 0;
  if (!marks.counted && !marks.noticed) {
    return marks;
  }
  detail->set("counted", static_cast<int64_t>(0));
  detail->set("noticed", static_cast<int64_t>(0));
  payload->set("detail", DumpJson(*detail));
  line.payload_json = DumpJson(*payload);
  if (auto written = store.UpsertMessage(line); !written) {
    return written.error();
  }
  return marks;
}

SummaryAfterMissedLine DecideAfterSummary(const MissedLineMarks& marks, const bool summary_counts_unread,
                                          const bool user_attentive) {
  SummaryAfterMissedLine undo;
  undo.take_back_unread = marks.counted && summary_counts_unread;
  undo.swallow_notice = marks.noticed && !user_attentive;
  return undo;
}

MissedLineMarks MissedLineMarksFor(const bool declined, const bool chat_is_open, const bool user_attentive) {
  MissedLineMarks marks;
  marks.counted = !declined && !(chat_is_open && user_attentive); // CountsAsUnread's rule
  marks.noticed = marks.counted && !user_attentive;
  return marks;
}

SummaryAfterMissedLine SettleSummaryAfterMissedLine(IThreadStore& store, const std::string& thread_id,
                                                    const std::string& call_id, const bool summary_counts_unread,
                                                    const bool user_attentive) {
  auto marks = TakeMissedLineMarks(store, thread_id, call_id);
  if (!marks) {
    return {};
  }
  const auto undo = DecideAfterSummary(*marks, summary_counts_unread, user_attentive);
  if (undo.take_back_unread) {
    if (auto thread = store.GetThread(thread_id); thread && *thread && (*thread)->unread_count > 0) {
      Thread updated = **thread;
      --updated.unread_count;
      (void)store.UpsertThread(updated);
    }
  }
  return undo;
}

bool NoteCallSummaryAfterMissedLine(ConversationsHub& hub, const std::string& id, const std::string& thread_id) {
  if (!hub.IsInitialized() || id.empty() || thread_id.empty()) {
    return false;
  }
  const bool attentive = AppLifecycle::IsUserAttentive();
  const auto undo =
      SettleSummaryAfterMissedLine(hub.Store(), thread_id, id,
                                   CountsAsUnread(thread_id, hub.Inbox().ActiveThreadId(), attentive), attentive);
  if (undo.take_back_unread) {
    hub.Inbox().NotifyThreadChanged();
  }
  return undo.swallow_notice;
}

std::optional<MissedCallNotice> RecordMissedStrangerCall(ConversationsHub& hub, const std::string& caller,
                                                         const MissedCall& missed_in) {
  if (!hub.IsInitialized()) {
    return std::nullopt;
  }
  auto resolved = ResolveSessionThread(hub.Store(), hub.Contacts(), caller, std::nullopt);
  if (!resolved || !*resolved) {
    return std::nullopt;
  }
  const std::string thread = **resolved;
  // A missed (or cancelled, timed-out) call is news like a contact's missed call: one unread, a notice when the user is
  // away. The chat open in front of the user is not unread; a call we declined is quiet (its summary is too).
  MissedCall missed = missed_in;
  const bool attentive = AppLifecycle::IsUserAttentive();
  const MissedLineMarks marks =
      MissedLineMarksFor(missed.declined, thread == hub.Inbox().ActiveThreadId(), attentive);
  missed.counted = marks.counted;
  missed.noticed = marks.noticed;
  auto words = RecordMissedCallLine(hub.Store(), thread, missed, util::NowUnixMs());
  if (!words || !*words) {
    return std::nullopt;
  }
  hub.Inbox().KeepListed(thread);
  if (missed.counted) {
    hub.Inbox().OnInboundMessagePersisted(thread, **words, attentive); // the preview and the one unread
  } else {
    (void)hub.Inbox().UpdatePreview(thread, **words);
  }
  hub.Inbox().NotifyThreadChanged();
  if (!missed.noticed) {
    return std::nullopt;
  }
  return MissedCallNotice{.thread_id = thread, .body = **words};
}

CallFunctionalPorts MakeCallFunctionalPorts(CallUiBackend& backend, ConversationsHub& hub,
                                            SessionStore* session_store) {
  CallFunctionalPorts ports;
  ports.initialized = [&hub]() { return hub.IsInitialized(); };
  ports.backend = [&backend]() -> CallUiBackend* { return &backend; };
  ports.get_thread = [&hub](const std::string& thread_id) { return hub.Store().GetThread(thread_id); };
  ports.find_contact_by_identity = [&hub](const std::string& identity, const mesh::ContactIdKind kind) {
    return hub.Contacts().FindByIdentity(identity, kind);
  };
  ports.identity_icon_local_path = [&hub](const std::string& identity) { return hub.IdentityIconLocalPath(identity); };
  ports.local_account_identity = [&hub]() -> std::optional<std::string> {
    if (auto identity = hub.Identity().Get()) {
      if (!identity->account_id.empty()) {
        return identity->account_id;
      }
    }
    return std::nullopt;
  };
  ports.group_invites_in_call = [&hub](const std::string& call_id) {
    std::vector<CallGroupInvite> invites;
    for (const GroupInviteGate::InviteInSession& invite : hub.GroupInvitesInSession(call_id)) {
      invites.push_back({.invite_id = invite.invite_nonce,
                         .group_title = invite.group_title,
                         .maker_identity = invite.inviter_identity});
    }
    return invites;
  };
  ports.join_group_invite = [&hub](const std::string& invite_id, std::function<void(Roe<void>)> done) {
    // The invite card's own Accept (ContactActionDispatcher): the group's chat opens, the inviter is told.
    Object action;
    action.set("type", "accept_group_invite");
    action.set("invite_nonce", invite_id);
    hub.Actions().DispatchAsync(DumpJson(action), [done = std::move(done)](Roe<std::optional<std::string>> accepted) {
      if (done) {
        done(accepted ? Roe<void>() : Roe<void>(accepted.error()));
      }
    });
  };
  ports.invite_guest_to_group = [&hub](const std::string& group_id, const std::string& identity,
                                       const std::string& call_id, std::function<void(Roe<void>)> done) {
    // V062 4: the ordinary group invite, made in the call (it sends a DM: off the UI thread).
    AppRuntime::PostWorkerAndReplyOnUI<Roe<void>>(
        WorkerLane::Normal,
        [&hub, group_id, identity, call_id]() -> Roe<void> {
          if (AppRuntime::IsShuttingDown() || !hub.IsInitialized()) {
            return Error("Messaging not ready");
          }
          return hub.Groups().InviteFromSession(group_id, identity, call_id);
        },
        [done = std::move(done)](Roe<void> invited) {
          if (done) {
            done(std::move(invited));
          }
        });
  };
  ports.record_blocked_call = [&hub](const BlockedCallInvite& blocked) {
    if (!hub.IsInitialized()) {
      return;
    }
    // The chat its caller's messages land in, as the call's own records find it (the conversation's resolution).
    auto resolved = ResolveSessionThread(hub.Store(), hub.Contacts(), blocked.sender_identity, std::nullopt);
    if (!resolved || !*resolved) {
      return;
    }
    const std::string thread = **resolved;
    auto words = RecordBlockedCallLine(hub.Store(), thread, blocked, util::NowUnixMs());
    if (!words) {
      return;
    }
    // The list shows the line; no unread, no badge, no sound (not OnInboundMessagePersisted).
    if (*words) {
      (void)hub.Inbox().UpdatePreview(thread, **words);
    }
    hub.Inbox().NotifyThreadChanged();
  };
  ports.call_diagnostics_enabled = [session_store]() {
    const bool pref =
        session_store && session_store->IsInitialized() && session_store->Snapshot().profile_prefs.call_diagnostics;
    return LiveDiagnosticsEnabled(pref);
  };
  return ports;
}

} // namespace pbr
