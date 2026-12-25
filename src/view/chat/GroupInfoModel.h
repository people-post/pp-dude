#pragma once

#include <ui/base/Types.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::view {

/** One person on the sheet's member card, as the RML binds it. */
struct GroupInfoMemberRow {
  ui::String identity;
  ui::String title;
  ui::String letter;
  int tone = 0;
  bool owner = false;
  bool admin = false;
  bool unreachable = false;
  /** This device's own row: shown, not tappable. */
  bool self = false;
};

/** A live invite link on the sheet (G021, the owner and admins), as the RML binds it. */
struct GroupInfoLinkRow {
  ui::String link_id;
  ui::String label;
  ui::String detail;
  bool can_revoke = false;
};

/** What the sheet binds ("group_info" data model). */
struct GroupInfoView {
  ui::String title;
  /** "5 people" under the name; "" for a dissolved group. */
  ui::String count_label;
  bool dissolved = false;
  bool muted = false;
  bool show_members = false;
  bool show_calls = false;
  bool show_rename = false;
  bool show_rename_for_me = false;
  bool show_restore_name = false;
  bool show_add_member = false;
  bool show_leave = false;
  bool show_dissolve = false;
  /** G017: "Who can add people and rename" — its value, and whether we (the owner) switch it. */
  bool show_preset = false;
  bool preset_editable = false;
  ui::String preset_label;
  ui::String members_label;
  ui::String view_all_label;
  std::vector<GroupInfoMemberRow> members;
  /** G021: "Invite link…", and the group's live links (the owner and admins). */
  bool show_invite_link = false;
  bool show_links = false;
  std::vector<GroupInfoLinkRow> links;
};

/** The sheet's buttons. */
struct GroupInfoActions {
  std::function<void(bool video)> call;
  std::function<void()> mute;
  std::function<void()> rename;
  std::function<void()> rename_for_me;
  std::function<void()> restore_name;
  std::function<void()> view_all;
  std::function<void()> add_member;
  std::function<void()> choose_preset;
  std::function<void(const std::string& identity)> tap_member;
  std::function<void()> leave;
  std::function<void()> dissolve;
  std::function<void()> invite_link;
  std::function<void(const std::string& link_id)> revoke_link;
};

/** The "group_info" data model: the phone's group info page. UI thread. */
class GroupInfoModel {
public:
  explicit GroupInfoModel(GroupInfoActions actions) : actions_(std::move(actions)) {}

  bool Register(ui::Context* context);
  GroupInfoView& state() { return view_; }
  const GroupInfoView& state() const { return view_; }
  void DirtyAll();

private:
  GroupInfoActions actions_;
  ui::Context* context_ = nullptr;
  GroupInfoView view_;
};

} // namespace pp::dude::view
