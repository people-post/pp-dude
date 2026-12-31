#include "present/settings/NodeRelays.h"

#include "present/settings/MyRelays.h"
#include "i18n/LocalizationService.h"
#include "core/net/NodeClaimCode.h"
#include "core/net/RelayLink.h"

#include <algorithm>
#include <map>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** An account as the page names it: its name, else its Account ID short. */
std::string Who(const std::string& name, const std::string& account_id) {
  return name.empty() ? account_id.substr(0, 8) : name;
}

} // namespace

NodeRelayFacts NodeRelayFactsFor(const NodeRelayStatus& status, const std::vector<IssuedInvite>& issued,
                                 const std::function<std::string(const std::string& account_id)>& name_of) {
  NodeRelayFacts facts{.relay_id = status.relay_id,
                       .ours = status.ours,
                       .owner_confirmed = status.ours && status.owner_confirmed,
                       .registration = status.registration};
  if (!status.ours && !status.owner.empty()) {
    facts.owner_name = Who(name_of ? name_of(status.owner) : std::string(), status.owner);
    facts.owner_account_id = status.owner;
  }
  if (status.polled) {
    facts.reach = status.reachable ? NodeRelayFacts::Reach::Ok : NodeRelayFacts::Reach::Failed;
  }
  for (const IssuedInvite& invite : issued) {
    facts.invitees.push_back(NodeRelayInviteeFacts{
        .account_id = invite.invitee_account_id,
        .name = name_of ? name_of(invite.invitee_account_id) : std::string(),
        .expires_at_ms = invite.expires_at,
        .joined = invite.joined,
    });
  }
  return facts;
}

std::string NodeRelayFailureText(const Error& error) {
  // The engine's codes for these (pp-cpp-comms v0.33.0), and the plain messages a pin before it gives instead.
  static const std::map<std::string, std::string> kMessages = {
      {"relay_list_closed", "settings.node_relays.error.not_ready"},
      {"relay_link_unreadable", "settings.node_relays.error.link_unreadable"},
      {"relay_list_newer_app", "settings.node_relays.error.newer_list"},
      // A node whose certificate names this account, met other than by Add a node… (a Join on an invite to it).
      {"relay_owner_word_needed", "settings.node_relays.error.owner_word_needed"},
      {"Messaging is not ready", "settings.node_relays.error.not_ready"},
      {"a node relay names its relay id and PeerId", "settings.node_relays.error.link_unreadable"},
      {"our_node_relays.json is a newer app's: not changed", "settings.node_relays.error.newer_list"},
  };
  if (const auto message = kMessages.find(error.message); message != kMessages.end()) {
    return Tr(message->second);
  }
  const std::string worded = MyRelaysFailureText(error);
  return worded == error.message ? Tr("settings.node_relays.error.other") : worded;
}

RelayAddKind RelayAddKindOf(const std::string& text) {
  const size_t link = text.find(kRelayLinkPrefix);
  const size_t claim = text.find(kNodeClaimPrefix);
  if (claim != std::string::npos && (link == std::string::npos || claim < link)) {
    return RelayAddKind::kNodeClaim;
  }
  return link != std::string::npos ? RelayAddKind::kNodeLink : RelayAddKind::kHttps;
}

} // namespace pp::dude::present
