#include "app/NodesWiring.h"

#include "present/nodes/NodesController.h"
#include "view/nodes/NodeModels.h"

#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ConversationsHub.h"
#include "core/people/PeerDisplayLabel.h"
#include "core/directory/DirectoryWords.h"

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

Roe<NodesFacts> ReadNodesFacts(ConversationsFacade& facade) {
  auto ours = facade.OurRelays();
  if (!ours) {
    return ours.error();
  }
  const auto name_of = [&facade](const std::string& account_id) { return ContactNameOf(facade, account_id); };
  NodesFacts facts{.editable = ours->editable};
  for (const NodeRelayStatus& status : facade.NodeRelays()) {
    const std::vector<IssuedInvite> issued =
        status.ours ? facade.RelayInvitesIssued(status.relay_id) : std::vector<IssuedInvite>{};
    facts.relays.push_back(NodeRelayFactsFor(status, issued, name_of));
  }
  // The main device of an account with no recovery seed claims with random node keys (ON008, ON009): no backup.
  if (ours->editable && facade.IsMessagingReady()) {
    const auto seed = facade.Hub().Identity().RecoverySeed();
    facts.key_without_backup = seed && !seed->has_value();
  }
  for (const ReceivedInvite& received : facade.PendingRelayInvites()) {
    facts.pending.push_back(PendingRelayInviteFacts{.relay_id = received.invite.relay_id,
                                                    .from_account_id = received.invite.provider,
                                                    .from_name = name_of(received.invite.provider),
                                                    .expires_at_ms = received.invite.expires_at});
  }
  return facts;
}

/** Our node's status and members (ND003), the members named as this device knows them. */
NodeOwnerFacts ReadOwnerFacts(ConversationsFacade& facade, const std::string& key) {
  NodeOwnerFacts owner;
  const Roe<RelayId> id = RelayOfKey(key);
  if (!id) {
    owner.error = id.error();
    return owner;
  }
  if (auto status = facade.NodeRelayOwnerStatus(*id)) {
    owner.status = std::move(*status);
  } else {
    owner.error = status.error();
    return owner; // one refusal answers both: the node is older, not ours, or not reached
  }
  if (auto members = facade.NodeRelayOwnerMembers(*id)) {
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

std::function<void(std::function<void()>)> WatchRelayChanges(ConversationsFacade& facade,
                                                             std::shared_ptr<RelayChangeWatchers> watchers,
                                                             std::string who) {
  return [&facade, watchers = std::move(watchers), who = std::move(who)](std::function<void()> changed) {
    if (!watchers) {
      return;
    }
    watchers->Set(who, std::move(changed));
    std::weak_ptr<RelayChangeWatchers> weak = watchers;
    facade.SetOnOurRelaysChanged([weak]() {
      if (auto all = weak.lock()) {
        all->Fire();
      }
    });
  };
}

NodesCommands NodesCommandsFor(ConversationsFacade& facade, std::shared_ptr<RelayChangeWatchers> watchers,
                               std::function<Roe<std::string>(const std::string& text)> claim) {
  const auto with_relay = [](const std::string& key, const std::function<Roe<void>(const RelayId&)>& call) {
    auto id = RelayOfKey(key);
    return id ? call(*id) : Roe<void>(id.error());
  };
  NodesCommands commands;
  commands.facts = [&facade]() { return ReadNodesFacts(facade); };
  commands.add_link = [&facade](const std::string& text) { return facade.AddNodeRelay(text); };
  commands.claim = std::move(claim);
  commands.remove = [&facade, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return facade.RemoveNodeRelay(id); });
  };
  commands.revoke = [&facade](const std::string& account_id, const bool delete_mail) {
    return facade.RevokeRelayInvites(account_id, delete_mail);
  };
  commands.invite = [&facade, with_relay](const std::string& account_id, const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return facade.InviteToMyRelay(account_id, id); });
  };
  commands.accept = [&facade, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return facade.AcceptRelayInvite(id); });
  };
  commands.decline = [&facade, with_relay](const std::string& key) {
    return with_relay(key, [&](const RelayId& id) { return facade.DeclineRelayInvite(id); });
  };
  commands.offers = [&facade](const std::string& key) -> Roe<RelayOffersAnswer> {
    auto id = RelayOfKey(key);
    return id ? facade.NodeRelayOffersAnswer(*id) : Roe<RelayOffersAnswer>(id.error());
  };
  commands.set_offer = [&facade](const std::string& key, const RelayOffer& terms,
                                 const std::optional<RelayPayTo>& pay_to) -> Roe<RelayOfferSetResult> {
    auto id = RelayOfKey(key);
    return id ? facade.SetNodeRelayOfferResult(*id, terms, pay_to) : Roe<RelayOfferSetResult>(id.error());
  };
  commands.pay = [&facade](const std::string& key, const uint64_t periods) -> Roe<NodeRelayPayment> {
    auto id = RelayOfKey(key);
    if (!id) {
      return id.error();
    }
    return periods == 0 ? facade.NodeRelayPayStatus(*id) : facade.NodeRelayPayQuote(*id, periods);
  };
  commands.link_text = [&facade](const std::string& key) -> Roe<std::string> {
    auto id = RelayOfKey(key);
    return id ? facade.NodeRelayLinkText(*id) : Roe<std::string>(id.error());
  };
  commands.set_end = [&facade](const std::string& key, const int64_t ends_at_ms) -> Roe<RelayEndSetOutcome> {
    auto id = RelayOfKey(key);
    return id ? facade.SetNodeRelayEnd(*id, ends_at_ms) : Roe<RelayEndSetOutcome>(id.error());
  };
  commands.owner_read = [&facade](const std::string& key) { return ReadOwnerFacts(facade, key); };
  commands.watch = WatchRelayChanges(facade, std::move(watchers), "nodes");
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
          .answer = on([](NodesController& c, const bool join) { c.Answer(join); }),
          .pay = on([](NodesController& c) { c.Pay(); }),
          .leave = on([](NodesController& c) { c.Leave(); }),
      }),
      .add = NodeAddModel({
          .submit = on([](NodesController& c, const std::string& draft) { c.add().Submit(draft); }),
          .scan = on([](NodesController& c) { c.add().Scan(); }),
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
