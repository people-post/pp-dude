#include "present/chat/GroupInfoSheet.h"
#include "view/ViewSystem.h"

#include "core/people/AvatarGlyph.h"
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** The group's rows change underneath the sheet (a member joins, a name changes): read again this often. */
constexpr auto kRereadEvery = std::chrono::seconds(1);

} // namespace

ChatHeaderSheet ChooseChatHeaderSheet(const bool compact, const bool group_chat) {
  return compact && group_chat ? ChatHeaderSheet::GroupInfo : ChatHeaderSheet::Menu;
}

bool GroupInfoSheet::Open(const std::string& thread_id) {
  if (!host_.GroupInfoCompact() || thread_id.empty()) {
    return false;
  }
  const GroupInfoScreen screen = host_.GroupInfoRead(thread_id);
  if (screen.thread_id.empty()) {
    return false;
  }
  if (IsOpen() && thread_id_ != thread_id) {
    Close();
  }
  thread_id_ = thread_id;
  Apply(screen);
  last_read_ = std::chrono::steady_clock::now();
  if (!IsOpen()) {
    PaneSpec spec;
    spec.key = "group_info";
    spec.page_sheet = true; // the sheets' one height, handle, centred title and grey X (Kenneth 2026-11-04)
    layer_id_ = host_.GroupInfoPushSheet(spec);
  }
  return IsOpen();
}

void GroupInfoSheet::Close() {
  const int layer_id = layer_id_;
  layer_id_ = -1;
  if (layer_id >= 0) {
    host_.GroupInfoCloseSheet(layer_id);
  }
}

void GroupInfoSheet::Refresh() {
  if (!IsOpen()) {
    return;
  }
  Apply(host_.GroupInfoRead(thread_id_));
}

void GroupInfoSheet::Tick(const std::string& active_thread_id, const std::chrono::steady_clock::time_point now) {
  if (!IsOpen()) {
    return;
  }
  if (!host_.GroupInfoSheetOpen(layer_id_)) {
    layer_id_ = -1; // closed by its X, the scrim or a swipe
    return;
  }
  if (active_thread_id != thread_id_) {
    Close(); // the chat was left (Exit group) or another opened (Message from a member): the sheets go with it
    return;
  }
  if (now - last_read_ >= kRereadEvery) {
    last_read_ = now;
    Refresh();
  }
}

void GroupInfoSheet::Apply(const GroupInfoScreen& screen) {
  if (screen.thread_id.empty()) {
    Close(); // no longer a group this device can show (the chat was closed)
    return;
  }
  if (screen == screen_ && !model_.state().title.empty()) {
    return;
  }
  screen_ = screen;
  const std::string count = std::to_string(screen.member_count);
  model_.state().title = screen.title.c_str();
  model_.state().dissolved = screen.dissolved;
  model_.state().count_label = screen.dissolved ? "" : ViewText("group_info.people", {{"count", count}}).c_str();
  model_.state().muted = screen.muted;
  model_.state().show_members = screen.show_members;
  model_.state().show_calls = screen.show_calls;
  model_.state().show_rename = screen.show_rename;
  model_.state().show_restore_name = screen.show_restore_name;
  model_.state().show_add_member = screen.show_add_member;
  model_.state().show_leave = screen.show_leave;
  model_.state().show_dissolve = screen.show_dissolve;
  model_.state().show_preset = screen.show_preset;
  model_.state().preset_editable = screen.preset_editable;
  model_.state().preset_label =
      ViewText(screen.preset == GroupPreset::Managed ? "group_info.preset_managed" : "group_info.preset_open").c_str();
  model_.state().members_label = ViewText("group_info.members", {{"count", count}}).c_str();
  model_.state().view_all_label = ViewText("group_info.view_all", {{"count", count}}).c_str();
  model_.state().members.clear();
  for (const GroupMemberRow& member : screen.preview) {
    GroupInfoMemberRow row;
    row.identity = member.identity.c_str();
    row.title = member.title.c_str();
    const AvatarGlyph glyph = MakeAvatarGlyph(member.title, member.stable_id);
    row.letter = glyph.letter.c_str();
    row.tone = glyph.tone;
    row.owner = member.is_owner;
    row.admin = member.is_admin;
    row.unreachable = member.unreachable;
    row.self = !screen.self_identity.empty() && member.identity == screen.self_identity;
    model_.state().members.push_back(std::move(row));
  }
  model_.state().show_invite_link = screen.show_invite_link;
  model_.state().show_links = screen.show_links;
  model_.state().links.clear();
  for (const GroupLinkListRow& link : screen.links) {
    model_.state().links.push_back({.link_id = link.link_id.c_str(),
                                    .label = link.label.c_str(),
                                    .detail = link.detail.c_str(),
                                    .can_revoke = link.can_revoke});
  }
  model_.DirtyAll();
}

void GroupInfoSheet::Call(const bool video) {
  if (IsOpen() && screen_.show_calls) {
    host_.GroupInfoCall(thread_id_, video);
  }
}

void GroupInfoSheet::Mute() {
  if (IsOpen()) {
    host_.GroupInfoMute(thread_id_, screen_.muted);
  }
}

void GroupInfoSheet::Rename() {
  if (IsOpen() && screen_.show_rename) {
    host_.GroupInfoRename(thread_id_, screen_.rename_for_everyone);
  }
}

void GroupInfoSheet::RestoreName() {
  if (IsOpen() && screen_.show_restore_name) {
    host_.GroupInfoRestoreName(thread_id_);
    Refresh();
  }
}

void GroupInfoSheet::ViewAll() {
  if (IsOpen() && screen_.show_members) {
    host_.GroupInfoViewAll(thread_id_);
  }
}

void GroupInfoSheet::AddMember() {
  if (IsOpen() && screen_.show_add_member) {
    host_.GroupInfoAddMember(thread_id_);
  }
}

void GroupInfoSheet::ChoosePreset() {
  if (IsOpen() && screen_.show_preset && screen_.preset_editable) {
    host_.GroupInfoChoosePreset(screen_.group_id, screen_.preset);
  }
}

void GroupInfoSheet::TapMember(const std::string& identity) {
  if (!IsOpen() || identity.empty() || identity == screen_.self_identity) {
    return; // our own row does nothing
  }
  host_.GroupInfoTapMember(thread_id_, identity);
}

void GroupInfoSheet::Leave() {
  if (IsOpen() && screen_.show_leave) {
    host_.GroupInfoLeave(thread_id_);
  }
}

void GroupInfoSheet::Dissolve() {
  if (IsOpen() && screen_.show_dissolve) {
    host_.GroupInfoDissolve(screen_.group_id);
  }
}

void GroupInfoSheet::InviteLink() {
  if (IsOpen() && screen_.show_invite_link) {
    host_.GroupInfoInviteLink(screen_.group_id);
  }
}

void GroupInfoSheet::RevokeLink(const std::string& link_id) {
  if (!IsOpen() || link_id.empty()) {
    return;
  }
  for (const GroupLinkListRow& link : screen_.links) {
    if (link.link_id == link_id && link.can_revoke) {
      host_.GroupInfoRevokeLink(screen_.group_id, link_id);
      return;
    }
  }
}

} // namespace pp::dude::present
