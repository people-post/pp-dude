#include "present/ViaNode.h"

#include "i18n/LocalizationService.h"
#include "messaging/hub/ConversationsFacade.h" // IsNodeRelayKey

#include <algorithm>
#include "present/types/Names.h"

namespace pp::dude::present {

bool CarriedByNodeRelay(const std::vector<std::string>& relays) {
  return std::any_of(relays.begin(), relays.end(), [](const std::string& key) { return IsNodeRelayKey(key); });
}

ViaNode ViaNodeOf(const std::vector<std::string>& relays, const std::vector<ListedNodeRelay>& nodes) {
  ViaNode via;
  for (const std::string& key : relays) {
    if (!IsNodeRelayKey(key)) {
      continue;
    }
    const auto node =
        std::find_if(nodes.begin(), nodes.end(), [&key](const ListedNodeRelay& node) { return node.key == key; });
    if (node == nodes.end()) {
      if (via.kind == ViaNode::Kind::None) {
        via.kind = ViaNode::Kind::Unknown;
      }
    } else if (node->ours) {
      return ViaNode{ViaNode::Kind::Ours, {}};
    } else if (via.kind != ViaNode::Kind::Others) {
      via = ViaNode{ViaNode::Kind::Others, node->owner};
    }
  }
  return via;
}

std::string ViaNodeText(const ViaNode& via, const std::function<std::string(const std::string& account_id)>& name_of) {
  switch (via.kind) {
    case ViaNode::Kind::None:
      return {};
    case ViaNode::Kind::Ours:
      return Tr("chat.message.via_your_node");
    case ViaNode::Kind::Others: {
      const std::string name = name_of && !via.owner.empty() ? name_of(via.owner) : std::string();
      if (!name.empty()) {
        return Tr("chat.message.via_their_node", {{"name", name}});
      }
      break;
    }
    case ViaNode::Kind::Unknown:
      break;
  }
  return Tr("chat.message.via_a_node");
}

} // namespace pp::dude::present
