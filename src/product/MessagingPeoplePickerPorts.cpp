#include "product/MessagingPeoplePickerPorts.h"

#include "messaging/hub/ConversationsHub.h"
#include "account/hub/KnownPeople.h"
#include "product/types/Names.h"
#include "core/directory/DirectoryWords.h"

namespace pp::dude::product {

namespace {

const char* const kGroupsClosed = "Messaging not ready";

/**
 * `step` with the groups' workflow while they are open (WithGroups: a sign-out or a discarded bring-up waits for it,
 * on whichever thread it runs); `when_closed` otherwise.
 */
template <typename Result, typename Step>
Result InGroups(ConversationsHub& hub, Result when_closed, Step step) {
  Result result = std::move(when_closed);
  (void)hub.WithGroups([&](GroupMembershipWorkflow& groups) { result = step(groups); });
  return result;
}

} // namespace

MessagingPeoplePickerPorts MakeMessagingPeoplePickerPorts(ConversationsHub& hub, KnownPeople& people) {
  MessagingPeoplePickerPorts ports;
  ports.get_thread = [&hub](const std::string& thread_id) { return hub.Store().GetThread(thread_id); };
  ports.list_group_roster = [&hub](const std::string& group_id) {
    return InGroups<Roe<std::vector<GroupRosterMember>>>(hub, Error(kGroupsClosed),
                                                         [&](auto& groups) { return groups.ListRoster(group_id); });
  };
  ports.local_account_identity = [&hub]() -> std::optional<std::string> {
    if (auto identity = hub.Identity().Get()) {
      if (!identity->account_id.empty()) {
        return identity->account_id;
      }
    }
    return std::nullopt;
  };
  ports.is_local_owner = [&hub](const std::string& group_id) {
    return InGroups<Roe<bool>>(hub, Error(kGroupsClosed), [&](auto& groups) { return groups.IsLocalOwner(group_id); });
  };
  ports.find_contact_by_identity = [&hub](const std::string& identity_value, const core::ContactIdKind kind) {
    return hub.Contacts().FindByIdentity(identity_value, kind);
  };
  ports.create_group = [&hub](const std::string& title, const std::vector<std::string>& member_contact_ids) {
    return hub.Inbox().CreateGroup(title, member_contact_ids);
  };
  ports.create_group_from_call = [&hub](const std::string& title, const std::string& call_id,
                                        const std::vector<std::string>& member_identities) -> Roe<Thread> {
    auto created = InGroups<Roe<Thread>>(hub, Error(kGroupsClosed), [&](auto& groups) {
      return groups.CreateGroupFromSession(title, call_id, member_identities);
    });
    if (!created) {
      return created.error();
    }
    return hub.Inbox().OpenThread(created->id);
  };
  ports.local_nickname = [&hub]() -> std::string {
    auto identity = hub.Identity().Get();
    return identity ? identity->nickname : std::string();
  };
  ports.list_unreachable_members = [&hub](const std::string& group_id) {
    return InGroups<std::vector<std::string>>(hub, {}, [&](auto& groups) { return groups.ListUnreachable(group_id); });
  };
  ports.list_invited_waiting = [&hub](const std::string& group_id) {
    return InGroups<std::vector<PendingGroupInvite>>(hub, {},
                                                     [&](auto& groups) { return groups.ListInvitedWaiting(group_id); });
  };
  ports.kept_card_nickname = [&people](const std::string& account_id) { return people.KeptCardNickname(account_id); };
  ports.remove_member_by_identity = [&hub](const std::string& group_id, const std::string& member_identity) {
    return InGroups<Roe<void>>(hub, Error(kGroupsClosed),
                               [&](auto& groups) { return groups.RemoveMemberByIdentity(group_id, member_identity); });
  };
  ports.local_group_role = [&hub](const std::string& group_id) {
    return InGroups<std::optional<MemberRole>>(hub, std::nullopt,
                                               [&](auto& groups) { return groups.LocalRole(group_id); });
  };
  ports.group_preset = [&hub](const std::string& group_id) {
    return InGroups<GroupPreset>(hub, GroupPreset::Open, [&](auto& groups) {
      return groups.GroupPresetOf(group_id).valueOr(GroupPreset::Open);
    });
  };
  ports.accounts_removed_by = [&hub](const std::string& group_id, const std::string& account) {
    return InGroups<std::vector<std::string>>(
        hub, {}, [&](auto& groups) { return groups.AccountsRemovedBy(group_id, account); });
  };
  ports.remove_everyone_added_by = [&hub](const std::string& group_id, const std::string& account) {
    return InGroups<Roe<size_t>>(hub, Error(kGroupsClosed),
                                 [&](auto& groups) { return groups.RemoveEveryoneAddedBy(group_id, account); });
  };
  ports.reinvite_everyone_removed_by = [&hub](const std::string& group_id, const std::string& account) {
    return InGroups<Roe<size_t>>(hub, Error(kGroupsClosed),
                                 [&](auto& groups) { return groups.ReinviteEveryoneRemovedBy(group_id, account); });
  };
  ports.set_member_role = [&hub](const std::string& group_id, const std::string& member_identity,
                                 const MemberRole role) {
    return InGroups<Roe<void>>(hub, Error(kGroupsClosed),
                               [&](auto& groups) { return groups.SetMemberRole(group_id, member_identity, role); });
  };
  ports.dispatch_action_async = [&hub](const std::string& payload_json,
                                       std::function<void(Roe<std::optional<std::string>>)> done) {
    hub.Actions().DispatchAsync(payload_json, std::move(done));
  };
  return ports;
}

} // namespace pp::dude::product
