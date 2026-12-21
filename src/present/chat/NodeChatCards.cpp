#include "present/chat/NodeChatCards.h"

#include "delivery/types/MessageKinds.h"
#include "present/chat/ChatActionLabel.h"
#include "view/ViewSystem.h"

#include <string_view>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

// The rows' control types (pp-cpp-comms docs/contracts/NODE_INVITE.md): the invite, and the invitee's Local pay lines
// that carry Pay… (the payment card, the paid time ending).
constexpr std::string_view kInvite = "node_invite";
constexpr std::string_view kPayCard = "relay_pay_card";
constexpr std::string_view kPayEnding = "relay_pay_ending";

} // namespace

std::optional<view::TranscriptActionCard> NodeChatCardOf(const ThreadMessage& message, const std::string& words) {
  if (message.chat_actions.empty()) {
    return std::nullopt; // answered or ended: its line
  }
  const std::string type = delivery::ControlTypeOf(message);
  const bool pay = type == kPayCard || type == kPayEnding;
  if (!pay && type != kInvite) {
    return std::nullopt;
  }
  view::TranscriptActionCard card;
  card.message_id = message.id;
  card.glyph = pay ? view::CardGlyph::Pay : view::CardGlyph::Node;
  card.title = ViewText(pay ? "chat.node_pay.title" : "chat.node_invite.title");
  card.body = words;
  card.tone = view::StatusTone::Attention;
  card.action_labels = ChatActionLabels(message.chat_actions);
  return card;
}

} // namespace pp::dude::present
