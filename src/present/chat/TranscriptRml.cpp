#include "present/chat/TranscriptRml.h"

#include "present/AttachmentRetryNote.h"
#include "view/ViewSystem.h"

#include "present/chat/ChatActionLabel.h"
#include "present/chat/DeliveryNoticeText.h"
#include "present/chat/NodeChatCards.h"
#include "view/chat/MessageTimeLabel.h"
#include "present/GroupEventText.h"
#include "present/MessageForward.h"
#include "present/chat/VoiceBubble.h"
#include "messaging/voice/AudioFilePlayer.h"
#include "messaging/voice/VoiceFile.h"
#include "common/Utilities.h"
#include "common/ValueJson.h"

#include "calls_binding/CallMessages.h"
#include "messaging/AttachmentCache.h"
#include "messaging/EditMessage.h"
#include "delivery/ChatPayloadCodec.h"
#include "conversation/GroupMembershipCodec.h"
#include "messaging/PlainTextLinks.h"
#include "delivery/PskRotateCodec.h"
#include "messaging/QuoteReply.h"
#include "delivery/TextSpans.h"
#include "core/people/AvatarGlyph.h"
#include "view/ChatFormHelper.h"
#include "delivery/types/MessagingJson.h"
#include "ai/WorkingSetCodec.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "present/types/Names.h"

// The transcript's mapping: each message becomes the plain row view/chat/TranscriptMarkup.h draws (what its bubble,
// card or line says); the markup is the view's.

