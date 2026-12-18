#include "present/settings/SettingsNodeRelays.h"
#include "view/ViewSystem.h"

#include "present/settings/NodeRelays.h"
#include "common/runtime/AppRuntime.h"
#include "present/types/Names.h"
#include "view/UserFeedback.h"

#include <algorithm>
#include <utility>

namespace pp::dude::present {

SettingsNodeRelays::SettingsNodeRelays(const SettingsCommands& commands, const ShellFeedbackPorts& feedback,
                                       std::function<void(const Error&)> report_failure, std::function<void()> refresh)
    : commands_(commands),
      feedback_(feedback),
      report_failure_(std::move(report_failure)),
      refresh_(std::move(refresh)),
      model_(NodeRelaysActions{
          .remove = [this](const int index) { Remove(index); },
          .set_delivery = [this](const std::string& mode) { SetDelivery(mode); },
          .revoke = [this](const int relay, const int invitee) { Revoke(relay, invitee); },
          .invite = [this](const int relay) { Invite(relay); },
          .accept = [this](const int invite) { Accept(invite); },
          .decline = [this](const int invite) { Decline(invite); },
          .price = [this](const int relay) { Price(relay); },
          .pay = [this](const int relay) { Pay(relay); },
          .pay_invite = [this](const int invite) { PayInvite(invite); },
      }) {}

SettingsNodeRelays::~SettingsNodeRelays() {
  *alive_ = false;
}

void SettingsNodeRelays::Show(Roe<NodeRelaysView> listed) {
  // Messaging not up (or no account yet): nothing to show, and nothing to report.
  NodeRelaysModel::Shown shown;
  shown.shown = static_cast<bool>(listed);
  view_ = listed ? std::move(*listed) : NodeRelaysView{};
  shown.rows.reserve(view_.relays.size());
  for (const NodeRelayRowView& relay : view_.relays) {
    NodeRelaysModel::Row row{.label = relay.label.c_str(),
                             .state = relay.state.c_str(),
                             .state_kind = relay.state_kind.c_str(),
                             .reach = relay.reach.c_str(),
                             .reach_failed = relay.reach_failed,
                             .can_remove = relay.can_remove,
                             .can_invite = relay.can_invite && static_cast<bool>(commands_.choose_relay_invitees),
                             .can_price = relay.can_price && static_cast<bool>(commands_.set_node_relay_offer),
                             .can_pay = relay.can_pay && static_cast<bool>(commands_.node_relay_pay)};
    for (const NodeRelayInviteeView& invitee : relay.invitees) {
      row.invitees.push_back({.text = invitee.text.c_str(), .can_revoke = invitee.can_revoke});
    }
    shown.rows.push_back(std::move(row));
  }
  shown.delivery_all = view_.delivery_all;
  shown.can_change_delivery = view_.can_change_delivery;
  shown.key_without_backup = view_.key_without_backup;
  for (const PendingRelayInviteView& invite : view_.pending) {
    shown.pending.push_back({.text = invite.text.c_str(), .until = invite.until.c_str()});
  }
  shown.can_answer = view_.editable;
  shown.can_pay_invites = static_cast<bool>(commands_.node_relay_pay);
  model_.Show(std::move(shown));
  // A panel open on a relay the list no longer has (removed, declined, on another device) closes.
  const bool still_listed =
      std::any_of(view_.relays.begin(), view_.relays.end(),
                  [this](const NodeRelayRowView& relay) { return payment_.IsOpenFor(relay.relay_id); }) ||
      std::any_of(view_.pending.begin(), view_.pending.end(),
                  [this](const PendingRelayInviteView& invite) { return payment_.IsOpenFor(invite.relay_id); });
  if (!still_listed) {
    payment_.Close();
  }
}

const NodeRelayRowView* SettingsNodeRelays::RowAt(const int index) const {
  if (index < 0 || index >= static_cast<int>(view_.relays.size())) {
    return nullptr;
  }
  return &view_.relays[static_cast<size_t>(index)];
}

void SettingsNodeRelays::Remove(const int index) {
  const NodeRelayRowView* row = RowAt(index);
  if (!row || !row->can_remove || busy_ || !feedback_.show_confirm) {
    return;
  }
  const auto& show_confirm =
      feedback_.show_confirm_destructive ? feedback_.show_confirm_destructive : feedback_.show_confirm;
  show_confirm(
      ViewText("settings.relays.remove_confirm_title"),
      ViewText("settings.node_relays.remove_confirm_message", {{"relay", row->label}}),
      // The relay id, not the row: the list may be read again (and reordered) while the dialog is open.
      [this, relay_id = row->relay_id](const bool ok) {
        if (!ok) {
          return;
        }
        auto remove = commands_.remove_node_relay;
        Change(remove ? std::function<Roe<void>()>([remove, relay_id]() { return remove(relay_id); })
                      : std::function<Roe<void>()>(),
               ViewText("settings.node_relays.removed"));
      },
      ViewText("settings.relays.remove_confirm_ok"));
}

void SettingsNodeRelays::SetDelivery(const std::string& mode) {
  if (!view_.can_change_delivery || busy_ || (mode != "first" && mode != "all")) {
    return;
  }
  const bool all = mode == "all";
  if (all == view_.delivery_all) {
    return; // already so: nothing to send
  }
  auto set = commands_.set_relay_delivery_all;
  Change(set ? std::function<Roe<void>()>([set, all]() { return set(all); }) : std::function<Roe<void>()>(),
         ViewText("settings.node_relays.delivery.changed"));
}

void SettingsNodeRelays::Revoke(const int relay_index, const int invitee_index) {
  const NodeRelayRowView* row = RowAt(relay_index);
  if (!row || invitee_index < 0 || invitee_index >= static_cast<int>(row->invitees.size()) || busy_ ||
      !feedback_.show_confirm_with_checkbox) {
    return;
  }
  const NodeRelayInviteeView& invitee = row->invitees[static_cast<size_t>(invitee_index)];
  if (!invitee.can_revoke) {
    return;
  }
  feedback_.show_confirm_with_checkbox(
      ViewText("settings.node_relays.revoke_confirm_title"), invitee.revoke_question,
      ViewText("settings.node_relays.revoke_delete_mail"), false,
      // The account, not the row: the list may be read again while the dialog is open.
      [this, account_id = invitee.account_id](const bool ok, const bool delete_mail) {
        if (!ok) {
          return;
        }
        auto revoke = commands_.revoke_relay_invites;
        Change(revoke ? std::function<Roe<void>()>(
                            [revoke, account_id, delete_mail]() { return revoke(account_id, delete_mail); })
                      : std::function<Roe<void>()>(),
               ViewText("settings.node_relays.revoked"));
      },
      ViewText("settings.node_relays.revoke_confirm_ok"));
}

const PendingRelayInviteView* SettingsNodeRelays::PendingAt(const int index) const {
  if (index < 0 || index >= static_cast<int>(view_.pending.size())) {
    return nullptr;
  }
  return &view_.pending[static_cast<size_t>(index)];
}

void SettingsNodeRelays::Invite(const int index) {
  const NodeRelayRowView* row = RowAt(index);
  if (!row || !row->can_invite || busy_ || !commands_.choose_relay_invitees) {
    return;
  }
  std::weak_ptr<bool> alive = alive_;
  // The relay id, not the row: the list may be read again while the picker is open.
  const bool opened = commands_.choose_relay_invitees(
      ViewText("settings.node_relays.invite.pick"), ViewText("settings.node_relays.invite_button"),
      ViewText("settings.node_relays.invite_limit"), kMaxRelayInviteesAtOnce,
      [this, alive, relay_id = row->relay_id](std::vector<std::string> account_ids) {
        if (auto live = alive.lock(); !live || !*live || account_ids.empty()) {
          return;
        }
        auto invite = commands_.invite_to_node_relay;
        const size_t count = account_ids.size();
        Change(invite ? std::function<Roe<void>()>([invite, relay_id, account_ids = std::move(account_ids)]() {
                 // Each is its own invite: one refused stops the rest (the list shows who was invited).
                 for (const std::string& account_id : account_ids) {
                   if (auto invited = invite(account_id, relay_id); !invited) {
                     return invited;
                   }
                 }
                 return Roe<void>();
               })
                      : std::function<Roe<void>()>(),
               count == 1 ? ViewText("settings.node_relays.invite.sent")
                          : ViewText("settings.node_relays.invited_n", {{"count", std::to_string(count)}}));
      });
  if (!opened) {
    UserFeedback::Ok(ViewText("settings.node_relays.invite_none")); // no empty picker
  }
}

void SettingsNodeRelays::Accept(const int index) {
  const PendingRelayInviteView* invite = PendingAt(index);
  if (!invite || !view_.editable || busy_) {
    return;
  }
  auto accept = commands_.accept_relay_invite;
  Change(accept ? std::function<Roe<void>()>([accept, relay_id = invite->relay_id]() { return accept(relay_id); })
                : std::function<Roe<void>()>(),
         ViewText("settings.node_relays.pending.accepted"));
}

void SettingsNodeRelays::Decline(const int index) {
  const PendingRelayInviteView* invite = PendingAt(index);
  if (!invite || !view_.editable || busy_ || !feedback_.show_confirm) {
    return;
  }
  feedback_.show_confirm(
      ViewText("settings.node_relays.pending.decline_confirm_title"), invite->text,
      // The relay id, not the row: the list may be read again while the dialog is open.
      [this, relay_id = invite->relay_id](const bool ok) {
        if (!ok) {
          return;
        }
        auto decline = commands_.decline_relay_invite;
        Change(decline ? std::function<Roe<void>()>([decline, relay_id]() { return decline(relay_id); })
                       : std::function<Roe<void>()>(),
               ViewText("settings.node_relays.pending.declined"));
      },
      ViewText("settings.node_relays.pending.decline_confirm_ok"));
}

void SettingsNodeRelays::Price(const int index) {
  const NodeRelayRowView* row = RowAt(index);
  if (!row || !row->can_price || busy_) {
    return;
  }
  payment_.OpenPrice(row->relay_id, row->label);
}

void SettingsNodeRelays::Pay(const int index) {
  const NodeRelayRowView* row = RowAt(index);
  if (!row || !row->can_pay || busy_) {
    return;
  }
  payment_.OpenPay(row->relay_id, row->label);
}

void SettingsNodeRelays::PayInvite(const int index) {
  const PendingRelayInviteView* invite = PendingAt(index);
  if (!invite || busy_) {
    return;
  }
  // The price before Accept: the hub quotes on the invite it holds.
  payment_.OpenPay(invite->relay_id, invite->text);
}

void SettingsNodeRelays::Change(std::function<Roe<void>()> change, const std::string& done) {
  if (busy_) {
    return;
  }
  if (!change) {
    report_failure_(Error("Messaging is not ready"));
    return;
  }
  busy_ = true;
  model_.SetBusy(true);
  std::weak_ptr<bool> alive = alive_;
  AppRuntime::PostWorkerNormal([this, alive, change = std::move(change), done]() {
    Roe<void> changed = change();
    AppRuntime::PostUI([this, alive, changed = std::move(changed), done]() {
      if (auto live = alive.lock(); !live || !*live) {
        return;
      }
      busy_ = false;
      model_.SetBusy(false);
      if (refresh_) {
        refresh_();
      }
      if (!changed) {
        report_failure_(Error(NodeRelayFailureText(changed.error())));
        return;
      }
      UserFeedback::Ok(done);
    });
  });
}

} // namespace pp::dude::present
