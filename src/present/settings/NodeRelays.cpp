#include "present/settings/NodeRelays.h"

#include "present/settings/MyRelays.h"
#include "i18n/LocalizationService.h"
#include "core/base/Iso8601.h"
#include "core/net/NodeClaimCode.h"
#include "core/net/RelayLink.h"

#include <algorithm>
#include <map>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** The card's amp_relays bound (kMaxOurNodeRelays, pp-specs CARD_ENTRIES.md). */
constexpr size_t kMaxNodeRelays = 4;

/** An account as the page names it: its name, else its Account ID short. */
std::string Who(const std::string& name, const std::string& account_id) {
  return name.empty() ? account_id.substr(0, 8) : name;
}

NodeRelayInviteeView InviteeView(const NodeRelayInviteeFacts& facts, const bool editable, const size_t ours) {
  const std::string who = Who(facts.name, facts.account_id);
  return NodeRelayInviteeView{.account_id = facts.account_id,
                              // RevokeRelayInvites ends every invite of ours to them, on each node of ours.
                              .revoke_question = Tr(ours > 1 ? "settings.node_relays.revoke_confirm_message.all_nodes"
                                                             : "settings.node_relays.revoke_confirm_message",
                                                    {{"name", who}}),
                              .text = facts.confirmed ? Tr("settings.node_relays.invitee.until",
                                                           {{"name", who}, {"date", NodeRelayDay(facts.expires_at_ms)}})
                                                      : Tr("settings.node_relays.invitee.waiting", {{"name", who}}),
                              .can_revoke = editable};
}

} // namespace

std::string NodeRelayDay(const int64_t unix_ms) {
  return FormatIso8601UnixMs(unix_ms).substr(0, 10);
}

NodeRelaysView NodeRelaysViewFor(const std::vector<NodeRelayFacts>& relays, const bool delivery_all,
                                 const bool editable) {
  NodeRelaysView view;
  view.editable = editable;
  view.can_add = editable && relays.size() < kMaxNodeRelays;
  view.delivery_all = delivery_all;
  view.can_change_delivery = editable;
  const auto ours = static_cast<size_t>(
      std::count_if(relays.begin(), relays.end(), [](const NodeRelayFacts& facts) { return facts.ours; }));
  for (const NodeRelayFacts& facts : relays) {
    const std::string short_id = facts.relay_id.ToString().substr(6, 8); // past "relay:"
    NodeRelayRowView row{.relay_id = facts.relay_id.ToString(),
                         .label = facts.ours ? Tr("settings.node_relays.label.ours", {{"id", short_id}})
                                             : Tr("settings.node_relays.label.friends",
                                                  {{"name", facts.owner_name.empty() ? short_id : facts.owner_name}}),
                         .ours = facts.ours,
                         .can_remove = editable,
                         .can_invite = editable && facts.ours,
                         .can_price = editable && facts.ours,
                         .can_pay = !facts.ours};
    RelayStateText state = MyRelayStateFor(facts.registration, false);
    if (facts.registration.state == RelayRegistrationRecord::State::NotRegistered) {
      state = {Tr("settings.relays.state.registering"), "pending"}; // no preferred relay to wait for here
    }
    row.state = std::move(state.text);
    row.state_kind = std::move(state.kind);
    if (facts.reach == NodeRelayFacts::Reach::Ok) {
      row.reach = Tr("settings.relays.reach.ok");
    } else if (facts.reach == NodeRelayFacts::Reach::Failed) {
      row.reach = Tr("settings.relays.reach.failed");
      row.reach_failed = true;
    }
    if (facts.ours) {
      for (const NodeRelayInviteeFacts& invitee : facts.invitees) {
        row.invitees.push_back(InviteeView(invitee, editable, ours));
      }
    }
    view.relays.push_back(std::move(row));
  }
  return view;
}

std::vector<PendingRelayInviteView> PendingRelayInvitesViewFor(const std::vector<PendingRelayInviteFacts>& invites) {
  std::vector<PendingRelayInviteView> views;
  views.reserve(invites.size());
  for (const PendingRelayInviteFacts& invite : invites) {
    views.push_back(PendingRelayInviteView{
        .relay_id = invite.relay_id.ToString(),
        .from_account_id = invite.from_account_id,
        .text = Tr("settings.node_relays.pending.text", {{"name", Who(invite.from_name, invite.from_account_id)}}),
        .until = Tr("settings.node_relays.pending.until", {{"date", NodeRelayDay(invite.expires_at_ms)}})});
  }
  return views;
}

NodeRelayFacts NodeRelayFactsFor(const NodeRelayStatus& status, const std::vector<IssuedInvite>& issued,
                                 const std::function<std::string(const std::string& account_id)>& name_of) {
  NodeRelayFacts facts{.relay_id = status.relay_id, .ours = status.ours, .registration = status.registration};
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
        .confirmed = invite.confirmed,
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
