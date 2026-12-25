#pragma once

#include "messaging/hub/MessagingContactsPorts.h"
#include "present/ChatPresenter.h"
#include "present/contacts/ContactsNotifyPorts.h"
#include "product/MessagingPeoplePickerPorts.h"
#include "view/shell/ShellFeedbackPorts.h"

#include <functional>
#include <optional>
#include <string>

namespace pp::dude::present {

/**
 * What a tap on someone in a group does, wherever they are shown: the group's member list, the group page's member
 * card, their avatar or name in the chat. Everyone goes to the person's page; whoever may manage them (the owner, an
 * admin for removals) finds the "Group admin" card at its bottom, and its actions (re-invite, make or remove an admin,
 * remove, the G020 6 bulk remedies) are here. The member list's rows are the people picker's; it is told when a
 * group's roster changed here (`changed`), to read its rows again.
 */
class GroupMemberActions {
public:
  /** The ports it reads, owned (and bound) by its holder; they outlive it. */
  struct Ports {
    const MessagingPeoplePickerPorts& picker;
    const MessagingContactsPorts& contacts;
    const ContactsNotifyPorts& notify;
    const ShellFeedbackPorts& feedback;
  };
  GroupMemberActions(Ports ports, std::function<void(const std::string& group_id)> changed);

  /** A tap on `row` of `group_id`, our role there `viewer_role`; our own row (`is_self`) does nothing. */
  void Tap(const GroupMemberRow& row, const std::string& group_id, MemberRole viewer_role, bool is_self);
  /** The same for `identity` on the roster of the group chat `thread_id` (the group page's member card). */
  void TapInChat(const std::string& thread_id, const std::string& identity);
  /**
   * A member's profile was just opened from the group chat `thread_id` (their avatar or name; `sender` a contact id
   * or an account id): when we may manage them, the profile gets the "Group admin" card.
   */
  void OfferAdminCardInChat(const std::string& thread_id, const std::string& sender);

  /** Our role in `group_id` from the ports (the roster's; Member when unknown). */
  MemberRole ViewerRoleIn(const std::string& group_id) const;
  GroupPreset PresetOf(const std::string& group_id) const;
  /** How many `account` removed who are still out (G020 6). */
  size_t RemovedByCount(const std::string& group_id, const std::string& account) const;
  /** The member's contact: by the roster's contact id, else by their account. */
  std::optional<Contact> ContactFor(const GroupRosterMember& member) const;

private:
  /** Someone on the roster of the group chat `thread_id`, found by `matches`, with what we know about them and us. */
  struct MemberInGroup {
    std::string group_id;
    GroupMemberRow row;
    /** Ours in the group: Owner when its recorded owner is us, else the roster's (an admin removes members). */
    MemberRole viewer_role = MemberRole::Member;
    GroupPreset preset = GroupPreset::Open;
    bool is_self = false;
  };
  std::optional<MemberInGroup> FindInChat(const std::string& thread_id,
                                          const std::function<bool(const GroupRosterMember&)>& matches) const;
  /** The card on the profile just opened for `row` (nothing when `tap` offers no admin action). */
  void OfferAdminCard(const GroupMemberTap& tap, const std::string& group_id, const GroupMemberRow& row);
  /** Their contact page, or the member page of someone who is not a contact. */
  void OpenProfile(const GroupMemberRow& row);
  void Reinvite(const std::string& group_id, const GroupMemberRow& row);
  /** Owner (G017): make `row` an admin, or a member again; the card on their page turns round. */
  void SetAdmin(const std::string& group_id, const GroupMemberRow& row, bool admin);
  /** Asks first; `removed` runs once the person is out (the owner's person page then closes). */
  void Remove(const std::string& group_id, const GroupMemberRow& row, std::function<void()> removed);
  /** G020 6: asks, then removes everyone `row` added who is ours to remove (owner, admins). */
  void RemoveEveryoneAddedBy(const std::string& group_id, const GroupMemberRow& row);
  /** G020 6: asks, then invites again everyone `row` removed (the owner). */
  void ReinviteEveryoneRemovedBy(const std::string& group_id, const GroupMemberRow& row);
  /** `group_id`'s roster changed here: the chat list, then the holder's rows. */
  void AfterChange(const std::string& group_id);
  std::string LocalIdentity() const;

  Ports ports_;
  std::function<void(const std::string& group_id)> changed_;
};

} // namespace pp::dude::present
