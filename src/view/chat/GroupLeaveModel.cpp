#include "view/chat/GroupLeaveModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>

namespace pp::dude::view {

namespace {
constexpr const char* kModel = "group_leave";
} // namespace

bool GroupLeaveModel::Register(ui::Context* context) {
  context_ = context;
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    if (auto row = ctor.RegisterStruct<GroupLeaveRow>()) {
      row.RegisterMember("identity", &GroupLeaveRow::identity);
      row.RegisterMember("name", &GroupLeaveRow::name);
      row.RegisterMember("letter", &GroupLeaveRow::letter);
      row.RegisterMember("tone", &GroupLeaveRow::tone);
    }
    ctor.RegisterArray<std::vector<GroupLeaveRow>>();
    ctor.Bind("empty", &view_.empty);
    ctor.Bind("rows", &view_.rows);
    ctor.Bind("note", &view_.note);
    ctor.BindEventCallback("group_leave_pick", DataEvent<std::string>([this](const std::string& identity) {
                             if (actions_.pick) {
                               actions_.pick(identity);
                             }
                           }));
    ctor.BindEventCallback("group_leave_dissolve", DataEvent([this] {
                             if (actions_.dissolve) {
                               actions_.dissolve();
                             }
                           }));
  });
}

void GroupLeaveModel::DirtyAll() {
  if (context_) {
    DataModelHost::Instance().DirtyAll(kModel);
  }
}

} // namespace pp::dude::view
