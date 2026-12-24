#pragma once

#include "common/Module.h"
#include "present/ChatPresenter.h"
#include "messaging/hub/MessagingContactsPorts.h"
#include "product/MessagingPeoplePickerPorts.h"
#include "present/CallActionsPorts.h"
#include "present/ChatSessionPorts.h"
#include "present/contacts/ContactsNotifyPorts.h"
#include "present/contacts/PeoplePickerChoose.h"
#include "view/contacts/PeoplePickerModel.h"
#include "view/FlowCoordinatorPorts.h"
#include "view/PeoplePickerLogic.h"
#include "present/contacts/PeoplePickerSurfaceNotifyPorts.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellNavigationPorts.h"
#include "present/UnlockEnsurePorts.h"

#include <ui/base/Types.h>

#include <optional>
#include <string>
#include <unordered_map>
#include <map>
#include <unordered_set>
#include <vector>
#include "present/types/Names.h"

namespace ui {
class Context;
}

namespace pp::dude::present {

class PeoplePickerController : public Module {
public:
  PeoplePickerController();
  ~PeoplePickerController() override = default;

  /** App-owned instance; set via InstallInstance from Application. Static callbacks use Instance(). */
  static void InstallInstance(PeoplePickerController& controller);
  static void ClearInstance();
  static PeoplePickerController& Instance();

