#include "present/nodes/NodesController.h"

#include "common/Utilities.h"
#include "delivery/types/NodeRelayLines.h"
#include "i18n/LocalizationService.h"

#include <algorithm>
#include <set>
#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** At most this many people are invited from one Invite… (the picker stops ticking there). */
constexpr size_t kMaxInviteesAtOnce = 10;

/** What a node page reads beyond the list. */
struct PageRead {
  std::optional<RelayOffersAnswer> offers;
  std::optional<NodeRelayPayment> pay;
  std::optional<NodeOwnerFacts> owner;
};

const NodeRelayFacts* RelayOf(const NodesFacts& facts, const std::string& key) {
  const auto found = std::find_if(facts.relays.begin(), facts.relays.end(),
                                  [&key](const NodeRelayFacts& relay) { return relay.relay_id.ToString() == key; });
  return found == facts.relays.end() ? nullptr : &*found;
}

const PendingRelayInviteFacts* InviteOf(const NodesFacts& facts, const std::string& key) {
  const auto found =
      std::find_if(facts.pending.begin(), facts.pending.end(),
                   [&key](const PendingRelayInviteFacts& invite) { return invite.relay_id.ToString() == key; });
  return found == facts.pending.end() ? nullptr : &*found;
}

/** Every node the list names: ours, friends', and those we are invited to. */
std::set<std::string> KeysOf(const NodesFacts& facts) {
  std::set<std::string> keys;
  for (const NodeRelayFacts& relay : facts.relays) {
    keys.insert(relay.relay_id.ToString());
  }
  for (const PendingRelayInviteFacts& invite : facts.pending) {
    keys.insert(invite.relay_id.ToString());
  }
  return keys;
}

size_t OursCount(const NodesFacts& facts) {
  return static_cast<size_t>(
      std::count_if(facts.relays.begin(), facts.relays.end(), [](const NodeRelayFacts& relay) { return relay.ours; }));
}

} // namespace

NodesController::NodesController(NodesCommands commands, NodesAppPorts app, NodesViewPorts view)
    : commands_(std::move(commands)),
      app_(std::move(app)),
      view_(std::move(view)),
      change_work_([this](const bool busy) {
        if (view_.busy) {
          view_.busy(busy);
        }
      }),
      add_(commands_, app_, view_,
           NodeAddPage::Hooks{.added = [this](const std::string&) { Refresh(); },
                              .price = [this](const std::string& key) { price_.Open(key, TitleOf(key)); },
                              .invite = [this](const std::string& key) { Invite(key); }}),
      price_(commands_, app_, view_),
      end_(commands_, app_, view_),
      share_(commands_, app_, view_),
      pay_(commands_, app_, view_, [this](const std::string& key, const NodeRelayPayment& payment) {
        last_pay_[key] = payment;
        ShowList();
        ShowPage();
      }) {}

NodesController::~NodesController() {
  *alive_ = false;
  if (watching_ && commands_.watch) {
    commands_.watch(nullptr);
  }
}

void NodesController::Watch() {
  if (!commands_.watch) {
    return;
  }
  // Set again at every read, as My relays does: the engine under the ports may be new (a profile reset).
  watching_ = true;
  std::weak_ptr<bool> alive = alive_;
  commands_.watch([this, alive]() {
    AppRuntime::PostUI([this, alive]() {
      if (auto live = alive.lock(); live && *live) {
        Refresh();
      }
    });
  });
}

int64_t NodesController::Now() const {
  return app_.now_ms ? app_.now_ms() : util::NowUnixMs();
}

bool NodesController::PageShown() const {
  return page_id_ != 0 && (!app_.page_open || app_.page_open(page_id_));
}

std::string NodesController::TitleOf(const std::string& key) const {
  if (const NodeRelayFacts* relay = RelayOf(facts_, key)) {
    return NodeTitleFor(*relay, OursCount(facts_));
  }
  if (const PendingRelayInviteFacts* invite = InviteOf(facts_, key)) {
    return InvitedNodeRowFor(*invite).title.c_str();
  }
  return {};
}

void NodesController::BindView(NodesViewPorts view) {
  view_ = std::move(view);
  if (listed_) {
    ShowList();
    ShowPage();
  }
}