namespace pp::dude::present {
namespace {

std::string RowClass(const std::string& sender_contact_id) {
  if (sender_contact_id == kLocalSelfContactId) {
    return "message-row-user";
  }
  if (sender_contact_id == kAiAssistantContactId) {
    return "message-row-ai";
  }
  return "message-row-peer";
}

bool IsSharedAnswer(const ThreadMessage& message) {
  return message.ai_invoke_mode &&
         (*message.ai_invoke_mode == "shared_reply" || *message.ai_invoke_mode == "shared_full");
}

/** A local "couldn't read a message" line: worded from its payload (rows stored before had words). */
std::optional<std::string> ReceiveFailureLine(const ThreadMessage& message) {
  if (!message.text.empty() || message.sender_contact_id != kLocalSelfContactId) {
    return std::nullopt;
  }
  auto payload = TryParseObject(message.payload_json);
  if (!payload || payload->getString("control_type").value_or("") != "receive_failure") {
    return std::nullopt;
  }
  auto detail = TryParseObject(payload->getString("detail").value_or(""));
  if (!detail) {
    return std::nullopt;
  }
  const auto reason = ReceiveFailureFromWire(detail->getString("reason").value_or(""));
  if (!reason) {
    return std::nullopt;
  }
  return ReceiveFailureText(*reason, detail->getString("sender").value_or(""),
                            detail->getString("family").value_or(""));
}

/** A local "missed call (declined by your settings)" line: worded from its payload's count, in the reader's language. */
std::optional<std::string> CallBlockedLine(const ThreadMessage& message) {
  if (message.sender_contact_id != kLocalSelfContactId) {
    return std::nullopt;
  }
  auto payload = TryParseObject(message.payload_json);
  if (!payload || payload->getString("control_type").value_or("") != "call_blocked") {
    return std::nullopt;
  }
  auto detail = TryParseObject(payload->getString("detail").value_or(""));
  const uint64_t count = detail ? detail->getNonNegInt("count").value_or(1) : 1;
  return count <= 1 ? ViewText("call.blocked.row.one")
                    : ViewText("call.blocked.row.many", {{"n", std::to_string(count)}});
}

/** A local missed / declined call line (a stranger's ring nobody answered here): its payload's call id and words. */
struct MissedCallLine {
  std::string call_id;
  std::string text;
};

std::optional<MissedCallLine> MissedCallLineOf(const ThreadMessage& message) {
  if (message.sender_contact_id != kLocalSelfContactId ||
      message.payload_json.find("call_missed") == std::string::npos) {
    return std::nullopt;
  }
  auto payload = TryParseObject(message.payload_json);
  if (!payload || payload->getString("control_type").value_or("") != "call_missed") {
    return std::nullopt;
  }
  auto detail = TryParseObject(payload->getString("detail").value_or(""));
  if (!detail) {
    return std::nullopt;
  }
  const bool video = detail->getNonNegInt("video").value_or(0) != 0;
  const bool declined = detail->getNonNegInt("declined").value_or(0) != 0;
  const std::string key =
      std::string(declined ? "call.summary.declined" : "call.summary.missed") + (video ? "_video" : "_voice");
  return MissedCallLine{.call_id = detail->getString("call_id").value_or(""), .text = ViewText(key)};
}

/** The calls the caller's own call summaries in `entries` record (a local missed line for one of them is a duplicate). */
std::unordered_set<std::string> SummarizedCallIds(const std::vector<TranscriptRow>& entries) {
  std::unordered_set<std::string> ids;
  bool any_missed_line = false;
  for (const TranscriptRow& entry : entries) {
    any_missed_line = any_missed_line || MissedCallLineOf(entry.message).has_value();
  }
  if (!any_missed_line) {
    return ids;
  }
  for (const TranscriptRow& entry : entries) {
    if (auto summary = calls_binding::CallSummaryOf(entry.message)) {
      ids.insert(summary->call_id);
    }
  }
  return ids;
}

/** A local "this message did not go out" line under a message: worded from its payload, in the reader's language. */
std::optional<std::string> SendFailureLine(const ThreadMessage& message, const TranscriptFacts& facts) {
  const auto reason = SendFailureRowReason(message);
  if (!reason) {
    return std::nullopt;
  }
  if (*reason == kGroupMembersMissedWire) {
    return GroupMembersMissedText();
  }
  if (const auto line = facts.send_failure_line ? facts.send_failure_line(message) : std::nullopt) {
    return line;
  }
  return SendFailureText(SendFailureFromWire(*reason).value_or(SendFailure::Unknown));
}

/** A system row's stored text; a line its writer stores in English shows in the UI language. */
std::string StoredSystemText(const ThreadMessage& message) {
  return StoredSystemLineText(message.text).value_or(message.text);
}

/** The route a transport draws: none for Local. */
TranscriptRoute RouteOf(const MessageTransport transport) {
  switch (transport) {
    case MessageTransport::Direct:
      return TranscriptRoute::Direct;
    case MessageTransport::Relay:
      return TranscriptRoute::Relay;
    case MessageTransport::Local:
      break;
  }
  return TranscriptRoute::None;
}

/** What a message's time says besides the time: its send mark, and the node relay that carried it (ViaNodeText). */
struct TimeMarks {
  SendMark send = SendMark::None;
  std::string via_node;
};

/** A message's time as its bubble or card shows it: no route for an unknown one or while our own is queued or failed. */
TranscriptTime TimeOf(const ThreadMessage& message, const TimeMarks& marks) {
  TranscriptTime time;
  time.clock = MessageClockLabel(message.timestamp);
  time.route = message.transport ? RouteOf(*message.transport) : TranscriptRoute::None;
  time.send_marked = marks.send != SendMark::None;
  time.via_node = marks.via_node;
  return time;
}

/** A call summary: state icon + duration / short outcome word + the time, in a small pill on the starter's side (Kenneth 2026-10-23). */
TranscriptCallRow CallRowOf(const CallSummaryRow& row, bool tappable, const std::string& clock,
                            const std::optional<MessageTransport>& transport) {
  const CallRowLook look = CallRowLookOf(row);
  TranscriptCallRow out;
  out.connected = row.connected;
  out.tappable = tappable;
  out.video = row.video;
  out.icon = look.icon;
  out.text = look.text;
  // The record's own transport, which may differ from the call's audio path. A group call's media always goes through
  // the server, so it shows the relay icon.
  out.route = row.group ? TranscriptRoute::Relay : RouteOf(transport.value_or(MessageTransport::Local));
  out.clock = clock;
  return out;
}

TranscriptBody SystemBody(const TranscriptRow& entry, const TranscriptFacts& facts,
                          const std::optional<CallSummaryRow>& call_row) {
  const ThreadMessage& message = entry.message;
  if (entry.control) {
    if (call_row) {
      return CallRowOf(*call_row, !facts.thread_is_group && !call_row->group, MessageClockLabel(message.timestamp),
                       message.transport);
    }
    // A feature's message: its own line, names included, else the message's text.
    const auto line = facts.control_line ? facts.control_line(message) : std::nullopt;
    if (auto row = NodeChatRowOf(message, facts.member_name, util::NowUnixMs())) {
      return *row; // a node's invite or pay line: worded here, from its data
    }
    return TranscriptSystemLine{line.value_or(StoredSystemText(message))};
  }

  const auto control_type = GroupMembershipCodec::ControlTypeFromMessage(message);
  if (control_type && *control_type == GroupMembershipControlType::GroupInvite) {
    auto invite = GroupMembershipCodec::DecodeInviteFromMessage(message);
    if (const auto resolution = GroupMembershipCodec::InviteResolutionFromMessage(message)) {
      // Answered: the card gives way to a small centred line (Kenneth 2026-11-04: the card spread over the whole
      // width after Accept / Decline), in the user's language; the stored text is the workflow's English.
      const std::string group = invite ? invite->group_title : std::string();
      if (!group.empty() && *resolution == InviteStatus::Accepted) {
        return TranscriptSystemLine{ViewText("chat.group_invite.joined", {{"group", group}})};
      }
      if (!group.empty() && *resolution == InviteStatus::Declined) {
        return TranscriptSystemLine{ViewText("chat.group_invite.declined", {{"group", group}})};
      }
      return TranscriptSystemLine{StoredSystemText(message)};
    }
    TranscriptActionCard card;
    card.message_id = message.id;
    card.title = invite && !invite->group_title.empty()
                     ? invite->group_title
                     : (invite || message.text.empty() ? ViewText("chat.group_invite.title") : message.text);
    // The stored text is English ("Group invitation: <title>") and the title is already the heading.
    // G022: a group made during a call says so (the people in it may not know the maker otherwise).
    card.body = !invite                       ? message.text
                : invite->MadeInLiveSession() ? ViewText("chat.group_invite.body_call")
                                              : ViewText("chat.group_invite.body");
    if (invite && invite->member_count > 0) {
      // G019 3 / 4: how many are in it (never who), and what joining shares.
      const std::string count = std::to_string(invite->member_count);
      card.status_line = ViewText("chat.group_invite.member_count", {{"count", count}}) + " " +
                         ViewText("chat.group_invite.shares_profile", {{"count", count}});
    }
    card.action_labels = ChatActionLabels(message.chat_actions);
    return card;
  }
  if (control_type && *control_type == GroupMembershipControlType::GroupOwnerUnreachable) {
    if (GroupMembershipCodec::IsOwnerUnreachableResolved(message)) {
      return TranscriptSystemLine{StoredSystemText(message)};
    }
    TranscriptActionCard card;
    card.message_id = message.id;
    card.title = ViewText("chat.group_owner_unreachable.title");
    card.body = ViewText("chat.group_owner_unreachable.body");
    card.action_labels = ChatActionLabels(message.chat_actions);
    return card;
  }
  if (control_type && *control_type == GroupMembershipControlType::GroupDissolved) {
    // G016: "{owner} dissolved this group" (the owner is the sender), "You dissolved…" on the owner's own device.
    if (message.sender_contact_id == kLocalSelfContactId) {
      return TranscriptSystemLine{ViewText("chat.group.dissolved_by_you")};
    }
    std::string name = facts.sender_label ? facts.sender_label(message.sender_contact_id) : std::string();
    return TranscriptSystemLine{name.empty() ? ViewText("chat.group.dissolved_line_unnamed")
                                             : ViewText("chat.group.dissolved_line", {{"name", name}})};
  }
  if (control_type) {
    if (auto lines = GroupChangesLostLines(message, facts.member_name); lines && !lines->empty()) {
      return TranscriptSystemLine{.text = lines->front(), .lines_below = {lines->begin() + 1, lines->end()}};
    }
    if (auto event = GroupEventText(message, facts.member_name, facts.local_account)) {
      return TranscriptSystemLine{*event};
    }
  }
  if (auto failure = ReceiveFailureLine(message)) {
    return TranscriptSystemLine{*failure};
  }
  if (auto blocked = CallBlockedLine(message)) {
    return TranscriptSystemLine{*blocked};
  }
  if (auto missed = MissedCallLineOf(message)) {
    return TranscriptSystemLine{missed->text};
  }
  if (PskRotateCodec::IsPskRotateMessage(message) && message.sender_contact_id != kLocalSelfContactId) {
    return TranscriptSystemLine{ViewText("chat.psk_rotate_notice")};
  }
  if (auto failure = SendFailureLine(message, facts)) {
    return TranscriptSystemLine{*failure};
  }
  if (StrangerHeldRowProbe(message)) {
    return TranscriptSystemLine{
        ViewText("chat.send.held_line")}; // B236: shown only while it holds the chat (InboxController)
  }
  return TranscriptSystemLine{StoredSystemText(message)};
}

TranscriptTxCard CryptoTxCardOf(const ThreadMessage& message) {
  auto fields = ChatPayloadCodec::DecodeCryptoTxJson(message.payload_json);
  TranscriptTxCard card;
  card.summary = message.text.empty() ? ViewText("chat.card.transaction_fallback") : message.text;
  if (fields) {
    card.has_fields = true;
    card.asset = fields->asset;
    card.amount = fields->amount;
    card.direction = fields->direction;
    if (!fields->status.empty()) {
      card.status_line = ViewText("chat.card.transaction_status", {{"status", fields->status}});
    }
  }
  return card;
}

ChatPictureSource PictureSourceOf(const TranscriptAttachmentView& view) {
  ChatPictureSource source;
  source.placeholder = view.picture_placeholder;
  source.local_path = view.local_path;
  source.width_px = view.image_width;
  source.height_px = view.image_height;
  return source;
}

/** A card's download state as its markup draws it (any state with no ring or button: the failed line with Retry). */
AttachmentFetch FetchOf(const AttachmentDownloadState state) {
  if (state == AttachmentDownloadState::Downloading) {
    return AttachmentFetch::Downloading;
  }
  if (state == AttachmentDownloadState::Pending) {
    return AttachmentFetch::Pending;
  }
  return AttachmentFetch::Failed;
}

/**
 * A contact card: never the account id is shown; it is read only to find the photo and the colour. A tap opens the
 * person's page (ChatController::OpenContactCard); a card that cannot be read has nothing to open.
 */
TranscriptContactCard ContactCardOf(const ThreadMessage& message, const TranscriptFacts& facts,
                                    const TimeMarks& marks) {
  auto fields = ChatPayloadCodec::DecodeContactCardJson(message.payload_json);
  std::string name =
      fields ? fields->display_name : (message.text.empty() ? ViewText("chat.card.contact_fallback") : message.text);
  // The account of a card that passes the same check a tap makes (facts.card_account, once per message): only the photo
  // and the colour are looked up by it. A card that is unreadable, unchecked or fails has none: no photo, the default
  // colour, so a forged card never borrows a real person's face.
  std::string account_id;
  if (fields) {
    account_id = facts.card_account ? facts.card_account(message.id, *fields) : std::string();
    if (name.empty()) {
      if (auto card = TryParseObject(fields->card_json)) {
        name = card->getString("nickname").value_or("");
      }
    }
  }
  if (name.empty()) {
    name = ViewText("chat.card.contact_fallback");
  }
  // The same seed as the contact list and the chat list (the person's account id), so one person keeps one colour.
  const AvatarGlyph glyph = MakeAvatarGlyph(
      name, facts.sender_stable_id && !account_id.empty() ? facts.sender_stable_id(account_id) : account_id);
  TranscriptContactCard card;
  card.message_id = message.id;
  card.name = name;
  card.photo = facts.sender_icon && !account_id.empty() ? facts.sender_icon(account_id) : std::string();
  card.letter = glyph.letter;
  card.tone = glyph.tone;
  card.tappable = static_cast<bool>(fields);
  card.time = TimeOf(message, marks);
  return card;
}

TranscriptBody AttachmentBody(const ThreadMessage& message, const TranscriptFacts& facts, const TimeMarks& marks,
                              const CardFileFaces& card_files) {
  auto fields = ChatPayloadCodec::DecodeAttachmentJson(message.payload_json);
  const std::string label = fields && !fields->filename.empty()
                                ? fields->filename
                                : (message.text.empty() ? ViewText("chat.card.attachment_fallback") : message.text);

  const TranscriptAttachmentView view =
      fields && facts.attachment ? facts.attachment(message) : TranscriptAttachmentView{};
  const AttachmentDownloadState state = view.state;
  const std::string& local_path = view.local_path;

  const bool ready = fields && state == AttachmentDownloadState::Ready;
  const bool inline_image = ready && IsAttachmentImageMime(fields->mime) &&
                            (!local_path.empty() || view.picture_placeholder) && view.inline_image_ok;
  const std::string size_text =
      fields && fields->byte_length > 0 ? FormatAttachmentByteSize(fields->byte_length) : std::string();
  // A voice message (audio/ogg named voice-<ms>.ogg, at most 1 MB declared) is a bubble; any other audio is a file row.
  // Only the declared values decide here: the file itself is not looked at until the person taps play.
  const VoiceBubbleView voice =
      ready && facts.voice_supported
          ? DecideVoiceBubble(fields->mime, fields->filename, fields->byte_length, facts.voice_max_seconds)
          : VoiceBubbleView{};
  if (voice.bubble) {
    VoiceBubbleFace face;
    face.ours = message.sender_contact_id == kLocalSelfContactId;
    const std::string name = facts.sender_label ? facts.sender_label(message.sender_contact_id) : std::string();
    const AvatarGlyph glyph = MakeAvatarGlyph(
        name, facts.sender_stable_id ? facts.sender_stable_id(message.sender_contact_id) : std::string());
    face.letter = glyph.letter;
    face.tone = glyph.tone;
    if (facts.sender_icon) {
      face.icon_path = facts.sender_icon(message.sender_contact_id);
    }
    face.clock = MessageClockLabel(message.timestamp);
    face.route_icon = RouteRml(TimeOf(message, marks));
    return TranscriptPrebuilt{VoiceBubbleRml(message.id, JsArgInAttribute(message.id), voice.duration_ms,
                                             facts.voice_state ? facts.voice_state(message.id) : VoiceBubbleState{},
                                             face)};
  }
  if (ready && facts.audio_files_play && IsAudioFileAttachment(fields->mime, fields->filename) &&
      (!local_path.empty() || view.on_demand)) {
    // A music card: the file's own title and artist when its tags name them (read on this device), else its name.
    AudioCardFace face;
    face.title = view.audio_title.empty() ? label : view.audio_title;
    face.subtitle = view.audio_artist.empty()
                        ? size_text
                        : (size_text.empty() ? view.audio_artist : view.audio_artist + " · " + size_text);
    face.cover_path = view.poster_path;
    face.duration_ms = view.audio_duration_ms;
    face.clock_rml = AttachmentClockRml(TimeOf(message, marks), "chat-attachment-clock");
    return TranscriptPrebuilt{
        AudioFileBubbleRml(message.id, JsArgInAttribute(message.id), face,
                           facts.voice_state ? facts.voice_state(message.id) : VoiceBubbleState{})};
  }
  if (inline_image) {
    return TranscriptPictureCard{.message_id = message.id,
                                 .hash_hex = AttachmentHashHex(fields->content_hash),
                                 .picture = PictureSourceOf(view),
                                 .time = TimeOf(message, marks)};
  }
  if (ready && IsAttachmentVideoMime(fields->mime)) {
    return TranscriptVideoCard{.message_id = message.id,
                               .poster_path = view.poster_path,
                               .width_px = view.image_width,
                               .height_px = view.image_height,
                               .label = label,
                               .size_text = size_text,
                               .time = TimeOf(message, marks)};
  }
  if (ready && card_files.face && IsCardFileName(fields->filename)) {
    // A card file the app has read: drawn as what it holds (a tap reads it again, AttachmentOpener::OpenCardFile).
    // A known person's colour and photo come by their Account ID, as a contact card's bubble (only for a checked card).
    const CardFilePerson person{.stable_id = facts.sender_stable_id, .photo = facts.sender_icon};
    if (std::optional<TranscriptCardFile> face = card_files.face(message.id, person)) {
      face->message_id = message.id;
      face->time = TimeOf(message, marks);
      return *std::move(face);
    }
  }
  if (ready && (!local_path.empty() || view.on_demand)) {
    // The whole card opens the file (DEV/PLAN-attachment-bubbles-multi-pick.md).
    return TranscriptFileCard{
        .message_id = message.id, .label = label, .size_text = size_text, .time = TimeOf(message, marks)};
  }
  TranscriptWaitingCard card;
  card.message_id = message.id;
  card.label = label;
  card.size_text = size_text;
  card.too_large = state == AttachmentDownloadState::TooLarge;
  card.fetch = FetchOf(state);
  card.download_key = view.download_key;
  card.download_percent = view.download_percent;
  // A picture or video has its percent under the disc, a file in the disc's middle.
  card.percent_in_disc = !fields || (!IsAttachmentImageMime(fields->mime) && !IsAttachmentVideoMime(fields->mime));
  if (state == AttachmentDownloadState::Failed) {
    // The file ask (pp-cpp-comms' facts, filled on a received file whose fetch failed).
    const FileAskNote ask = DecideFileAskNote(view.ask);
    card.failed_note_key = ask.note_key != nullptr ? ask.note_key : "";
    card.offer_ask = ask.offer_ask;
  }
  card.time = TimeOf(message, marks);
  return card;
}

/** A group text's mentions the roster allows now (G015); none in a direct chat, where they are plain text. */
std::vector<MentionRun> MentionRunsOf(const ThreadMessage& message, const std::optional<MentionRoster>& roster) {
  if (!roster || message.content_type != ChatContentType::Text || message.payload_json.empty()) {
    return {};
  }
  const std::string sender =
      message.sender_contact_id == kLocalSelfContactId ? roster->local_account : message.sender_contact_id;
  return EligibleMentionRuns(message.text, MentionTextLimit(message.text),
                             text_spans::FromPayloadJson(message.payload_json), *roster, sender);
}

/** A peer's text that mentions this account, `@everyone` included (only the owner's is eligible): its row is tinted. */
bool MentionsLocalAccount(const ThreadMessage& message, const std::vector<MentionRun>& runs,
                          const std::optional<MentionRoster>& roster) {
  if (!roster || message.sender_contact_id == kLocalSelfContactId) {
    return false;
  }
  return std::any_of(runs.begin(), runs.end(), [&roster](const MentionRun& run) {
    return run.kind == TextSpanKind::Everyone || run.account_id == roster->local_account;
  });
}

// A message's https links (tappable) and its eligible mentions (highlighted), as byte ranges in `text`. A link's click
// carries the message id and the link's index; the handler finds the URL again in the stored text (PlainTextLinks.h),
// so none sits in the markup. A mention's click carries its index among `mentions` (EligibleMentionRuns), so the handler
// finds the account again the same way. `text` must be the message text or a prefix of it, so the indexes agree. A
// mention that crosses a link is not highlighted (the link wins).
std::vector<TranscriptTextMark> TextMarksOf(const std::string& text, const std::vector<MentionRun>& mentions) {
  const std::vector<PlainTextLink> links = FindPlainTextLinks(text);
  std::vector<TranscriptTextMark> marks;
  for (size_t i = 0; i < links.size(); ++i) {
    marks.push_back({TranscriptTextMark::Kind::Link, links[i].begin, links[i].end, i, links[i].display});
  }
  for (size_t i = 0; i < mentions.size(); ++i) {
    const MentionRun& run = mentions[i];
    const bool crosses_link = std::any_of(links.begin(), links.end(), [&run](const PlainTextLink& link) {
      return run.begin < link.end && link.begin < run.end;
    });
    if (crosses_link || run.end > text.size()) {
      continue;
    }
    marks.push_back(
        {run.kind == TextSpanKind::Mention ? TranscriptTextMark::Kind::Mention : TranscriptTextMark::Kind::Everyone,
         run.begin, run.end, i, text.substr(run.begin, run.end - run.begin)});
  }
  return marks;
}

TranscriptTextBubble TextBubbleOf(const ThreadMessage& message, const std::optional<MentionRoster>& mentions,
                                  const TimeMarks& marks, bool& mentions_me) {
  TranscriptTextBubble bubble;
  bubble.message_id = message.id;
  bubble.ours = message.sender_contact_id == kLocalSelfContactId;
  bubble.shared_badge = IsSharedAnswer(message);
  // Message ids are generated locally or validated on receive; still keep the click argument to id characters.
  for (const char ch : message.id) {
    if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_') {
      bubble.id_arg.push_back(ch);
    }
  }
  // Mentions mark the reply's own words only (MentionTextLimit), so their byte offsets hold with or without a quote.
  const std::vector<MentionRun> mention_runs = MentionRunsOf(message, mentions);
  mentions_me = MentionsLocalAccount(message, mention_runs, mentions);
  if (auto parts = SplitQuoteReply(message.text)) {
    bubble.quote = std::move(parts->quote);
    bubble.text = std::move(parts->reply);
  } else {
    bubble.text = message.text;
  }
  bubble.marks = TextMarksOf(bubble.text, mention_runs);
  // An edited message says so before its time (DEV/PLAN-message-edit.md).
  bubble.clock = EditedTimeLabel(message, MessageClockLabel(message.timestamp));
  bubble.time = TimeOf(message, marks);
  bubble.action_labels = ChatActionLabels(message.chat_actions);
  return bubble;
}

// `mentions_me`: set when the text mentions this account (the row is then tinted).
TranscriptBody MessageBody(const TranscriptRow& entry, const TranscriptFacts& facts,
                           const std::optional<CallSummaryRow>& call_row, const std::optional<MentionRoster>& mentions,
                           const TimeMarks& marks, const TextFolding& folding, const CardFileFaces& card_files,
                           bool& mentions_me) {
  const ThreadMessage& message = entry.message;
  if (message.content_rml) {
    std::string rml = *message.content_rml;
    if (rml.find("__ENTRY__") != std::string::npos) {
      rml = InjectEntryPlaceholders(rml, JsArgInAttribute(message.id));
    }
    const bool has_snapshot = message.working_set_json && !message.working_set_json->empty() &&
                              !WorkingSetCandidatesFromJson(*message.working_set_json).empty();
    if (ContentRmlHasActiveWorkingSetChip(rml) && !has_snapshot) {
      rml = MarkWorkingSetChipsUnavailable(rml);
    }
    return TranscriptPrebuilt{std::move(rml)};
  }
  switch (message.content_type) {
    case ChatContentType::System:
      return SystemBody(entry, facts, call_row);
    case ChatContentType::Deleted:
      return TranscriptDeleted{.ours = message.sender_contact_id == kLocalSelfContactId};
    case ChatContentType::ContactCard:
      return ContactCardOf(message, facts, marks);
    case ChatContentType::CryptoTx:
      return CryptoTxCardOf(message);
    case ChatContentType::Attachment:
      return AttachmentBody(message, facts, marks, card_files);
    case ChatContentType::Unsupported:
      return TranscriptUnsupported{};
    default:
      break;
  }
  TranscriptTextBubble bubble = TextBubbleOf(message, mentions, marks, mentions_me);
  bubble.folds = folding.on;
  bubble.expanded = folding.on && folding.expanded && folding.expanded(message.id);
  return bubble;
}

std::vector<TranscriptReactionChip> ChipsOf(const std::vector<TranscriptReaction>& reactions) {
  std::vector<TranscriptReactionChip> chips;
  chips.reserve(reactions.size());
  for (const TranscriptReaction& reaction : reactions) {
    chips.push_back({reaction.emoji, reaction.count, reaction.mine});
  }
  return chips;
}

TranscriptSendMark SendMarkOf(const SendMark mark) {
  switch (mark) {
    case SendMark::Queued:
      return TranscriptSendMark::Queued;
    case SendMark::Failed:
      return TranscriptSendMark::Failed;
    case SendMark::None:
      break;
  }
  return TranscriptSendMark::None;
}

MessageDisplayRow OrphanAnnotationRow(const TranscriptRow& entry, const TranscriptFacts& facts) {
  const ThreadMessage& annotation = entry.message;
  MessageDisplayRow row;
  row.message_id = annotation.id.c_str();
  row.display_order = annotation.display_order;
  row.sender_label = facts.sender_label ? facts.sender_label(annotation.sender_contact_id).c_str() : "";
  row.content_rml = OrphanAnnotationRml(annotation.text.empty() ? "?" : annotation.text).c_str();
  row.row_class = "message-row-annotation-orphan";
  row.has_content = true;
  return row;
}

PendingUploadCard CardOf(const PendingUpload& upload) {
  PendingUploadCard card;
  card.state = upload.state == PendingUploadState::Failed       ? PendingUploadCard::State::Failed
               : upload.state == PendingUploadState::Cancelling ? PendingUploadCard::State::Cancelling
                                                                : PendingUploadCard::State::Uploading;
  switch (upload.kind) {
    case PendingUploadKind::Picture:
      card.kind = PendingUploadCard::Kind::Picture;
      break;
    case PendingUploadKind::Video:
      card.kind = PendingUploadCard::Kind::Video;
      break;
    case PendingUploadKind::File:
      card.kind = PendingUploadCard::Kind::File;
      break;
    case PendingUploadKind::Voice:
      card.kind = PendingUploadCard::Kind::Voice;
      break;
  }
  card.row_id = upload.row_id;
  card.title = upload.title;
  card.size_text = upload.size_text;
  card.thumb_path = upload.thumb_path;
  card.width_px = upload.pixels.width;
  card.height_px = upload.pixels.height;
  card.size_known = upload.size_known;
  card.percent = upload.percent;
  return card;
}

} // namespace

