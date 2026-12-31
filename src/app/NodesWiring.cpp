#include "app/NodesWiring.h"

#include "present/nodes/NodesController.h"
#include "view/nodes/NodeModels.h"

#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ConversationsHub.h"
#include "messaging/hub/RelayOwnerPay.h"
#include "delivery/hub/NodeRelayAccess.h"
#include "delivery/hub/RelayAccess.h"
#include "core/people/PeerDisplayLabel.h"
#include "core/directory/DirectoryWords.h"
#include "core/net/RelayLink.h"

#include <optional>
#include <utility>
#include <vector>

namespace pbr {

using pp::dude::present::NodeOwnerFacts;
using pp::dude::present::NodeRelayFacts;
using pp::dude::present::NodeRelayFactsFor;
using pp::dude::present::NodesCommands;
using pp::dude::present::NodesFacts;
using pp::dude::present::PendingRelayInviteFacts;

using pp::core::FormatContactTitle;
using pp::core::RelayId;
using pp::delivery::NodeRelayAccess;
using pp::delivery::OwnerWord;
using pp::delivery::RelayAccess;
using pp::dude::product::MessagingParts;
using pp::messaging::RelayOwnerPay;

namespace {

/** The relay a key names, or why not (a key the list never gave). */
Roe<RelayId> RelayOfKey(const std::string& key) {
  const std::optional<RelayId> id = RelayId::Parse(key);
  if (!id) {
    return Error("relay_not_listed");
  }
  return *id;
}

/** An account's name as this device shows it (its contact's title); "" when it is no contact. */
std::string ContactNameOf(ConversationsFacade& facade, const std::string& account_id) {
  auto found = facade.FindContactByIdentity(account_id, pp::core::ContactIdKind::Account);
  return found && found->has_value() ? FormatContactTitle(**found) : std::string();
}

Roe<NodesFacts> ReadNodesFacts(ConversationsFacade& facade, RelayAccess& relays) {
  NodeRelayAccess& node_relays = relays.NodeRelays();
  auto ours = relays.Status();
  if (!ours) {
    return ours.error();
  }
  const auto name_of = [&facade](const std::string& account_id) { return ContactNameOf(facade, account_id); };
  NodesFacts facts{.editable = ours->editable};
  for (const NodeRelayStatus& status : node_relays.Status()) {
    const std::vector<IssuedInvite> issued =
        status.ours ? node_relays.IssuedInvites(status.relay_id) : std::vector<IssuedInvite>{};
    facts.relays.push_back(NodeRelayFactsFor(status, issued, name_of));
  }
  // The main device of an account with no recovery seed claims with random node keys (ON008, ON009): no backup.
  if (ours->editable && facade.IsMessagingReady()) {
    const auto seed = facade.Hub().Identity().RecoverySeed();
    facts.key_without_backup = seed && !seed->has_value();
  }
  for (const ReceivedInvite& received : node_relays.PendingInvites()) {
    facts.pending.push_back(PendingRelayInviteFacts{.relay_id = received.invite.relay_id,
                                                    .from_account_id = received.invite.provider,
                                                    .from_name = name_of(received.invite.provider),
                                                    .expires_at_ms = received.invite.expires_at});
  }
  return facts;
}

/** Our node's status and members (ND003), the members named as this device knows them. */
NodeOwnerFacts ReadOwnerFacts(ConversationsFacade& facade, NodeRelayAccess& node_relays, const std::string& key) {
  NodeOwnerFacts owner;
  const Roe<RelayId> id = RelayOfKey(key);
  if (!id) {
    owner.error = id.error();
    return owner;
  }
  if (auto status = node_relays.OwnerStatus(*id)) {
    owner.status = std::move(*status);
  } else {
    owner.error = status.error();
    return owner; // one refusal answers both: the node is older, not ours, or not reached
  }
  if (auto members = node_relays.OwnerMembers(*id)) {
    for (const auto& member : members->members) {
      owner.names[member.account_id] = ContactNameOf(facade, member.account_id);
    }
    owner.members = std::move(members->members);
  } else {
    owner.members_error = members.error(); // the status stands; the people show without their lines
  }
  return owner;
}

} // namespace

void RelayChangeWatchers::Set(const std::string& who, std::function<void()> changed) {
  std::lock_guard lock(mutex_);
  if (changed) {
    watchers_[who] = std::move(changed);
  } else {
    watchers_.erase(who);
  }
}

void RelayChangeWatchers::Fire() {
  std::vector<std::function<void()>> all;
  {
    std::lock_guard lock(mutex_);
    for (const auto& [who, changed] : watchers_) {
      all.push_back(changed);
    }
  }
  for (const auto& changed : all) {
    changed();
  }
}

std::function<void(std::function<void()>)> WatchRelayChanges(RelayAccess& relays,
                                                             std::shared_ptr<RelayChangeWatchers> watchers,
                                                             std::string who) {
  return [&relays, watchers = std::move(watchers), who = std::move(who)](std::function<void()> changed) {
    if (!watchers) {
      return;
    }
    watchers->Set(who, std::move(changed));
    std::weak_ptr<RelayChangeWatchers> weak = watchers;
    relays.SetOnOurRelaysChanged([weak]() {
      if (auto all = weak.lock()) {
        all->Fire();
      }
    });
  };
}

NodesCommands NodesCommandsFor(ConversationsFacade& facade, const MessagingParts& parts,
                               std::shared_ptr<RelayChangeWatchers> watchers,
                               std::function<Roe<std::string>(const std::string& text)> claim) {
  RelayAccess& relays = *parts.relays;
  NodeRelayAccess& node_relays = *parts.node_relays;
  RelayOwnerPay& owner_pay = *parts.owner_pay;
  const auto with_relay = [](const std::string& key, const std::function<Roe<void>(const RelayId&)>& call) {
    auto id = RelayOfKey(key);
    return id ? call(*id) : Roe<void>(id.error());
  };
  NodesCommands commands;
  commands.facts = [&facade, &relays]() { return ReadNodesFacts(facade, relays); };
  commands.add_link = [&node_relays](const std::string& text, const bool mine) {
    return node_relays.Add(text, mine ? OwnerWord::Mine : OwnerWord::NotGiven);
  };
  commands.own_listed = [&node_relays](const std::string& text) -> std::optional<bool> {
    const auto link = FindRelayLink(text);
    if (!link) {
      return std::nullopt;
    }
    for (const NodeRelayStatus& status : node_relays.Status()) {
      if (status.relay_id == link->relay_id && status.peer_id == link->peer_id && status.ours) {
        return status.owner_confirmed;
      }
    }
    return std::nullopt;
  };
  commands.confirm_owner = [&node_relays, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return node_relays.ConfirmOwner(id); });
  };
  commands.claim = std::move(claim);
  commands.remove = [&node_relays, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return node_relays.Remove(id); });
  };
  commands.revoke = [&node_relays](const std::string& account_id, const bool delete_mail) {
    return node_relays.RevokeInvites(account_id, delete_mail);
  };
  commands.invite = [&node_relays, with_relay](const std::string& account_id, const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return node_relays.Invite(account_id, id); });
  };
  commands.accept = [&node_relays, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return node_relays.AcceptInvite(id); });
  };
  commands.decline = [&node_relays, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return node_relays.DeclineInvite(id); });
  };
  commands.offers = [&owner_pay](const std::string& key) -> Roe<RelayOffersAnswer> {
    auto id = RelayOfKey(key);
    return id ? owner_pay.OffersAnswer(*id) : Roe<RelayOffersAnswer>(id.error());
  };
  commands.set_offer = [&node_relays](const std::string& key, const RelayOffer& terms,
                                      const std::optional<RelayPayTo>& pay_to) -> Roe<RelayOfferSetResult> {
    auto id = RelayOfKey(key);
    return id ? node_relays.SetOffer(*id, terms, pay_to) : Roe<RelayOfferSetResult>(id.error());
  };
  commands.pay = [&owner_pay](const std::string& key, const uint64_t periods) -> Roe<NodeRelayPayment> {
    auto id = RelayOfKey(key);
    if (!id) {
      return id.error();
    }
    return periods == 0 ? owner_pay.Status(*id) : owner_pay.Quote(*id, periods);
  };
  commands.link_text = [&node_relays](const std::string& key) -> Roe<std::string> {
    auto id = RelayOfKey(key);
    return id ? node_relays.LinkText(*id) : Roe<std::string>(id.error());
  };
  commands.set_end = [&node_relays](const std::string& key, const int64_t ends_at_ms) -> Roe<RelayEndSetOutcome> {
    auto id = RelayOfKey(key);
    return id ? node_relays.SetEnd(*id, ends_at_ms) : Roe<RelayEndSetOutcome>(id.error());
  };
  commands.owner_read = [&facade, &node_relays](const std::string& key) {
    return ReadOwnerFacts(facade, node_relays, key);
  };
  commands.watch = WatchRelayChanges(relays, std::move(watchers), "nodes");
  return commands;
}