void NodesController::Refresh() {
  if (!commands_.facts) {
    return;
  }
  Watch();
  list_work_.Run<Roe<NodesFacts>>([facts = commands_.facts]() { return facts(); },
                                  [this](Roe<NodesFacts> read) {
                                    // Messaging not up (or no account yet): nothing to show, and nothing to report.
                                    const std::set<std::string> before = KeysOf(facts_);
                                    listed_ = static_cast<bool>(read);
                                    facts_ = read ? std::move(*read) : NodesFacts{};
                                    const std::set<std::string> now = KeysOf(facts_);
                                    for (auto pay = last_pay_.begin(); pay != last_pay_.end();) {
                                      pay = now.contains(pay->first) ? std::next(pay) : last_pay_.erase(pay);
                                    }
                                    // A page on a node the list no longer has (removed, declined, ended on another device) closes.
                                    for (const std::string& key : before) {
                                      if (!now.contains(key)) {
                                        price_.NodeGone(key);
                                        end_.NodeGone(key);
                                        share_.NodeGone(key);
                                        pay_.NodeGone(key);
                                      }
                                    }
                                    if (!page_key_.empty() && !now.contains(page_key_)) {
                                      if (PageShown() && app_.close_page) {
                                        app_.close_page(page_id_);
                                      }
                                      page_key_.clear();
                                      page_id_ = 0;
                                      page_offers_.reset();
                                      page_owner_.reset();
                                    }
                                    ShowList();
                                    ShowPage();
                                    const size_t ours = OursCount(facts_);
                                    for (const NodeRelayFacts& relay : facts_.relays) {
                                      add_.Listed(relay.relay_id.ToString(), NodeRowFor(relay, ours, nullptr, Now()),
                                                  relay.ours);
                                    }
                                  });
}

void NodesController::ShowList() {
  view::NodesShown shown = listed_ ? NodesShownFor(facts_, last_pay_, Now()) : view::NodesShown{};
  if (!commands_.add_link && !commands_.claim) {
    shown.can_add = false;
  }
  if (view_.badge) {
    view_.badge(shown.badge);
  }
  if (view_.nodes) {
    view_.nodes(shown);
  }
}

void NodesController::ShowPage() {
  if (page_key_.empty() || !view_.page) {
    return;
  }
  const auto pay = last_pay_.find(page_key_);
  std::optional<view::NodePageShown> shown =
      NodePageFor(facts_, page_key_,
                  NodePageFacts{.last_pay = pay == last_pay_.end() ? nullptr : &pay->second,
                                .offers = page_offers_ ? &*page_offers_ : nullptr,
                                .can_share_link = commands_.link_text && view_.share,
                                .owner = page_owner_ ? &*page_owner_ : nullptr},
                  Now());
  if (!shown) {
    return;
  }
  // A button whose call this build lacks is not offered.
  shown->can_invite = shown->can_invite && commands_.invite && app_.choose_people;
  shown->can_price = shown->can_price && commands_.set_offer && commands_.offers;
  shown->can_end = shown->can_end && commands_.set_end && commands_.offers && view_.end;
  shown->can_remove = shown->can_remove && commands_.remove;
  shown->ask_owner = shown->ask_owner && commands_.confirm_owner && commands_.remove && app_.confirm;
  shown->can_leave = shown->can_leave && commands_.remove;
  shown->can_pay = shown->can_pay && commands_.pay;
  shown->can_answer = shown->can_answer && commands_.accept && commands_.decline;
  for (view::NodePerson& person : shown->people) {
    person.can_remove = person.can_remove && commands_.revoke;
    person.can_message = person.can_message && app_.message;
  }
  shown->owner.can_message = shown->owner.can_message && app_.message;
  view_.page(*shown);
}

void NodesController::ReadPage() {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  const bool friends = !relay || !relay->ours;
  page_work_.Run<PageRead>(
      [offers = commands_.offers, pay = friends ? commands_.pay : nullptr,
       owner = friends ? nullptr : commands_.owner_read, key = page_key_]() {
        PageRead read;
        if (owner) {
          read.owner = owner(key); // Status is pull-only: read each time our node's page opens
        }
        if (offers) {
          if (auto answer = offers(key)) {
            read.offers = std::move(*answer);
          }
        }
        if (pay) {
          if (auto status = pay(key, 0)) { // the status alone: no new quote is asked for here
            read.pay = std::move(*status);
          }
        }
        return read;
      },
      [this, key = page_key_](PageRead read) {
        if (read.offers) {
          page_offers_ = std::move(read.offers);
        }
        if (read.owner) {
          page_owner_ = std::move(read.owner);
        }
        if (read.pay) {
          last_pay_[key] = std::move(*read.pay);
          ShowList();
        }
        ShowPage();
      });
}