std::optional<TranscriptTextBubble> TextBubbleFor(const ThreadMessage& message,
                                                  const std::optional<MentionRoster>& mentions) {
  TranscriptRow entry;
  entry.message = message;
  bool mentions_me = false;
  TranscriptBody body = MessageBody(entry, TranscriptFacts{}, std::nullopt, mentions, TimeMarks{}, TextFolding{},
                                    CardFileFaces{}, mentions_me);
  if (auto* bubble = std::get_if<TranscriptTextBubble>(&body)) {
    return std::move(*bubble);
  }
  return std::nullopt;
}

std::string EditedTimeLabel(const ThreadMessage& message, const std::string& time_label) {
  if (message.content_type != ChatContentType::Text || !EditMarkOf(message)) {
    return time_label;
  }
  const std::string edited = ViewText("chat.message.edited");
  return time_label.empty() ? edited : edited + " " + time_label;
}

std::string PictureBubbleClipRml(const std::string& message_id, const std::string& hash_hex,
                                 const TranscriptAttachmentView& view) {
  return ChatPictureClipRml(message_id, hash_hex, PictureSourceOf(view));
}

ReadyPreviews ApplyReadyPreviews(
    std::vector<MessageDisplayRow>& rows, const std::vector<std::string>& ready,
    const std::unordered_set<std::string>& failed,
    const std::function<std::optional<TranscriptAttachmentView>(const std::string& message_id)>& view_of) {
  ReadyPreviews out;
  for (MessageDisplayRow& row : rows) {
    for (const std::string& hex : ready) {
      if (!RowShowsPicturePlaceholder(row, hex)) {
        continue;
      }
      if (failed.contains(hex)) {
        out.redraw_all = true; // its card becomes a file card
        continue;
      }
      const std::string message_id = row.message_id.c_str();
      const std::optional<TranscriptAttachmentView> view = view_of(message_id);
      if (!view) {
        out.redraw_all = true;
        continue;
      }
      if (view->picture_placeholder) {
        continue; // gone again meanwhile (a lock): asked again, it comes later
      }
      if (view->local_path.empty() || !view->inline_image_ok) {
        out.redraw_all = true;
        continue;
      }
      // Only this picture's clip: the row's element and the other rows stay as they are (data-rml resets this row's
      // content only, as its RML is the only one that changed).
      std::string rml = row.content_rml.c_str();
      if (ReplacePictureClip(rml, message_id, PictureBubbleClipRml(message_id, hex, *view))) {
        row.content_rml = rml.c_str();
        out.changed = true;
      }
    }
  }
  return out;
}

