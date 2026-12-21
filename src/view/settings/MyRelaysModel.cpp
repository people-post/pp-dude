#include "view/settings/MyRelaysModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

MyRelaysModel::MyRelaysModel(MyRelaysActions actions) : actions_(std::move(actions)) {}

void MyRelaysModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("origin", &Row::origin);
    row.RegisterMember("label", &Row::label);
    row.RegisterMember("state", &Row::state);
    row.RegisterMember("state_kind", &Row::state_kind);
    row.RegisterMember("reach", &Row::reach);
    row.RegisterMember("reach_failed", &Row::reach_failed);
    row.RegisterMember("preferred", &Row::preferred);
    row.RegisterMember("can_make_preferred", &Row::can_make_preferred);
    row.RegisterMember("can_remove", &Row::can_remove);
    row.RegisterMember("has_link", &Row::has_link);
  }
  ctor.RegisterArray<std::vector<Row>>();
  ctor.Bind("my_relay_rows", &state_.rows);
  ctor.Bind("my_relays_shown", &state_.shown);
  ctor.Bind("my_relays_editable", &state_.editable);
  ctor.Bind("my_relays_can_add", &state_.can_add);
  ctor.Bind("my_relay_adding", &state_.adding);
  ctor.Bind("my_relay_can_scan", &state_.can_scan);
  ctor.Bind("my_relays_busy", &state_.busy);
  ctor.Bind("my_relay_draft", &state_.draft);
  ctor.Bind("my_relay_add_error", &state_.add_error);
  ctor.Bind("my_relays_org_mismatch", &state_.org_identity_mismatch);
  ctor.Bind("my_relays_delivery", &delivery_);
  ctor.Bind("my_relays_can_change_delivery", &state_.can_change_delivery);
  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  const auto call_index = [](const std::function<void(int)>& action) {
    return DataEvent<int>([&action](const int index) {
      if (action) {
        action(index);
      }
    });
  };
  ctor.BindEventCallback("start_add_my_relay", call(actions_.start_add));
  ctor.BindEventCallback("cancel_add_my_relay", call(actions_.cancel_add));
  ctor.BindEventCallback("add_my_relay", call(actions_.add));
  ctor.BindEventCallback("scan_my_relay_link", call(actions_.scan_link));
  ctor.BindEventCallback("make_relay_preferred", call_index(actions_.make_preferred));
  ctor.BindEventCallback("remove_my_relay", call_index(actions_.remove));
  ctor.BindEventCallback("copy_relay_link", call_index(actions_.copy_link));
  ctor.BindEventCallback("set_my_relays_delivery", DataEvent<std::string>([this](const std::string& mode) {
                           if (actions_.set_delivery) {
                             actions_.set_delivery(mode);
                           }
                         }));
}

void MyRelaysModel::Changed() {
  delivery_ = state_.delivery_all ? "all" : "first";
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field :
       {"my_relay_rows", "my_relays_shown", "my_relays_editable", "my_relays_can_add", "my_relay_adding",
        "my_relays_busy", "my_relay_draft", "my_relay_add_error", "my_relays_org_mismatch", "my_relay_can_scan",
        "my_relays_delivery", "my_relays_can_change_delivery"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pp::dude::view
