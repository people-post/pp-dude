#include "view/chat/GroupInfoModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>

namespace pp::dude::view {

namespace {
constexpr const char* kModel = "group_info";

template <typename F, typename... Args>
void Run(const F& action, Args&&... args) {
  if (action) {
    action(std::forward<Args>(args)...);
  }
}
} // namespace

bool GroupInfoModel::Register(ui::Context* context) {
  context_ = context;
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    if (auto row = ctor.RegisterStruct<GroupInfoMemberRow>()) {
      row.RegisterMember("identity", &GroupInfoMemberRow::identity);
      row.RegisterMember("title", &GroupInfoMemberRow::title);
      row.RegisterMember("letter", &GroupInfoMemberRow::letter);
      row.RegisterMember("tone", &GroupInfoMemberRow::tone);
      row.RegisterMember("owner", &GroupInfoMemberRow::owner);
      row.RegisterMember("admin", &GroupInfoMemberRow::admin);
      row.RegisterMember("unreachable", &GroupInfoMemberRow::unreachable);
      row.RegisterMember("self", &GroupInfoMemberRow::self);
    }
    ctor.RegisterArray<std::vector<GroupInfoMemberRow>>();
    if (auto link = ctor.RegisterStruct<GroupInfoLinkRow>()) {
      link.RegisterMember("link_id", &GroupInfoLinkRow::link_id);
      link.RegisterMember("label", &GroupInfoLinkRow::label);
      link.RegisterMember("detail", &GroupInfoLinkRow::detail);
      link.RegisterMember("can_revoke", &GroupInfoLinkRow::can_revoke);
    }
    ctor.RegisterArray<std::vector<GroupInfoLinkRow>>();
    ctor.Bind("title", &view_.title);
    ctor.Bind("count_label", &view_.count_label);
    ctor.Bind("dissolved", &view_.dissolved);
    ctor.Bind("muted", &view_.muted);
    ctor.Bind("show_members", &view_.show_members);
    ctor.Bind("show_calls", &view_.show_calls);
    ctor.Bind("show_rename", &view_.show_rename);
    ctor.Bind("show_rename_for_me", &view_.show_rename_for_me);
    ctor.Bind("show_restore_name", &view_.show_restore_name);
    ctor.Bind("show_add_member", &view_.show_add_member);
    ctor.Bind("show_leave", &view_.show_leave);
    ctor.Bind("show_dissolve", &view_.show_dissolve);
    ctor.Bind("show_preset", &view_.show_preset);
    ctor.Bind("preset_editable", &view_.preset_editable);
    ctor.Bind("preset_label", &view_.preset_label);
    ctor.Bind("members_label", &view_.members_label);
    ctor.Bind("view_all_label", &view_.view_all_label);
    ctor.Bind("members", &view_.members);
    ctor.Bind("show_invite_link", &view_.show_invite_link);
    ctor.Bind("show_links", &view_.show_links);
    ctor.Bind("links", &view_.links);
    ctor.BindEventCallback("group_info_voice", DataEvent([this] { Run(actions_.call, false); }));
    ctor.BindEventCallback("group_info_video", DataEvent([this] { Run(actions_.call, true); }));
    ctor.BindEventCallback("group_info_mute", DataEvent([this] { Run(actions_.mute); }));
    ctor.BindEventCallback("group_info_rename", DataEvent([this] { Run(actions_.rename); }));
    ctor.BindEventCallback("group_info_rename_for_me", DataEvent([this] { Run(actions_.rename_for_me); }));
    ctor.BindEventCallback("group_info_restore_name", DataEvent([this] { Run(actions_.restore_name); }));
    ctor.BindEventCallback("group_info_view_all", DataEvent([this] { Run(actions_.view_all); }));
    ctor.BindEventCallback("group_info_add_member", DataEvent([this] { Run(actions_.add_member); }));
    ctor.BindEventCallback("group_info_preset", DataEvent([this] { Run(actions_.choose_preset); }));
    ctor.BindEventCallback("group_info_member", DataEvent<std::string>([this](const std::string& identity) {
                             Run(actions_.tap_member, identity);
                           }));
    ctor.BindEventCallback("group_info_leave", DataEvent([this] { Run(actions_.leave); }));
    ctor.BindEventCallback("group_info_dissolve", DataEvent([this] { Run(actions_.dissolve); }));
    ctor.BindEventCallback("group_info_invite_link", DataEvent([this] { Run(actions_.invite_link); }));
    ctor.BindEventCallback("group_info_revoke_link", DataEvent<std::string>([this](const std::string& link_id) {
                             Run(actions_.revoke_link, link_id);
                           }));
  });
}

void GroupInfoModel::DirtyAll() {
  if (context_) {
    DataModelHost::Instance().DirtyAll(kModel);
  }
}

} // namespace pp::dude::view
