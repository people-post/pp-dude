#include "present/contacts/GroupMemberActions.h"

#include "common/Logger.h"
#include "present/types/Names.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

logging::Logger& Log() {
  static logging::Logger log = logging::getLogger("GroupMemberActions");
  return log;
}

} // namespace

GroupMemberActions::GroupMemberActions(Ports ports, std::function<void(const std::string& group_id)> changed)
    : ports_(ports), changed_(std::move(changed)) {}

void GroupMemberActions::Tap(const GroupMemberRow& row, const std::string& group_id, const MemberRole viewer_role,
                             const bool is_self) {
  const GroupMemberTap tap = DecideGroupMemberTap(row, is_self, viewer_role, PresetOf(group_id));
  if (tap.kind == GroupMemberTap::Kind::Nothing) {
    return;
  }
  // One decision in every layout (adaptive-layout DESIGN § 5): everyone, the owner too, goes to the profile (Kenneth
  // 2026-11-04); the owner's has the admin card at its bottom.
  OpenProfile(row);
  OfferAdminCard(tap, group_id, row);
}

void GroupMemberActions::TapInChat(const std::string& thread_id, const std::string& identity) {
  if (identity.empty()) {
    return;
  }
  const auto found =
      FindInChat(thread_id, [&identity](const GroupRosterMember& m) { return m.member_identity == identity; });
  if (found) {
    Tap(found->row, found->group_id, found->viewer_role, found->is_self);
  }
}

void GroupMemberActions::OfferAdminCardInChat(const std::string& thread_id, const std::string& sender) {
  if (sender.empty()) {
    return;
  }
  // The sender is the account id of someone who is not a contact, or the contact's id.
  const auto found = FindInChat(thread_id, [this, &sender](const GroupRosterMember& m) {
    if (m.member_identity == sender || (!m.contact_id.empty() && m.contact_id == sender)) {
      return true;
    }
    const std::optional<Contact> contact = ContactFor(m);
    return contact && contact->id == sender;
  });
  if (!found) {
    return;
  }
  OfferAdminCard(DecideGroupMemberTap(found->row, found->is_self, found->viewer_role, found->preset), found->group_id,
                 found->row);
}

MemberRole GroupMemberActions::ViewerRoleIn(const std::string& group_id) const {
  if (ports_.picker.local_group_role) {
    return ports_.picker.local_group_role(group_id).value_or(MemberRole::Member);
  }
  return MemberRole::Member;
}

GroupPreset GroupMemberActions::PresetOf(const std::string& group_id) const {
  return ports_.picker.group_preset ? ports_.picker.group_preset(group_id) : GroupPreset::Open;
}

size_t GroupMemberActions::RemovedByCount(const std::string& group_id, const std::string& account) const {
  return ports_.picker.accounts_removed_by ? ports_.picker.accounts_removed_by(group_id, account).size() : 0;
}

std::optional<Contact> GroupMemberActions::ContactFor(const GroupRosterMember& member) const {
  if (!member.contact_id.empty() && ports_.contacts.get_contact) {
    if (auto loaded = ports_.contacts.get_contact(member.contact_id); loaded && *loaded) {
      return **loaded;
    }
  }
  if (ports_.picker.find_contact_by_identity) {
    if (auto found = ports_.picker.find_contact_by_identity(member.member_identity, mesh::ContactIdKind::Account);
        found && *found) {
      return **found;
    }
  }
  return std::nullopt;
}