std::optional<AttachmentFetch> NotReadyCardFetch(const AttachmentDownloadState state) {
  if (state == AttachmentDownloadState::Downloading || state == AttachmentDownloadState::Pending ||
      state == AttachmentDownloadState::Failed) {
    return FetchOf(state);
  }
  return std::nullopt;
}

std::string PendingPictureRml(const PendingUpload& upload) {
  return PendingPictureCardRml(CardOf(upload));
}

std::string PendingFileRml(const PendingUpload& upload) {
  return PendingFileCardRml(CardOf(upload));
}

std::string PendingVoiceRml(const PendingUpload& upload, const TranscriptFacts& facts, const int64_t timestamp_ms) {
  VoiceBubbleFace face;
  face.ours = true;
  const std::string name = facts.sender_label ? facts.sender_label(kLocalSelfContactId) : std::string();
  const AvatarGlyph glyph =
      MakeAvatarGlyph(name, facts.sender_stable_id ? facts.sender_stable_id(kLocalSelfContactId) : std::string());
  face.letter = glyph.letter;
  face.tone = glyph.tone;
  if (facts.sender_icon) {
    face.icon_path = facts.sender_icon(kLocalSelfContactId);
  }
  face.clock = MessageClockLabel(timestamp_ms);
  const int64_t duration_ms = ParseVoiceFileName(upload.title).value_or(0);
  return VoiceBubbleRml(upload.row_id, JsArgInAttribute(upload.row_id), duration_ms, VoiceBubbleState{}, face,
                        PendingVoiceOverlayRml(CardOf(upload)));
}