void NodesController::Open(const std::string& key) {
  if (key.empty()) {
    return;
  }
  if (key != page_key_) {
    page_work_.Forget();
    page_offers_.reset();
    page_owner_.reset();
    page_key_ = key;
  }
  ShowPage();
  if (!PageShown()) {
    page_id_ = app_.push_page ? app_.push_page(view::kNodePageKey) : 0;
  }
  if (!listed_) {
    Refresh(); // opened from a chat before Nodes was read: the list first (a key it lacks closes the page)
  }
  ReadPage(); // pull-only: what the node says is read each time its page opens
}

void NodesController::OpenAdd(const std::string& text) {
  if (facts_.editable && (commands_.add_link || commands_.claim)) {
    add_.Open(text);
  }
}

void NodesController::OpenPay(const std::string& key) {
  pay_.Open(key, TitleOf(key));
}

bool NodesController::OnChatAction(const std::string& type, const std::string& key) {
  namespace line = delivery::node_relay_line;
  const bool pay = type == line::kPayActionType;
  const bool join = type == line::kJoinActionType;
  if (!pay && !join && type != line::kNotNowActionType) {
    return false;
  }
  if (key.empty()) {
    return true;
  }
  if (pay) {
    OpenPay(key);
    return true;
  }
  // The list says which device this is once read; before that, the engine's own answer stands.
  if (listed_ && !facts_.editable) {
    if (app_.failed) {
      app_.failed(Tr("nodes.invite.main_device_answers"));
    }
    return true;
  }
  AnswerNow(key, join);
  return true;
}

void NodesController::Message(const std::string& account_id) {
  if (!account_id.empty() && app_.message) {
    app_.message(account_id);
  }
}

void NodesController::Change(std::function<Roe<void>()> change, const std::string& done) {
  if (!change) {
    if (app_.failed) {
      app_.failed(Tr("settings.node_relays.error.not_ready"));
    }
    return;
  }
  change_work_.Run<Roe<void>>(std::move(change), [this, done](Roe<void> changed) {
    Refresh();
    if (!changed) {
      if (app_.failed) {
        app_.failed(NodeRelayFailureText(changed.error()));
      }
      return;
    }
    if (app_.ok) {
      app_.ok(done);
    }
  });
}

void NodesController::RemovePerson(const std::string& account_id) {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (!relay || !relay->ours || !facts_.editable || !commands_.revoke || !app_.confirm_with_checkbox) {
    return;
  }
  const auto invitee =
      std::find_if(relay->invitees.begin(), relay->invitees.end(),
                   [&account_id](const NodeRelayInviteeFacts& person) { return person.account_id == account_id; });
  if (invitee == relay->invitees.end()) {
    return;
  }
  const std::string who = InviteePersonFor(*invitee, true).name.c_str();
  // The engine ends every invite of ours to them, on each node of ours: the question says so.
  app_.confirm_with_checkbox(Tr("nodes.remove_person.title", {{"name", who}}),
                             Tr(OursCount(facts_) > 1 ? "settings.node_relays.revoke_confirm_message.all_nodes"
                                                      : "settings.node_relays.revoke_confirm_message",
                                {{"name", who}}),
                             Tr("settings.node_relays.revoke_delete_mail", {{"name", who}}),
                             Tr("nodes.remove_person.ok"), [this, account_id](const bool ok, const bool delete_mail) {
                               if (!ok) {
                                 return;
                               }
                               auto revoke = commands_.revoke;
                               Change([revoke, account_id, delete_mail]() { return revoke(account_id, delete_mail); },
                                      Tr("nodes.remove_person.done"));
                             });
}

void NodesController::Invite() {
  Invite(page_key_);
}

void NodesController::Invite(const std::string& key) {
  const NodeRelayFacts* relay = RelayOf(facts_, key);
  if (!relay || !relay->ours || !facts_.editable || !commands_.invite || !app_.choose_people) {
    return;
  }
  std::weak_ptr<bool> alive = alive_;
  const bool opened =
      app_.choose_people(Tr("settings.node_relays.invite.pick"), Tr("settings.node_relays.invite_button"),
                         Tr("settings.node_relays.invite_limit"), kMaxInviteesAtOnce,
                         [this, alive, key](std::vector<std::string> account_ids) {
                           if (auto live = alive.lock(); !live || !*live || account_ids.empty()) {
                             return;
                           }
                           const size_t count = account_ids.size();
                           Change(
                               [invite = commands_.invite, key, account_ids = std::move(account_ids)]() {
                                 // Each is its own invite: one refused stops the rest (the page shows who was invited).
                                 for (const std::string& account_id : account_ids) {
                                   if (auto invited = invite(account_id, key); !invited) {
                                     return invited;
                                   }
                                 }
                                 return Roe<void>();
                               },
                               count == 1 ? Tr("settings.node_relays.invite.sent")
                                          : Tr("settings.node_relays.invited_n", {{"count", std::to_string(count)}}));
                         });
  if (!opened && app_.ok) {
    app_.ok(Tr("settings.node_relays.invite_none")); // no empty picker
  }
}

