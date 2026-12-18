#include "view/settings/NodeRelaysModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

NodeRelaysModel::NodeRelaysModel(NodeRelaysActions actions) : actions_(std::move(actions)) {}

void NodeRelaysModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto invitee = ctor.RegisterStruct<Invitee>()) {
    invitee.RegisterMember("text", &Invitee::text);
    invitee.RegisterMember("can_revoke", &Invitee::can_revoke);
  }
  ctor.RegisterArray<std::vector<Invitee>>(); // before the row that holds them
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("label", &Row::label);
    row.RegisterMember("state", &Row::state);
    row.RegisterMember("state_kind", &Row::state_kind);
    row.RegisterMember("reach", &Row::reach);
    row.RegisterMember("reach_failed", &Row::reach_failed);
    row.RegisterMember("can_remove", &Row::can_remove);
    row.RegisterMember("can_invite", &Row::can_invite);
    row.RegisterMember("can_price", &Row::can_price);
    row.RegisterMember("can_pay", &Row::can_pay);
    row.RegisterMember("invitees", &Row::invitees);
  }
  ctor.RegisterArray<std::vector<Row>>();
  if (auto pending = ctor.RegisterStruct<Pending>()) {
    pending.RegisterMember("text", &Pending::text);
    pending.RegisterMember("until", &Pending::until);
  }
  ctor.RegisterArray<std::vector<Pending>>();
  ctor.Bind("node_relay_invites", &pending_);
  ctor.Bind("node_relay_invites_can_answer", &can_answer_);
  ctor.Bind("node_relay_invites_can_pay", &can_pay_invites_);
  ctor.Bind("node_relay_rows", &rows_);
  ctor.Bind("node_relays_shown", &shown_);
  ctor.Bind("node_relays_delivery", &delivery_);
  ctor.Bind("node_relays_can_change_delivery", &can_change_delivery_);
  ctor.Bind("node_relays_busy", &busy_);
  ctor.Bind("node_relays_key_no_backup", &key_without_backup_);
  ctor.BindEventCallback("remove_node_relay", DataEvent<int>([this](const int index) {
                           if (actions_.remove) {
                             actions_.remove(index);
                           }
                         }));
  ctor.BindEventCallback("set_relay_delivery", DataEvent<std::string>([this](const std::string& mode) {
                           if (actions_.set_delivery) {
                             actions_.set_delivery(mode);
                           }
                         }));
  ctor.BindEventCallback("revoke_node_relay_invite", DataEvent<int, int>([this](const int relay, const int invitee) {
                           if (actions_.revoke) {
                             actions_.revoke(relay, invitee);
                           }
                         }));
  ctor.BindEventCallback("invite_to_node_relay", DataEvent<int>([this](const int index) {
                           if (actions_.invite) {
                             actions_.invite(index);
                           }
                         }));
  ctor.BindEventCallback("accept_relay_invite", DataEvent<int>([this](const int index) {
                           if (actions_.accept) {
                             actions_.accept(index);
                           }
                         }));
  ctor.BindEventCallback("decline_relay_invite", DataEvent<int>([this](const int index) {
                           if (actions_.decline) {
                             actions_.decline(index);
                           }
                         }));
  ctor.BindEventCallback("price_node_relay", DataEvent<int>([this](const int index) {
                           if (actions_.price) {
                             actions_.price(index);
                           }
                         }));
  ctor.BindEventCallback("pay_node_relay", DataEvent<int>([this](const int index) {
                           if (actions_.pay) {
                             actions_.pay(index);
                           }
                         }));
  ctor.BindEventCallback("pay_relay_invite", DataEvent<int>([this](const int index) {
                           if (actions_.pay_invite) {
                             actions_.pay_invite(index);
                           }
                         }));
}

void NodeRelaysModel::Show(Shown shown) {
  shown_ = shown.shown;
  rows_ = std::move(shown.rows);
  delivery_ = shown.delivery_all ? "all" : "first";
  can_change_delivery_ = shown.can_change_delivery;
  key_without_backup_ = shown.key_without_backup;
  pending_ = std::move(shown.pending);
  can_answer_ = shown.can_answer;
  can_pay_invites_ = shown.can_pay_invites;
  DirtyAll();
}

void NodeRelaysModel::SetBusy(const bool busy) {
  busy_ = busy;
  DirtyAll();
}

void NodeRelaysModel::DirtyAll() {
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field : {"node_relay_rows", "node_relays_shown", "node_relays_delivery",
                            "node_relays_can_change_delivery", "node_relays_busy", "node_relays_key_no_backup",
                            "node_relay_invites", "node_relay_invites_can_answer", "node_relay_invites_can_pay"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pp::dude::view