std::optional<GroupMemberActions::MemberInGroup> GroupMemberActions::FindInChat(
    const std::string& thread_id, const std::function<bool(const GroupRosterMember&)>& matches) const {
  const bool initialized = ports_.contacts.snapshot && ports_.contacts.snapshot().initialized;
  if (!initialized || !ports_.picker.get_thread || !ports_.picker.list_group_roster) {
    return std::nullopt;
  }
  auto thread = ports_.picker.get_thread(thread_id);
  if (!thread || !*thread || (*thread)->kind != ThreadKind::Group || !(*thread)->group_id) {
    return std::nullopt;
  }
  MemberInGroup found;
  found.group_id = *(*thread)->group_id;
  auto roster = ports_.picker.list_group_roster(found.group_id);
  if (!roster) {
    return std::nullopt;
  }
  const auto member = std::find_if(roster->begin(), roster->end(), matches);
  if (member == roster->end()) {
    return std::nullopt;
  }
  const std::string& identity = member->member_identity;
  if (ports_.picker.is_local_owner) {
    if (auto owner = ports_.picker.is_local_owner(found.group_id); owner && *owner) {
      found.viewer_role = MemberRole::Owner;
    }
  }
  if (found.viewer_role != MemberRole::Owner) {
    found.viewer_role = ViewerRoleIn(found.group_id);
  }
  found.preset = PresetOf(found.group_id);
  bool unreachable = false;
  if (ports_.picker.list_unreachable_members) {
    const std::vector<std::string> list = ports_.picker.list_unreachable_members(found.group_id);
    unreachable = std::find(list.begin(), list.end(), identity) != list.end();
  }
  const std::optional<Contact> contact = ContactFor(*member);
  const std::string nickname =
      !contact && ports_.picker.kept_card_nickname ? ports_.picker.kept_card_nickname(identity) : std::string();
  found.row = BuildGroupMemberRow(*member, contact, unreachable, nickname);
  std::vector<GroupMemberRow> one{found.row};
  FillGroupAccountability(
      one, *roster, [this, &found](const std::string& account) { return RemovedByCount(found.group_id, account); });
  found.row = std::move(one.front());
  found.is_self = identity == LocalIdentity() || identity == kLocalSelfContactId;
  return found;
}

void GroupMemberActions::OfferAdminCard(const GroupMemberTap& tap, const std::string& group_id,
                                        const GroupMemberRow& row) {
  if (group_id.empty() || !ports_.notify.set_group_admin) {
    return;
  }
  GroupAdminCard card;
  // The "In this group" row: their role, and who brought them in (the same words as the member list).
  card.role_text = ViewText(row.is_owner   ? "people_picker.badge_owner"
                            : row.is_admin ? "people_picker.badge_admin"
                                           : "contacts.group_role_member");
  if (!row.added_by.empty()) {
    card.role_text +=
        " · " + (row.added_by == LocalIdentity() ? ViewText("people_picker.added_by_you")
                                                 : ViewText("people_picker.added_by", {{"name", row.added_by_title}}));
  }
  for (const GroupMemberAction action : tap.admin_actions) {
    switch (action) {
      case GroupMemberAction::Reinvite:
        card.can_reinvite = true;
        card.reinvite = [this, group_id, row]() { Reinvite(group_id, row); };
        break;
      case GroupMemberAction::MakeAdmin:
      case GroupMemberAction::RemoveAdmin: {
        const bool admin = action == GroupMemberAction::MakeAdmin;
        card.can_set_admin = true;
        card.is_admin = !admin;
        card.set_admin = [this, group_id, row, admin]() { SetAdmin(group_id, row, admin); };
        break;
      }
      case GroupMemberAction::Remove:
        card.can_remove = true;
        card.remove = [this, group_id, row](std::function<void()> done) { Remove(group_id, row, std::move(done)); };
        break;
      case GroupMemberAction::RemoveEveryoneAdded:
        card.remove_added_label = ViewText("people_picker.remove_everyone_added", {{"name", row.title}});
        card.remove_added = [this, group_id, row]() { RemoveEveryoneAddedBy(group_id, row); };
        break;
      case GroupMemberAction::ReinviteEveryoneRemoved:
        card.reinvite_removed_label = ViewText("people_picker.reinvite_everyone_removed", {{"name", row.title}});
        card.reinvite_removed = [this, group_id, row]() { ReinviteEveryoneRemovedBy(group_id, row); };
        break;
    }
  }
  switch (tap.reinvite_note) {
    case GroupReinviteNote::NotJoined:
      card.reinvite_note = ViewText("contacts.group_admin.not_joined");
      break;
    case GroupReinviteNote::Unreachable:
      card.reinvite_note = ViewText("group_info.unreachable");
      break;
    case GroupReinviteNote::None:
      break;
  }
  ports_.notify.set_group_admin(std::move(card));
}

void GroupMemberActions::OpenProfile(const GroupMemberRow& row) {
  if (row.IsContact()) {
    if (ports_.notify.push_contact) {
      ports_.notify.push_contact(row.contact_id);
    }
    return;
  }
  if (ports_.notify.push_member) {
    ports_.notify.push_member(row.identity, row.title, std::string(), /*from_dm=*/false);
  }
}