void NodesController::ChangePrice() {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (relay && relay->ours && facts_.editable) {
    price_.Open(page_key_, TitleOf(page_key_));
  }
}

void NodesController::Share() {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (relay && relay->ours) {
    share_.Open(page_key_);
  }
}

void NodesController::SetEnd() {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (relay && relay->ours && facts_.editable) {
    end_.Open(page_key_, TitleOf(page_key_));
  }
}

void NodesController::Remove() {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (!relay || !relay->ours || !facts_.editable || !commands_.remove || !app_.confirm) {
    return;
  }
  app_.confirm(Tr("settings.relays.remove_confirm_title"),
               Tr("settings.node_relays.remove_confirm_message", {{"relay", TitleOf(page_key_)}}),
               Tr("settings.relays.remove_confirm_ok"), [this, key = page_key_](const bool ok) {
                 if (ok) {
                   Change([remove = commands_.remove, key]() { return remove(key); },
                          Tr("settings.node_relays.removed"));
                 }
               });
}

void NodesController::OwnerAnswer(const bool mine) {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (!relay || !relay->ours || relay->owner_confirmed || !facts_.editable || !commands_.confirm_owner ||
      !commands_.remove || !app_.confirm) {
    return;
  }
  if (mine) {
    Change([confirm = commands_.confirm_owner, key = page_key_]() { return confirm(key); },
           Tr("nodes.owner_ask.confirmed"));
    return;
  }
  // "No": a node whose certificate names this account is no one else's here; it goes, after its own confirm.
  app_.confirm(
      Tr("nodes.owner_ask.remove_title"), Tr("nodes.owner_ask.remove_message", {{"relay", TitleOf(page_key_)}}),
      Tr("nodes.owner_ask.remove_ok"), [this, key = page_key_](const bool ok) {
        if (ok) {
          Change([remove = commands_.remove, key]() { return remove(key); }, Tr("settings.node_relays.removed"));
        }
      });
}

void NodesController::Leave() {
  const NodeRelayFacts* relay = RelayOf(facts_, page_key_);
  if (!relay || relay->ours || !facts_.editable || !commands_.remove || !app_.confirm) {
    return;
  }
  app_.confirm(Tr("nodes.leave.title"),
               Tr("settings.node_relays.remove_confirm_message", {{"relay", TitleOf(page_key_)}}), Tr("nodes.leave.ok"),
               [this, key = page_key_](const bool ok) {
                 if (ok) {
                   Change([remove = commands_.remove, key]() { return remove(key); }, Tr("nodes.leave.done"));
                 }
               });
}

void NodesController::Answer(const bool join) {
  const PendingRelayInviteFacts* invite = InviteOf(facts_, page_key_);
  if (!invite || !facts_.editable) {
    return;
  }
  if (join) {
    AnswerNow(page_key_, true);
    return;
  }
  if (!app_.confirm || !commands_.decline) {
    return;
  }
  app_.confirm(Tr("settings.node_relays.pending.decline_confirm_title"),
               Tr("settings.node_relays.pending.text",
                  {{"name", invite->from_name.empty() ? invite->from_account_id.substr(0, 8) : invite->from_name}}),
               Tr("settings.node_relays.pending.decline_confirm_ok"), [this, key = page_key_](const bool ok) {
                 if (ok) {
                   AnswerNow(key, false);
                 }
               });
}

void NodesController::AnswerNow(const std::string& key, const bool join) {
  const auto& call = join ? commands_.accept : commands_.decline;
  Change(call ? std::function<Roe<void>()>([call, key]() { return call(key); }) : std::function<Roe<void>()>(),
         Tr(join ? "settings.node_relays.pending.accepted" : "settings.node_relays.pending.declined"));
}

void NodesController::Pay() {
  if (!page_key_.empty()) {
    OpenPay(page_key_);
  }
}

} // namespace pp::dude::present