  void BindContactsPorts(MessagingContactsPorts ports);
  void BindPickerPorts(MessagingPeoplePickerPorts ports);
  void BindUnlockEnsure(UnlockEnsurePorts ports);
  void BindChatPorts(ChatSessionPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  void BindCallActions(CallActionsPorts ports);
  /** Shell navigation / layers. Clear via BindShellNavigation({}). */
  void BindShellNavigation(ShellNavigationPorts ports);
  /** Toast feedback. Clear via BindShellFeedback({}). */
  void BindShellFeedback(ShellFeedbackPorts ports);
  /** Push surface snapshot to app PeoplePickerShellBridge. */
  void BindSurfaceNotify(PeoplePickerSurfaceNotifyPorts ports);
  /** A member's profile (a page sheet on phones). Clear via BindContactsNotify({}). */
  void BindContactsNotify(ContactsNotifyPorts ports);

  using PickerRow = ::pp::dude::view::PeoplePickerRow;
  using PreviewItemRow = ::pp::dude::view::PeoplePickerPreviewItem;
  using MemberSummaryRow = ::pp::dude::view::PeoplePickerMemberRow;

  bool RegisterModel(ui::Context* context);

  /** Sessions + / Message a contact: 1→DM, 2+→group. */
  void OpenFree();

  /** From open DM: peer locked; create group when ≥1 extra selected. */
  void OpenFromDm(const std::string& locked_contact_id);

  /** OpenForGroupCall: optional Allow video checkbox, pre-checked to the caller's menu choice. */
  void OpenForGroupCall(const std::string& thread_id, bool video_allowed);

  /** Active call: invite additional contacts as guests. */
  void OpenForCallAddGuest(const std::string& call_id);

  /**
   * G022: "Make a group…" in the call `call_id`: everyone in it picked (each can be unticked), Next names the group
   * (a default from their names), Create makes it with us as owner and invites them.
   */
  void OpenForCallMakeGroup(const std::string& call_id);

  /**
   * The member list of the group chat `thread_id`; the owner adds, removes and re-invites from it. On phones it is a
   * page pushed over where the user is (the group's info, the chat), and so is its Add members, pushed over it.
   */
  void OpenForGroupMembers(const std::string& thread_id);

  /**
   * Add members to the group chat `thread_id` straight away (the group info page's "Add members"; a page pushed over it
   * on phones); closes when done.
   */
  void OpenForGroupAddMembers(const std::string& thread_id);

  /**
   * The shell popped people_picker page `page_id` (its back, a swipe, a tab switch, leaving for a chat): one of ours
   * goes; the last one popped, the picker is closed.
   */
  void OnPagePopped(int page_id);
  /**
   * People_picker page `page_id` is the top-most one again (ShellHost::SetOnPageShown: Add members popped, or its tab
   * shown again): the picker shows that page's group and list again.
   */
  void OnPageShown(int page_id);
  /** The stack bar's title for page `page_id` (ShellHost::SetEntryTitles): the top one's as shown, a covered one's by
   *  its mode. */
  std::string PageTitle(int page_id) const;
  /** The view of the page naming a new group (its pick's Next pushes it; its own key, the picker's model). */
  static constexpr const char* kNamePageKey = "people_picker_name";

  /** Someone tapped on the group info page's member card: the same as a tap in the member list. */
  void TapGroupMember(const std::string& thread_id, const std::string& identity);
  /**
   * A member's profile was just opened from the group chat `thread_id` (their avatar or name; `sender` a contact id or
   * an account id): if we own the group, the profile gets the "Group admin" card.
   */
  void OfferGroupAdmin(const std::string& thread_id, const std::string& sender);

  /**
   * Choose and return: lists `options.list()`, up to `options.max_targets` can be ticked, the button hands them back to
   * `done` (after the picker has closed). It invites, calls and creates nothing. `cancel` runs when the user closes the
   * picker without choosing; a Close() from the host runs neither.
   */
  void OpenForResult(PeoplePickerChooseOptions options, PeoplePickerChooseDone done, std::function<void()> cancel = {});

  /** Closes the picker when it is in choose-and-return mode (a lock, a sign-out); another mode's picker is left alone. */
  void CloseChooseTargets();
  /** The open "Forward to" strip gets its items again (thumbnails made after it opened); nothing when it is not open. */
  void UpdateChoosePreviewItems(const std::vector<ChoosePreviewItem>& items);

  void Close();

private:
  friend class PeoplePickerControllerTestAccess;

  /** `prepare` runs once the previous state is cleared and before the rows are made (a mode's own options). */
  void Open(PeoplePickerMode mode, std::unordered_set<std::string> locked_ids, std::function<void()> prepare = {});
  /** Choose and return: the rows are the options' list (by name when searched), the ticked ones kept. */
  void SyncChooseRows();
  void OnToggleChoose(const std::string& key);
  void OnChooseConfirm();
  void SyncRows();
  void SyncGroupCallRows();
  void SyncCallAddGuestRows();
  /** G022: the call's people but us, as account rows (they need not be contacts). */
  void SyncCallMakeGroupRows();
  /** Someone in a call by their account: their contact's name, the nickname on their card, else unnamed. */
  std::string CallMemberName(const std::string& identity) const;
  /** The name step's default for `ids` (accounts in CallMakeGroup; else the usual default). */
  std::string DefaultGroupTitleFor(const std::vector<std::string>& ids) const;
  /** The select step's title for the mode open. */
  std::string SelectStepTitle() const;
  void SyncGroupMemberRows();
  void SyncGroupAddRows();
  void OpenForGroupAddMember();
  void RefreshGroupAddLimit();
  std::optional<Contact> ContactForMember(const GroupRosterMember& member) const;
  void OnMemberTapped(const std::string& identity);
  /** Phones: everyone goes to the profile; the owner's has the "Group admin" card (DecideGroupMemberTap). */
  void ShowMemberTap(const GroupMemberRow& row, const std::string& group_id, MemberRole viewer_role, bool is_self);
  /** The owner's card on the profile just opened for `row` (nothing when `tap` offers no admin action). */
  void OfferAdminCard(const GroupMemberTap& tap, const std::string& group_id, const GroupMemberRow& row);
  /** Someone on the roster of the group chat `thread_id`, found by `matches`, with what we know about them and us. */
  struct MemberInGroup {
    std::string group_id;
    GroupMemberRow row;
    /** Ours in the group: Owner when its recorded owner is us, else the roster's (an admin removes members). */
    MemberRole viewer_role = MemberRole::Member;
    GroupPreset preset = GroupPreset::Open;
    bool is_self = false;
  };
  std::optional<MemberInGroup> FindMemberInGroup(const std::string& thread_id,
                                                 const std::function<bool(const GroupRosterMember&)>& matches) const;
  /** The member's profile pushed over the list (their contact page, or its member state). */
  void OpenMemberProfile(const GroupMemberRow& row);
  void ReinviteMember(const std::string& group_id, const GroupMemberRow& row);
  /** Asks first; `removed` runs once the person is out (the owner's person page then closes). */
  void RemoveMember(const std::string& group_id, const GroupMemberRow& row, std::function<void()> removed = {});
  /** Owner (G017): make `row` an admin, or a member again; a toast says which, the rows refresh. */
  void SetMemberAdmin(const std::string& group_id, const GroupMemberRow& row, bool admin);
  /** G020 6: asks, then removes everyone `row` added who is ours to remove (owner, admins). */
  void RemoveEveryoneAddedBy(const std::string& group_id, const GroupMemberRow& row);
  /** G020 6: asks, then invites again everyone `row` removed (the owner). */
  void ReinviteEveryoneRemovedBy(const std::string& group_id, const GroupMemberRow& row);
  /** Our role and the preset in `group_id`, from the ports (Owner when we are its recorded owner). */
  MemberRole ViewerRoleIn(const std::string& group_id) const;
  GroupPreset PresetOf(const std::string& group_id) const;
  /** How many `account` removed who are still out (G020 6). */
  size_t RemovedByCount(const std::string& group_id, const std::string& account) const;
  /** After a change to `group_id`'s roster here: the chat list, and the member list when it shows that group. */
  void AfterGroupChange(const std::string& group_id);
  void OnInviteMembers();
  void OnInviteFinished(uint64_t batch, const std::string& group_id,
                        const std::unordered_map<std::string, std::string>& names,
                        const GroupInviteBatchResult& result);
  void UpdateCta();
  void DirtyAll();
  void OnToggleContact(const std::string& contact_id);
  void OnSearchChanged();
  void OnConfirm();
  void OnCancel();
  void OnCreateGroup();
  void OnStartCall();
  /** A new group's pick (Free, FromDm, CallMakeGroup): a page pushed over where the user is, in every layout. */
  void PresentPickPage();
  /** Next on that pick: the page naming the group, pushed over it, with these people. */
  void PushNamePage(const std::vector<std::string>& member_contact_ids);
  /** The direct message or the new group `thread_id` opens by its route; the picker and the sheets over each other go. */
  void FinishOpenThread(const std::string& thread_id);
  void StartDirectMessage(const std::string& contact_id);
  void CreateGroupWithTitle(const std::vector<std::string>& member_contact_ids, std::string title);
  void ResetState();
  /** Closes Add members and returns to the member list it was opened from. */
  void CloseAddMembers();
  void OnFlowDismissed();
  void RegisterFlow();
  /** A task's picker (Forward to, a call's people) as a page sheet on phones (a centred panel on the desktop). */
  void PushSheet(PaneSpec spec);
  /** The member list's state for the group in group_thread_id_ / group_id_ (its rows, no checks, no button). */
  void EnterGroupMembers();
  /** Add members' state for that group (its rows, checks, the add button). */
  void EnterGroupAddMember();
  /** The group's member list or its Add members comes up: a page pushed on phones, else the centred panel. */
  void PresentGroupPage();
  /** Open as a sheet or a panel (layer_id_), or as pages (page_ids_). */
  bool Shown() const { return layer_id_ >= 0 || !page_ids_.empty(); }
  std::vector<std::string> SelectedContactIds() const;
  std::vector<std::string> SelectedInviteIdentities() const;
  int FreeSelectedCount() const;
  std::string TitleForContactId(const std::string& contact_id) const;
  std::string TrimTitle(std::string title) const;
  PeoplePickerSurfaceSnapshot BuildSurfaceSnapshot() const;
  void NotifySurfaceChanged();
  void ShowToast(const std::string& message, ToastDuration duration = ToastDuration::Short);
  bool MessagingInitialized() const;
  bool MessagingReady() const;

  int layer_id_ = -1;
  /**
   * The picker's pushed pages (their page ids), bottom first: the group's member list and its Add members, or a new
   * group's pick and the page naming it.
   */
  std::vector<int> page_ids_;
  /** The page naming a new group, while it is pushed. */
  int name_page_id_ = -1;
  /** What each of those pages shows: its list and its group (projects/nav-stacks NV005). */
  struct GroupPage {
    PeoplePickerMode mode = PeoplePickerMode::GroupMembers;
    std::string group_id;
    std::string thread_id;
  };
  std::map<int, GroupPage> group_pages_;
  PeoplePickerMode mode_ = PeoplePickerMode::Free;
  std::unordered_set<std::string> locked_ids_;
  std::unordered_set<std::string> selected_ids_;
  std::vector<std::string> pending_member_ids_;
  // ChooseTargets
  PeoplePickerChooseOptions choose_options_;
  PeoplePickerChooseDone choose_done_;
  std::function<void()> choose_cancel_;
  std::vector<ForwardTarget> choose_all_;
  MessagingContactsPorts contacts_ports_;
  MessagingPeoplePickerPorts picker_ports_;
  UnlockEnsurePorts unlock_ensure_;
  FlowCoordinatorPorts flow_coordinator_;
  CallActionsPorts call_actions_;
  ChatSessionPorts chat_ports_;
  ShellNavigationPorts shell_navigation_;
  ShellFeedbackPorts shell_feedback_;
  PeoplePickerSurfaceNotifyPorts surface_notify_;
  ContactsNotifyPorts contacts_notify_;
  std::string call_thread_id_;
  std::string call_id_;
  std::unordered_map<std::string, std::string> identity_for_contact_;
  // GroupMembers / GroupAddMember
  std::string group_id_;
  std::string group_thread_id_;
  bool group_is_owner_ = false;
  /** Our role in the group listed (Owner when we are its recorded owner). */
  MemberRole group_viewer_role_ = MemberRole::Member;
  /** The listed group's preset (G017): who may invite. */
  GroupPreset group_preset_ = GroupPreset::Open;
  /** This account, on the member list (its own row is not tappable). */
  std::string local_identity_;
  bool group_sending_ = false;
  /** The latest invite batch; an older one finishing does not end the current send. */
  uint64_t invite_batch_ = 0;
  int group_roster_count_ = 0;
  /** Add members was opened from the member list (its Cancel / Invite go back there), not over the group info. */
  bool add_returns_to_list_ = true;
  std::unordered_map<std::string, GroupMemberRow> member_rows_;

  /** The picker as the people_picker model shows it; the step and the ticks are read back from it. */
  PeoplePickerModel model_{PeoplePickerActions{
      .tap_row =
          [this](const std::string& id, const MenuAnchor /*at*/) {
            if (mode_ == PeoplePickerMode::GroupMembers) {
              OnMemberTapped(id);
              return;
            }
            OnToggleContact(id);
          },
      .search_changed = [this]() { OnSearchChanged(); },
      .confirm = [this]() { OnConfirm(); },
      .cancel = [this]() { OnCancel(); },
      .create_group = [this]() { OnCreateGroup(); },
      .add_members = [this]() { OpenForGroupAddMember(); },
  }};
  ::pp::dude::view::PeoplePickerState& view() { return model_.state(); }
  const ::pp::dude::view::PeoplePickerState& view() const { return model_.state(); }

  static PeoplePickerController* installed_instance_;
};

} // namespace pp::dude::present