void GroupMemberActions::Reinvite(const std::string& group_id, const GroupMemberRow& row) {
  if (group_id.empty() || !ports_.picker.invite_members_async) {
    return;
  }
  ports_.picker.invite_members_async(
      group_id, {row.contact_id}, [this, group_id, name = row.title](GroupInviteBatchResult result) {
        if (!result.failed.empty()) {
          Log().warning << "Group re-invite not sent: " << result.failed.front().second;
          if (ports_.feedback.show_toast) {
            ports_.feedback.show_toast(
                ViewText("people_picker.invite_partial", {{"ok", "0"}, {"failed", "1"}, {"names", name}}),
                ToastDuration::Long);
          }
          return;
        }
        if (changed_) {
          changed_(group_id); // the row says invited again
        }
      });
}

void GroupMemberActions::SetAdmin(const std::string& group_id, const GroupMemberRow& row, const bool admin) {
  if (group_id.empty() || !ports_.picker.set_member_role) {
    return;
  }
  if (auto set = ports_.picker.set_member_role(group_id, row.identity, admin ? MemberRole::Admin : MemberRole::Member);
      !set) {
    UserFeedback::Fail(set.error().message);
    return;
  }
  // The person's page keeps its card, now offering the other way round.
  GroupMemberRow updated = row;
  updated.is_admin = admin;
  OfferAdminCard(DecideGroupMemberTap(updated, false, MemberRole::Owner, PresetOf(group_id)), group_id, updated);
  AfterChange(group_id);
}

void GroupMemberActions::Remove(const std::string& group_id, const GroupMemberRow& row,
                                std::function<void()> removed) {
  if (!ports_.feedback.show_confirm_destructive) {
    return;
  }
  ports_.feedback.show_confirm_destructive(
      ViewText("chat.group.remove_member_title"), ViewText("chat.group.remove_member_confirm", {{"name", row.title}}),
      [this, group_id, identity = row.identity, removed = std::move(removed)](const bool ok) {
        if (!ok || group_id.empty() || !ports_.picker.remove_member_by_identity) {
          return;
        }
        if (auto out = ports_.picker.remove_member_by_identity(group_id, identity); !out) {
          UserFeedback::Fail(out.error().message);
          return;
        }
        AfterChange(group_id);
        if (removed) {
          removed();
        }
      },
      {});
}

void GroupMemberActions::RemoveEveryoneAddedBy(const std::string& group_id, const GroupMemberRow& row) {
  if (!ports_.feedback.show_confirm_destructive || !ports_.picker.remove_everyone_added_by) {
    return;
  }
  ports_.feedback.show_confirm_destructive(
      ViewText("people_picker.remove_everyone_added_title"),
      ViewText("people_picker.remove_everyone_added_confirm",
               {{"name", row.title}, {"count", std::to_string(row.added_count)}}),
      [this, group_id, identity = row.identity](const bool ok) {
        if (!ok) {
          return;
        }
        if (auto removed = ports_.picker.remove_everyone_added_by(group_id, identity); !removed) {
          UserFeedback::Fail(removed.error().message);
          return;
        }
        AfterChange(group_id);
      },
      ViewText("people_picker.remove_everyone_added_ok"));
}

void GroupMemberActions::ReinviteEveryoneRemovedBy(const std::string& group_id, const GroupMemberRow& row) {
  if (!ports_.feedback.show_confirm || !ports_.picker.reinvite_everyone_removed_by) {
    return;
  }
  ports_.feedback.show_confirm(
      ViewText("people_picker.reinvite_everyone_removed_title"),
      ViewText("people_picker.reinvite_everyone_removed_confirm",
               {{"name", row.title}, {"count", std::to_string(row.removed_count)}}),
      [this, group_id, identity = row.identity](const bool ok) {
        if (!ok) {
          return;
        }
        if (auto invited = ports_.picker.reinvite_everyone_removed_by(group_id, identity); !invited) {
          UserFeedback::Fail(invited.error().message);
          return;
        }
        AfterChange(group_id);
      },
      ViewText("people_picker.reinvite_everyone_removed_ok"));
}

void GroupMemberActions::AfterChange(const std::string& group_id) {
  if (ports_.contacts.notify_thread_changed) {
    ports_.contacts.notify_thread_changed();
  }
  if (changed_) {
    changed_(group_id);
  }
}

std::string GroupMemberActions::LocalIdentity() const {
  if (ports_.picker.local_account_identity) {
    if (auto identity = ports_.picker.local_account_identity()) {
      return *identity;
    }
  }
  return {};
}

} // namespace pp::dude::present
