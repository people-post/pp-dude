#include "present/chat/NodeChatCards.h"

#include "delivery/types/NodeRelayLines.h"
#include "present/chat/ChatActionLabel.h"
#include "present/RelayWords.h"
#include "view/ViewSystem.h"

#include <charconv>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;

using delivery::NodeInviteLineState;
using delivery::NodePayCardState;
using delivery::NodeRelayLine;
using delivery::NodeRelayLineKind;

/** An invite's words: `name` is the other account's (the invitee on our own invite, else the owner). */
std::string InviteWords(const NodeRelayLine& line, const std::string& name) {
  const ViewTextArgs who = {{"name", name}};
  if (!line.to_us) { // ours: the owner's line never reads NotNow
    return ViewText(line.invite_state == NodeInviteLineState::Joined  ? "node_invite.sent_joined"
                    : line.invite_state == NodeInviteLineState::Ended ? "node_invite.sent_ended"
                                                                      : "node_invite.sent",
                    who);
  }
  switch (line.invite_state) {
    case NodeInviteLineState::Joined:
      return ViewText("node_invite.joined", who);
    case NodeInviteLineState::NotNow:
      return ViewText("node_invite.not_now", who);
    case NodeInviteLineState::Ended:
      return ViewText("node_invite.ended", who);
    case NodeInviteLineState::Waiting:
      break;
  }
  return ViewText("node_invite.received", who);
}

/** A payment card's words: the amount in the app's units, the owner's node, its state. */
std::string PayCardWords(const NodeRelayLine& line, const std::string& name) {
  uint64_t amount = 0;
  std::from_chars(line.amount.data(), line.amount.data() + line.amount.size(), amount);
  const ViewTextArgs args = {{"name", name}, {"amount", RelayCreditsText(amount)}};
  switch (line.card_state) {
    case NodePayCardState::Seen:
      return ViewText("node_pay.card.seen", args);
    case NodePayCardState::Credited:
      return ViewText("node_pay.card.credited", args);
    case NodePayCardState::Expired:
      return ViewText("node_pay.card.expired", args);
    case NodePayCardState::Pending:
      break;
  }
  return ViewText("node_pay.card.pending", args);
}

std::string WordsOf(const NodeRelayLine& line, const std::string& name, const int64_t now_ms) {
  switch (line.kind) {
    case NodeRelayLineKind::Invite:
      return InviteWords(line, name);
    case NodeRelayLineKind::PayCard:
      return PayCardWords(line, name);
    case NodeRelayLineKind::PaySeen:
      return ViewText("node_pay.seen", {{"until", NodeRelayDay(line.until)}});
    case NodeRelayLineKind::PayEnding:
      return PaidTimeEndsText(line.until, now_ms);
    case NodeRelayLineKind::NodeStops:
      return ViewText("node_pay.node_stops", {{"name", name}, {"on", NodeRelayDay(line.ends_at)}});
  }
  return {};
}

} // namespace

std::optional<view::TranscriptBody> NodeChatRowOf(const ThreadMessage& message,
                                                  const std::function<std::string(const std::string&)>& name_of,
                                                  const int64_t now_ms) {
  const std::optional<NodeRelayLine> line = delivery::ReadNodeRelayLine(message);
  if (!line) {
    return std::nullopt;
  }
  const bool invite = line->kind == NodeRelayLineKind::Invite;
  const std::string& account = invite && !line->to_us ? line->invitee : line->owner;
  std::string name = name_of && !account.empty() ? name_of(account) : std::string();
  if (name.empty()) {
    name = account.substr(0, 8);
  }
  const std::string words = WordsOf(*line, name, now_ms);
  if (message.chat_actions.empty()) {
    return view::TranscriptBody{view::TranscriptSystemLine{words}}; // answered, ended, or nothing to do: its line
  }
  view::TranscriptActionCard card;
  card.message_id = message.id;
  card.glyph = invite ? view::CardGlyph::Node : view::CardGlyph::Pay;
  card.ours = invite && !line->to_us;
  card.title = ViewText(invite ? "chat.node_invite.title" : "chat.node_pay.title");
  card.body = words;
  card.tone = view::StatusTone::Attention;
  card.action_labels = ChatActionLabels(message.chat_actions);
  return view::TranscriptBody{std::move(card)};
}

std::string PaidTimeEndsText(const int64_t until_ms, const int64_t now_ms) {
  if (until_ms <= now_ms) {
    return ViewText("chat.node_pay.ended");
  }
  const int64_t days = (until_ms - now_ms + kDayMs - 1) / kDayMs;
  return days == 1 ? ViewText("chat.node_pay.ends_in.one")
                   : ViewText("chat.node_pay.ends_in", {{"count", std::to_string(days)}});
}

} // namespace pp::dude::present
