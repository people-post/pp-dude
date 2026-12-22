#include "present/chat/ChatActionLabel.h"

#include "common/ValueJson.h"
#include "delivery/types/NodeRelayLines.h"
#include "view/ViewSystem.h"

#include <array>
#include <string_view>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr std::array<std::pair<std::string_view, std::string_view>, 9> kLabelKeys{{
    {"accept_group_invite", "chat.group_action.accept"},
    {"decline_group_invite", "chat.group_action.decline"},
    {"block_group_inviter", "chat.group_action.block"},
    {"fork_group", "chat.group_action.fork"},
    {"message_group_owner", "chat.group_action.message_owner"},
    {"dismiss_owner_advisory", "chat.group_action.dismiss"},
    // A node invite's and a node payment's (pp-cpp-comms' NodeRelayLines): they carry no words; these are theirs.
    {delivery::node_relay_line::kJoinActionType, "node_invite.action.join"},
    {delivery::node_relay_line::kNotNowActionType, "node_invite.action.not_now"},
    {delivery::node_relay_line::kPayActionType, "node_pay.action.pay"},
}};

} // namespace

std::optional<std::string> ChatActionLabelKey(const TranscriptChatAction& action) {
  if (!action.payload) {
    return std::nullopt;
  }
  const auto payload = TryParseObject(*action.payload);
  if (!payload) {
    return std::nullopt;
  }
  const auto type = payload->getString("type");
  if (!type) {
    return std::nullopt;
  }
  for (const auto& [wire, key] : kLabelKeys) {
    if (*type == wire) {
      return std::string(key);
    }
  }
  return std::nullopt;
}

std::string ChatActionLabel(const TranscriptChatAction& action) {
  if (const auto key = ChatActionLabelKey(action)) {
    return ViewText(*key);
  }
  return action.label;
}

std::vector<std::string> ChatActionLabels(const std::vector<TranscriptChatAction>& actions) {
  std::vector<std::string> labels;
  labels.reserve(actions.size());
  for (const TranscriptChatAction& action : actions) {
    labels.push_back(ChatActionLabel(action));
  }
  return labels;
}

} // namespace pp::dude::present
