#include "view/settings/OwnDevicesModel.h"

#include "view/DataEvent.h"
#include "view/RmlVariantHelpers.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

OwnDevicesModel::OwnDevicesModel(OwnDevicesActions actions) : actions_(std::move(actions)) {}

void OwnDevicesModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("peer_id", &Row::peer_id);
    row.RegisterMember("name", &Row::name);
    row.RegisterMember("is_this_device", &Row::is_this_device);
    row.RegisterMember("is_main", &Row::is_main);
    row.RegisterMember("can_manage", &Row::can_manage);
  }
  ctor.RegisterArray<std::vector<Row>>();
  ctor.Bind("own_device_rows", &state_.rows);
  ctor.Bind("own_devices_shown", &state_.shown);
  ctor.Bind("own_devices_signed_out", &state_.signed_out);
  ctor.Bind("own_devices_not_main", &state_.not_main);
  ctor.Bind("own_has_other_devices", &state_.has_others);
  ctor.Bind("own_main_note", &state_.main_note);
  ctor.Bind("own_list_getting", &state_.list_getting);
  ctor.Bind("own_list_missing", &state_.list_missing);
  ctor.BindEventCallback("start_new_device_list", DataEvent<>([this]() {
                           if (actions_.start_new_list) {
                             actions_.start_new_list();
                           }
                         }));
  const auto call_index = [](const std::function<void(int)>& action) {
    return DataEvent<int>([&action](const int index) {
      if (action) {
        action(index);
      }
    });
  };
  ctor.BindEventCallback("remove_own_device", call_index(actions_.remove));
  ctor.BindEventCallback("make_main_device", call_index(actions_.make_main));
  ctor.BindEventCallback("rename_own_device", call_index(actions_.rename));
  ctor.BindEventCallback(
      "open_own_device_actions", [this](ui::DataModelHandle /*model*/, ui::Event& ev, const ui::VariantList& args) {
        const auto index = EventArgAsInt(args, 0);
        if (!index || !actions_.device_sheet) {
          return;
        }
        OwnDeviceSheet sheet = actions_.device_sheet(*index);
        if (sheet.actions.empty()) {
          return;
        }
        ContextMenuHost::Instance().ShowActions(MenuPositionBelowEvent(ev), std::move(sheet.actions), {}, sheet.title);
      });
}

void OwnDevicesModel::Changed() {
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field : {"own_main_note", "own_device_rows", "own_devices_shown", "own_devices_signed_out",
                            "own_devices_not_main", "own_has_other_devices", "own_list_getting", "own_list_missing"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pp::dude::view
