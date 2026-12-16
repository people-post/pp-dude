#include "view/settings/CasLibraryModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

CasLibraryModel::CasLibraryModel(CasLibraryActions actions) : actions_(std::move(actions)) {}

void CasLibraryModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto row = ctor.RegisterStruct<Row>()) {
    row.RegisterMember("content_id_hex", &Row::content_id_hex);
    row.RegisterMember("title", &Row::title);
    row.RegisterMember("detail", &Row::detail);
    row.RegisterMember("realm_label", &Row::realm_label);
    row.RegisterMember("pin_label", &Row::pin_label);
    row.RegisterMember("can_share_publicly", &Row::can_share_publicly);
    row.RegisterMember("can_unpublish", &Row::can_unpublish);
    row.RegisterMember("can_copy_tip", &Row::can_copy_tip);
  }
  ctor.RegisterArray<std::vector<Row>>();
  ctor.Bind("cas_library_rows", &state_.rows);
  ctor.Bind("cas_library_empty_label", &state_.empty_label);
  ctor.BindEventCallback("set_cas_library_filter", DataEvent<std::string>([this](const std::string& filter) {
                           if (actions_.set_filter) {
                             actions_.set_filter(filter);
                           }
                         }));
  const auto call_index = [](const std::function<void(int)>& action) {
    return DataEvent<int>([&action](const int index) {
      if (action) {
        action(index);
      }
    });
  };
  ctor.BindEventCallback("share_cas_publicly", call_index(actions_.share_publicly));
  ctor.BindEventCallback("unpublish_cas", call_index(actions_.unpublish));
  ctor.BindEventCallback("copy_cas_tip", call_index(actions_.copy_tip));
  ctor.BindEventCallback("fetch_cas_tip", DataEvent<>([this]() {
                           if (actions_.fetch_tip) {
                             actions_.fetch_tip();
                           }
                         }));
}

void CasLibraryModel::Changed() {
  DataModelHost::Instance().Dirty("settings", "cas_library_rows");
  DataModelHost::Instance().Dirty("settings", "cas_library_empty_label");
}

} // namespace pp::dude::view