std::unique_ptr<pp::dude::view::NodeModels> NodeModelsFor(std::function<pp::dude::present::NodesController*()> nodes) {
  using namespace pp::dude::view;
  using pp::dude::present::NodesController;
  // Runs `action` on the controller there is now, if any.
  const auto on = [nodes = std::move(nodes)](auto action) {
    return [nodes, action](auto&&... args) {
      if (NodesController* controller = nodes()) {
        action(*controller, args...);
      }
    };
  };
  return std::make_unique<NodeModels>(NodeModels{
      .nodes = NodesModel({
          .open = on([](NodesController& c, const std::string& key) { c.Open(key); }),
          .add = on([](NodesController& c) { c.OpenAdd(); }),
      }),
      .page = NodePageModel({
          .message = on([](NodesController& c, const std::string& account) { c.Message(account); }),
          .remove_person = on([](NodesController& c, const std::string& account) { c.RemovePerson(account); }),
          .invite = on([](NodesController& c) { c.Invite(); }),
          .change_price = on([](NodesController& c) { c.ChangePrice(); }),
          .share = on([](NodesController& c) { c.Share(); }),
          .set_end = on([](NodesController& c) { c.SetEnd(); }),
          .remove = on([](NodesController& c) { c.Remove(); }),
          .owner_answer = on([](NodesController& c, const bool mine) { c.OwnerAnswer(mine); }),
          .answer = on([](NodesController& c, const bool join) { c.Answer(join); }),
          .pay = on([](NodesController& c) { c.Pay(); }),
          .leave = on([](NodesController& c) { c.Leave(); }),
      }),
      .add = NodeAddModel({
          .submit = on([](NodesController& c, const std::string& draft) { c.add().Submit(draft); }),
          .scan = on([](NodesController& c) { c.add().Scan(); }),
          .mine = on([](NodesController& c, const bool mine) { c.add().Mine(mine); }),
          .price = on([](NodesController& c) { c.add().Price(); }),
          .invite = on([](NodesController& c) { c.add().Invite(); }),
      }),
      .price = NodePriceModel({
          .review = on([](NodesController& c, const NodePriceDraft& draft) {
            c.price().Review({.price = draft.price, .network = draft.network, .account = draft.account});
          }),
          .sign = on([](NodesController& c) { c.price().Sign(); }),
          .edit = on([](NodesController& c) { c.price().Back(); }),
      }),
      .pay = PayPageModel({
          .copy = on([](NodesController& c) { c.pay().Copy(); }),
          .open_wallet = on([](NodesController& c) { c.pay().OpenWallet(); }),
      }),
      .end = NodeEndModel({
          .choose = on([](NodesController& c, const int index) { c.end().Choose(static_cast<size_t>(index)); }),
          .withdraw = on([](NodesController& c) { c.end().Withdraw(); }),
      }),
      .share = NodeShareModel({
          .copy = on([](NodesController& c) { c.share().Copy(); }),
      }),
  });
}

pp::dude::present::NodesViewPorts NodesViewPortsFor(pp::dude::view::NodeModels& models,
                                                    std::function<void(int count)> badge) {
  using namespace pp::dude::view;
  return {
      .nodes = [&models](const NodesShown& shown) { models.nodes.Show(shown); },
      .badge = std::move(badge),
      .page = [&models](const NodePageShown& shown) { models.page.Show(shown); },
      .add = [&models](const NodeAddShown& shown) { models.add.Show(shown); },
      .price = [&models](const NodePriceShown& shown) { models.price.Show(shown); },
      .end = [&models](const NodeEndShown& shown) { models.end.Show(shown); },
      .share = [&models](const NodeShareShown& shown) { models.share.Show(shown); },
      .qr_display = [&models](const bool compact) { return models.share.QrSide(compact); },
      .pay = [&models](const PayRequestView& shown) { models.pay.Show(shown); },
      .busy = [&models](const bool busy) { models.page.SetBusy(busy); },
  };
}

} // namespace pbr