std::string PendingUploadRml(const PendingUpload& upload, const TranscriptFacts& facts, const int64_t timestamp_ms) {
  return upload.kind == PendingUploadKind::Voice ? PendingVoiceRml(upload, facts, timestamp_ms)
                                                 : PendingUploadRml(upload);
}

std::string PendingUploadRml(const PendingUpload& upload) {
  if (upload.kind == PendingUploadKind::Voice) {
    return PendingVoiceRml(upload, TranscriptFacts{}, 0);
  }
  return upload.kind == PendingUploadKind::File ? PendingFileRml(upload) : PendingPictureRml(upload);
}

std::vector<MessageDisplayRow> RenderTranscript(const std::vector<TranscriptRow>& entries,
                                                const TranscriptFacts& facts_in,
                                                const std::optional<MentionRoster>& mentions,
                                                const ViaNodeLabel& via_node, const TextFolding& folding,
                                                const CardFileFaces& card_files) {
  // A name is looked up (cards, contacts: SQLite) once per account in this build, however many lines name it.
  TranscriptFacts facts = facts_in;
  if (facts_in.member_name) {
    auto names = std::make_shared<std::unordered_map<std::string, std::string>>();
    facts.member_name = [lookup = facts_in.member_name, names](const std::string& account_id) {
      auto it = names->find(account_id);
      if (it == names->end()) {
        it = names->emplace(account_id, lookup(account_id)).first;
      }
      return it->second;
    };
  }
  std::vector<MessageDisplayRow> rows;
  rows.reserve(entries.size());
  // Phone layout: date strips and runs. A run is consecutive plain messages from one sender, each within
  // kRunGapMs of the one before and on the same day; a system / call row or a day change ends it.
  constexpr int64_t kRunGapMs = 5 * 60 * 1000;
  const bool group_thread = mentions.has_value();
  const int64_t now_ms = util::NowUnixMs();
  int64_t prev_ms = 0;
  std::string run_sender;       // empty: no run open
  std::vector<bool> plain_rows; // parallel to `rows`: a plain message (the only kind that has runs)
  int64_t run_start_ms = 0;     // time of the previous message of the open run
  // #210: each message's send mark, asked once. A 1:1 "did not go out" line goes when its message shows the red mark
  // (the mark tells it, and a tap reads the line's reason); otherwise — a reaction, a deleted or local row, a clock,
  // no mark port — the line is the only sign and stays.
  std::unordered_map<std::string, SendMark> marks;
  if (facts.send_mark) {
    for (const TranscriptRow& entry : entries) {
      if (!entry.orphan_annotation && !entry.control) {
        marks[entry.message.id] = facts.send_mark(entry.message);
      }
    }
  }
  const std::string failure_prefix = SendFailureRowId("", "");
  const std::unordered_set<std::string> summarized = SummarizedCallIds(entries);
  for (const TranscriptRow& entry : entries) {
    if (!summarized.empty()) {
      // The caller's own summary of this call is in the chat: it says it, the local missed line does not say it twice.
      if (const auto missed = MissedCallLineOf(entry.message); missed && summarized.contains(missed->call_id)) {
        continue;
      }
    }
    if (const auto reason = SendFailureRowReason(entry.message);
        reason && *reason != kGroupMembersMissedWire && entry.message.id.rfind(failure_prefix, 0) == 0) {
      const auto marked = marks.find(entry.message.id.substr(failure_prefix.size()));
      if (marked != marks.end() && marked->second == SendMark::Failed) {
        continue;
      }
    }
    if (entry.orphan_annotation) {
      rows.push_back(OrphanAnnotationRow(entry, facts));
      plain_rows.push_back(false);
      continue;
    }
    const ThreadMessage& message = entry.message;
    // A call summary: decoded once, its side is the starter's (a group's is written locally).
    const std::optional<CallSummaryRow> call_row =
        entry.control ? calls_binding::CallSummaryRowOf(message) : std::nullopt;
    bool mentions_me = false;
    const auto row_mark = marks.find(entry.message.id);
    TimeMarks time_marks;
    time_marks.send = row_mark != marks.end() ? row_mark->second : SendMark::None;
    if (via_node && !entry.control) {
      time_marks.via_node = via_node(message);
    }
    std::string content =
        TranscriptBodyRml(MessageBody(entry, facts, call_row, mentions, time_marks, folding, card_files, mentions_me));
    if (content.empty()) {
      continue;
    }
    const size_t reaction_lines = DressTranscriptRow(content, TranscriptRowDress{.message_id = message.id,
                                                                                 .asked_question = entry.asked_question,
                                                                                 .reactions = ChipsOf(entry.reactions),
                                                                                 .badges = entry.annotation_badges});
    MessageDisplayRow row;
    row.message_id = message.id.c_str();
    row.display_order = message.display_order;
    row.ai_image_json = message.ai_image_json.value_or(std::string());
    // A feature's control lines already include names; no sender chip above the system line.
    row.sender_label =
        entry.control || !facts.sender_label ? "" : facts.sender_label(message.sender_contact_id).c_str();
    row.content_rml = content.c_str();
    row.row_class = call_row ? (call_row->ours ? "message-row-user" : "message-row-peer")
                             : RowClass(message.sender_contact_id).c_str();
    row.mentions_me = mentions_me;
    row.has_reactions = !entry.reactions.empty();
    row.reaction_lines = static_cast<int>(reaction_lines);
    row.forwardable = CanForwardMessage(message); // choosing messages to forward reads this, not the store
    if (!entry.control) {
      row.time_label = EditedTimeLabel(message, MessageTimeLabel(message.timestamp, now_ms)).c_str();
    }
    const bool new_day = message.timestamp > 0 && !SameLocalDay(prev_ms, message.timestamp);
    if (new_day) {
      row.date_label = MessageDateLabel(message.timestamp, now_ms).c_str();
    }
    if (message.timestamp > 0) {
      prev_ms = message.timestamp;
    }
    const bool plain = !entry.control && message.content_type != ChatContentType::System;
    row.has_actions = plain && !call_row && !TranscriptBodyIsDeleted(content);
    row.can_edit = row.has_actions && facts.can_edit && facts.can_edit(message.id);
    if (row.has_actions && facts.bar_offer) {
      const TranscriptFacts::MessageBarOffer offer = facts.bar_offer(message.id);
      row.bar_react = offer.react;
      row.bar_reply = offer.reply;
    }
    // Forward is the row's own answer (built from its message): no store read per row per render.
    row.bar_forward = row.has_actions && row.forwardable;
    const bool continues_run = plain && !new_day && run_sender == message.sender_contact_id &&
                               message.timestamp - run_start_ms <= kRunGapMs && message.timestamp >= run_start_ms;
    row.run_start = !continues_run;
    run_sender = plain ? message.sender_contact_id : std::string();
    run_start_ms = message.timestamp;
    if (group_thread && plain && message.sender_contact_id != kLocalSelfContactId &&
        message.sender_contact_id != kAiAssistantContactId && facts.sender_label) {
      // Every received row keeps the avatar column; the avatar sits beside the last bubble of a run (set below),
      // the name inside the first.
      row.group_column = true;
      const std::string name = facts.sender_label(message.sender_contact_id);
      // Same seed as the Contacts list, the chat list and the call page (the person's id), so one person has one colour.
      const AvatarGlyph glyph = MakeAvatarGlyph(
          name, facts.sender_stable_id ? facts.sender_stable_id(message.sender_contact_id) : std::string());
      row.group_name_tone = glyph.tone;
      row.group_avatar_letter = glyph.letter.c_str();
      if (facts.sender_icon) {
        const std::string icon_path = facts.sender_icon(message.sender_contact_id);
        row.group_has_icon = !icon_path.empty();
        row.group_avatar_src = icon_path.c_str();
      }
      if (row.run_start) {
        row.group_name = name.c_str();
        // The name goes at the top of the bubble (a tap opens the member's page, ChatController::OpenGroupSender);
        // rows without a bubble (cards, calls) keep it as a line above.
        if (AddGroupSenderName(content, message.id, name, glyph.tone)) {
          row.content_rml = content.c_str();
          row.group_name_in_bubble = true;
        }
      }
    }
    if (const auto found = marks.find(message.id); found != marks.end() && found->second != SendMark::None) {
      row.send_mark = found->second == SendMark::Queued ? 1 : 2;
      std::string marked = row.content_rml.c_str();
      AddSendMark(marked, SendMarkOf(found->second), message.id);
      row.content_rml = marked.c_str();
    }
    row.has_content = true;
    rows.push_back(std::move(row));
    plain_rows.push_back(plain);
  }
  // The last bubble of a run carries the tail (and, in groups, the avatar).
  for (size_t i = 0; i < rows.size(); ++i) {
    if (!plain_rows[i] || (i + 1 < rows.size() && !rows[i + 1].run_start)) {
      continue;
    }
    MessageDisplayRow& row = rows[i];
    row.run_end = true;
    row.group_avatar = row.group_column;
    std::string content = row.content_rml.c_str();
    if (AddBubbleTail(content, std::string(row.row_class.c_str()) == "message-row-user")) {
      row.content_rml = content.c_str();
    }
  }
  return rows;
}

} // namespace pp::dude::present
