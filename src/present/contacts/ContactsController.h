#pragma once

#include <memory>

#include "common/Lifetime.h"
#include "common/Module.h"
#include "messaging/hub/MessagingContactsPorts.h"
#include "present/CallActionsPorts.h"
#include "present/ChatSessionPorts.h"
#include "view/FlowCoordinatorPorts.h"
#include "present/contacts/ContactsAccountPorts.h"
#include "present/contacts/ContactsNotifyPorts.h"
#include "present/contacts/ContactsSurfaceNotifyPorts.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellNavigationPorts.h"
#include "present/UnlockEnsurePorts.h"
#include "present/scan/ScanPorts.h"
#include "view/ContextMenuHost.h"
#include "view/contacts/ContactsModel.h"
#include "present/AccountInvite.h"

#include <ui/base/Types.h>

#include "platform/PlatformShare.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "present/types/Names.h"
#include "core/directory/DirectoryWords.h"

namespace pp::dude::config {
class SessionStore;
} // namespace pp::dude::config

namespace ui {
class Context;
}

namespace pp::dude::present {

/**
 * The pill after the remark auto-saved (Kenneth 2026-11-04: "保存成功……保存不成功，都给他个提示"): once per edit, not
 * per keystroke. A save that changed the remark is announced when the field is left or the page goes (Take); a failed
 * one at once, by the caller.
 */
class RemarkSaveNotice {
public:
  /** A save of the contact page ended; `remark_changed`: it changed the stored remark. */
  void OnSaved(bool remark_changed, bool ok) {
    if (remark_changed) {
      saved_ = ok;
    }
  }
  /** The field was left or the page goes: the key of the pill to show now ("" for none); only once per edit. */
  std::string Take() { return std::exchange(saved_, false) ? "contacts.remark.saved" : std::string(); }

private:
  bool saved_ = false;
};

class ContactsController : public Module, private ::pp::dude::view::ContactsActions {
public:
  ContactsController();
  ~ContactsController() override { *alive_ = false; }

  /** App-owned instance; set via InstallInstance from Application. Static callbacks use Instance(). */
  static void InstallInstance(ContactsController& controller);
  static void ClearInstance();
  static ContactsController& Instance();

  void BindContactsPorts(MessagingContactsPorts ports);
  /** "Add contact" by Account ID, nickname or pasted invite (the prompt's answer; public for the tests). */
  void AddContactByQuery(const std::string& query);
  void BindUnlockEnsure(UnlockEnsurePorts ports);
  void BindChatPorts(ChatSessionPorts ports);
  void BindShellNavigation(ShellNavigationPorts ports);
  void BindShellFeedback(ShellFeedbackPorts ports);
  /** The New chat sheet tells the flow coordinator it is open, so a scrim tap, X or swipe-down reaches it. */
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  /** Push surface snapshot to composition-root bridge. Clear via BindSurfaceNotify({}). */
  void BindSurfaceNotify(ContactsSurfaceNotifyPorts ports);
  void BindScanPorts(ScanPorts ports);
  /**
   * G021: a scanned or pasted invite link (`pp://join/…`) goes to the chats' join prompt, which returns true when the
   * text is one; anything else stays a contact locator's business here.
   */
  void BindGroupJoinOffer(std::function<bool(const std::string& text)> offer) { offer_group_join_ = std::move(offer); }
  /**
   * The Scan beside Me: a scanned relay's link goes to where relays are added (own-node-screens ON003), which returns
   * true when the text is one; anything else stays here.
   */
  void BindRelayLinkOffer(std::function<bool(const std::string& text)> offer) { offer_relay_link_ = std::move(offer); }
  void BindAccountPorts(ContactsAccountPorts ports);
  /** Calls: `start_call` and `peer_calls_ready` (the chat header's own call-button condition). */
  void BindCallActions(CallActionsPorts ports);
  /** Block someone who is not a contact (saves them as a blocked contact; their id back): the chat's stranger block. */
  void BindStrangerBlocker(std::function<Roe<std::string>(const std::string& account_id)> block) {
    block_stranger_ = std::move(block);
  }
  /** Add someone who is not a contact from the chat's local directory copy; the new contact's id (or why not). */
  void BindStrangerAdder(std::function<Roe<std::string>(const std::string& account_id)> add) {
    add_stranger_ = std::move(add);
  }
  /** Whether a person receives on a node (NodeUsers): the small mark on their avatar, on the list and the page. */
  void BindNodeUsers(std::function<bool(const std::string& account_id)> uses_node) {
    uses_node_ = std::move(uses_node);
  }
  /** The contact page's photo opens in the picture viewer (`path`: the photo's local file; `name`: the page's title). */
  void BindProfilePhotoViewer(std::function<void(const std::string& path, const std::string& name)> open) {
    open_profile_photo_ = std::move(open);
  }
  /** Where the stars ("常用联系人") are kept: the profile's preferences (device-only). */
  void BindSessionStore(SessionStore* store);

  using ContactListRow = ::pp::dude::view::ContactListRow;
  using GroupListRow = ::pp::dude::view::GroupListRow;
  using NewChatSectionRow = ::pp::dude::view::NewChatSectionRow;
  using IndexLetterRow = ::pp::dude::view::IndexLetterRow;
  using AddHitRow = ::pp::dude::view::AddHitRow;
  using ContactIdentityRow = ::pp::dude::view::ContactIdentityRow;
  using ContactThreadRow = ::pp::dude::view::ContactThreadRow;
  using ContactDetail = ::pp::dude::view::ContactDetail;

  bool RegisterModel(ui::Context* context) { return model_.RegisterModel(context); }
  /** The list is shown (the wide layout's Contacts tab, or its page pushed on a phone): read afresh, search cleared. */
  void OnNavTabActivated();
  /**
   * Shows Contacts (an invite, a code, "Contacts" elsewhere): the wide layout's tab, or on phones its page pushed on the
   * shown tab's stack (projects/nav-stacks NV006), unless it is that stack's top page already.
   */
  void ShowContacts();
  /** The shell popped a Contacts page (ShellHost::SetOnTransientPopped). */
  void OnContactsPagePopped(int page_id);
  /** A Contacts page is pushed (phones), on any tab's stack. */
  bool ContactsPageOpen() const { return !contacts_page_ids_.empty(); }
  /** The layout changed: the views are mounted again (the shell keeps the pages). */
  void OnLayoutChanged();
  /** A contacts page the shell pushed itself (a layout change from the Contacts tab) is this list's too. */
  void OnContactsPageShown(int page_id);
  /** Reload list from store (e.g. after AI add_contact while tab is open). */
  void Refresh();
  /**
   * The address book changed (ConversationsHub::SetOnContactsChanged, posted to the UI thread): every list of people
   * is read again, so the page on screen and the ones under it show the change without a tap or a page change.
   */
  void OnContactsChanged();
  /** An imported account's first sync is running / late (AccountSyncState): the empty list shows it, not "No contacts yet". */
  void SetAccountSync(bool syncing, bool delayed);
  /** Me → About → "Show advanced settings": ids, addresses and fingerprints in the contact detail. */
  void SetShowAdvanced(bool advanced);
  void Tick();
  /** The window changed size (a rotation): the QR page, when up, redraws the code at the size that now fits. */
  void OnViewportResized();
  void FlushPending();
  /**
   * The contact page's / a list row's voice or video call: opens (or finds) the chat with `contact_id` and calls from
   * it, as the chat's call button does. Never reads the selected contact: the caller says whose it is. Says why (a
   * pill) when the person is blocked, cannot be reached yet, or this device is not connected yet.
   */
  void OnCallContact(const std::string& contact_id, bool video) override;
  /** A person who is not a contact, on the member page: asks, saves them as a blocked contact, shows their page. */
  void OnBlockMember() override;
  /** The page that is showing (tests read it to see that a swiped row never replaces it). */
  const ContactDetail& Selected() const { return view().selected; }
  /** Add on a member page opened from a 1:1 chat: the chat menu's own add (local directory copy, the chat is adopted). */
  void OnAddMemberFromChat();
  /** Add on a page opened from a contact card: the contact is made from the card it carries. */
  void OnAddMemberFromCard();
  /**
   * A button of a swiped contact row on the phone New chat page (`action`: info, voice, video, more): that contact's page,
   * a voice or video call, or the More sheet (block / unblock, remove). Every one works on `contact_id`, not on the
   * selected contact.
   */
  void OnNewChatSwipeAction(const std::string& contact_id, const std::string& action);
  /**
   * The More sheet of a swiped New chat row: Block (red) or, for a blocked contact, Unblock; and Remove contact (red).
   * Each runs the usual confirm and result pill on `contact_id`, then the New chat list is read again. Empty when there
   * is no such contact.
   */
  std::vector<ContextMenuAction> NewChatMoreActions(const std::string& contact_id, std::string* title_out = nullptr);
  /** The wide Contacts list's hover buttons: the New chat row's swipe actions ("info", "voice", "video", "more"). */
  void OnContactRowAction(const std::string& contact_id, const std::string& action, const MenuAnchor& at) override;
  /** The right-click menu of a wide Contacts row: Info, Voice call, Video call, then More's Block / Remove. */
  std::vector<ContextMenuAction> ContactRowMenuActions(const std::string& contact_id);
  /** The contact ids the New chat list shows now, in order (what its rows are built from). */
  std::vector<std::string> NewChatRowIds() const;
  void OnSelectContact(const std::string& contact_id) override;
  /** A group member who is not a contact: their page in its member state, pushed like a contact's page. */
  void OnShowMember(const std::string& account_id, const std::string& name, const std::string& icon_src,
                    bool from_dm = false);
  /**
   * Phones, from where the user is (a chat's title or a sender, a group's info page, its member list): the contact's
   * page pushed over it (no tab or chat changes); its back returns there. A contact page it covers keeps its own person,
   * shown again on the way back. Elsewhere (the desktop) OnSelectContact.
   */
  void OnPushContact(const std::string& contact_id);
  /** The same for a group member who is not a contact (its member state); elsewhere OnShowMember. */
  void OnPushMember(const std::string& account_id, const std::string& name, const std::string& icon_src,
                    bool from_dm = false);
  /**
   * A tap on a contact card of someone who is not a contact: their page in its member state (as OnPushMember),
   * carrying the card; Add makes the contact from it, with no directory involved. `same_name_contact` (a saved
   * contact's name, or empty) turns on the "you already have someone with this name" line.
   */
  void OnPushCard(const std::string& account_id, const ChatContactCardFields& card,
                  const std::string& same_name_contact);
  /** A peer's photo arrived: an open member state shows the new one (`icon_for(account id)` is its photo path). */
  void RefreshMemberIcon(const std::function<std::string(const std::string&)>& icon_for);
  /** A contact page is pushed (phones), wherever it was opened from. */
  bool DetailPageOpen() const { return !detail_page_ids_.empty(); }
  /**
   * The stack bar's title for this controller's page `page_id` with view `key` (ShellHost::SetEntryTitles,
   * projects/nav-stacks NV004): a contact page's person (a covered one's as it was covered), else the page's name.
   */
  std::string PageTitle(const std::string& key, int page_id) const;
  /** The Add contact page is open (a transient page on phones, a page sheet elsewhere). */
  bool AddContactPageOpen() const { return add_open_; }
  /** Adds the person a directory hit names as a contact and shows their page (what a picked search result does). */
  void AddContactFromHit(const core::DirectoryHit& hit);
  /** The page's search field changed to `query` (what the field's change event does). Exposed for tests. */
  void TypeInAddContact(const std::string& query);
  /** The Add contact page's search is waiting or in flight / came back empty. Exposed for tests. */
  bool AddSearching() const { return view().add_searching; }
  bool AddNoResults() const { return view().add_no_results; }
  /**
   * The group owner's "Group admin" card at the bottom of the person's page just opened from that group (phones);
   * opening any page clears it. Remove closes the sheet once the person is out.
   */
  void SetGroupAdminCard(GroupAdminCard card);
  /** The admin card is shown (tests). */
  bool GroupAdminShown() const { return view().admin_shown; }
  /** The "In this group" card is shown (every group member's page; tests). */
  bool GroupRoleShown() const { return view().group_role_shown; }
  /** The sheet the "Manage…" row opens, in order, the red one last (tests). */
  std::vector<ContextMenuAction> GroupAdminActions();
  void OnGroupAdminMenu() override;
  /** The card's Remove row, as its tap does (tests, and the view). */
  void OnGroupAdminRemove() override;
  void OnGroupAdminSetAdmin() override;
  void OnGroupAdminReinvite() override;
  /** The person's page is closed (the wide pane, or no page left): the selection and its edits go. */
  void OnDetailDismissed();
  /** The shell popped contact page `page_id` (ShellHost::SetOnTransientPopped). */
  void OnDetailPagePopped(int page_id);
  /** Contact page `page_id` is the top-most one again (ShellHost::SetOnPageShown): it shows its own person. */
  void OnDetailPageShown(int page_id);
  /** Reset my profile: the open contact, its unsaved edits and the search belong to the old account; nothing is saved. */
  void OnProfileReset();
  /** The page's photo (the view's tap_contact_avatar, and tests): opens it large; a letter avatar does nothing. */
  void OnTapAvatar() override;
  /** The page's star button (the view's toggle_star, and tests): stars or unstars the contact shown. */
  void OnToggleStar() override;
  /** The stored star order (ProfilePreferences::starred_contacts); empty without a store. */
  std::vector<std::string> Starred() const;
  /** The contact shown is starred (tests). */
  bool SelectedStarred() const { return view().selected.starred; }

  /** Phone Chats "plus": pushes the full-screen New chat page (new group / add contact / contacts by letter). */
  void OpenNewChatPage();
  /** New chat and Add contact, where a chat or a group is started from, close: what was started opens in their
   *  place. */
  void CloseStartPages();
  /** Opens (or starts) the chat with a contact, as a pick on the New chat page does (Home's Favorites). */
  void MessageContact(const std::string& contact_id);
  /**
   * Phone Contacts "+": the Add contact sheet. A search field (the directory, as you type), my account card with
   * copy and share, and rows for scan, my QR code, inviting friends and a new group.
   */
  void OpenAddContactPage();
  /** Phones (Settings > Security): the people this device blocked, each with Unblock; a tap opens their page. */
  void OpenBlockedPeople();
  /** The shell popped the blocked-people page. */
  void OnBlockedPeopleDismissed();
  /** How many saved contacts are blocked (the Settings row's count). */
  int BlockedCount() const;
  /**
   * The Groups page (view key `group_list`, pushed over Contacts or New chat): every group this account is in, by name;
   * a tap opens its chat, a long press the Chats list's menu for it (the rows carry `session-id`).
   */
  void OpenGroupList() override;
  /** The shell popped Groups page `page_id`. */
  void OnGroupListDismissed(int page_id);
  /**
   * The chats changed (a message, a chat deleted, a group left from the Groups page's long-press menu): an open
   * Groups page reads its rows again; otherwise nothing is read.
   */
  void OnThreadsChanged();
  const std::vector<GroupListRow>& GroupListRowsForTest() const { return view().group_list_rows; }
  int GroupListCountForTest() const { return view().group_list_count; }
  /** A row of the Groups page (group_list_open): its chat opens; the page, and New chat under it, close first. */
  void OnGroupListOpen(const std::string& thread_id) override;
  /** The New chat page left the screen (back, swipe, or a row was chosen). */
  void OnNewChatDismissed();
  /** The Add contact page was closed (the shell popped its transient, or the sheet layer went). */
  void OnAddContactDismissed();
  /** "Add contact" (New chat's row, the desktop "+" menu): the Add contact page on a phone, the paste-an-ID prompt on
   *  the desktop. Public for tests. */
  void OnAddContact();

  /** Contacts → find people; also the first-run wizard's "Find friends". */
  /**
   * An invite link the OS opened the app with (a scanned QR code, a tapped link, a `.ppcard` file's text): once
   * unlocked, asks whether to add the person it names, then adds them as a pasted invite would. A card file that names
   * nobody to message says what it holds, or that it does not read (CardFileNote). Anything else is ignored.
   */
  void OfferInvite(const std::string& link);
  /**
   * A card file tapped in a chat (`text`: its stored copy; empty when it was too large to read): as OfferInvite, and
   * the note about a card that names nobody also has a `save_label` button that runs `save` (unset: OK only).
   */
  void OfferCardFile(const std::string& text, const std::string& save_label, std::function<void()> save);
  void OnFindSomeone() override;
  /** Contacts → Scan QR code. Successful friend scans still ask before saving. */
  void OnScanQr();
  /** My QR code in its own sheet (the phone scanner's button); a toast instead while there is no account. */
  void OpenMyQr();
  /** Whose code the QR page shows. Set on every open, never kept from the one before. */
  enum class QrOwner { Mine, Friend };
  /** Shows the QR page for `owner`: sets what it shows now (also when it is already open), pushes it when it is not. */
  void OpenQrPage(QrOwner owner, const std::string& name, const std::string& locator, const std::string& hint);
  QrOwner QrPageOwner() const { return qr_owner_; }
  /** What the page's code encodes, and the name under it. */
  const std::string& QrPageLocator() const { return qr_locator_; }
  std::string QrPageName() const { return view().qr_name.c_str(); }
  /** Which buttons the page shows (tests): the share button, and the save button's words (empty: hidden). */
  bool QrPageCanShare() const { return view().qr_can_share; }
  bool QrPageCanShareFile() const { return view().qr_can_share_file; }
  std::string QrPageSaveLabel() const { return view().qr_save_label.c_str(); }
  /** The selected friend's QR code in the same page (his own nickname under it); a toast when he has no account. */
  void OpenSelectedFriendQr();
  /** The friend page's "Share with others" sheet: account text, card into a chat, QR code (each only when it can be). */
  std::vector<ContextMenuAction> ShareFriendActions(const MenuAnchor& at);
  /** The text "Share account" hands over for the selected friend (his nickname and Account ID, never the remark). */
  std::string FriendShareText() const;
  /** Share it through the system sheet; copied with a pill where there is none. */
  void OnShareFriendAccount();
  /** The QR page's buttons: the picture through the system sheet, the `.ppcard` file, or saved (photos / a file). */
  void OnShareQrImage(ShareAnchor anchor);
  void OnShareCardFile(ShareAnchor anchor);
  void OnSaveQrImage() override;
  /** What a finished save says (UI thread): a pill for saved / not allowed / failed, nothing for a cancel. */
  void OnQrImageSaved(ImageSaveResult result);
  /**
   * Share the contact `contact_id` into chat `thread_id` (the page's Share > a chat): the card is asked for once more if
   * it could not be had, never when the chat refused it; one pill says how it went. Exposed for tests.
   */
  void ShareContactTo(const std::string& thread_id, const std::string& contact_id, const std::string& name);
  /** The desktop "+" menu: add contact, then find someone (the phone opens the Add contact sheet). Exposed for tests. */
  static std::vector<ContextMenuAction> AddContactMenuActions();
  /** "Add contact" (New chat's card, the Contacts "+") opens the Add contact page on a phone; the old paste-an-ID prompt
   *  is the desktop's. */
  static constexpr bool AddContactUsesPage(const bool touch_platform) { return touch_platform; }

private:
  /** False once this controller is gone: a reply that comes back from a worker after that is dropped. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  void OnNewGroup();
  // The phone Add contact sheet.
  void OnAddSearchChanged() override;
  void RunAddSearch();
  void OnAddSearched(const std::string& query, uint64_t generation, Roe<std::vector<core::DirectoryHit>> hits);
  void OnAddPick(const std::string& index) override;
  void OnAddAction(const std::string& action) override;
  void OnAddCopyId() override;
  void OnAddShare(ShareAnchor anchor);
  void LoadMyAccount();
  void DirtyAddContact();
  void CloseAddContactPage();
  void OpenMyQrPage();
  void OnShareFriend(const MenuAnchor& at) override;
  void OnMyQrDismissed();
  /** A directory hit chosen (or the only hit of a typed query): already a contact, ask first, or add. */
  void OfferHit(const core::DirectoryHit& hit, const std::string& query);

  void SyncFromStore();
  /**
   * Every list that shows contacts, read again from the store: the Contacts tab's, New chat's (when open) and the blocked
   * list's (when open). Each path that adds, removes or renames a contact ends here, so the page the user sees behind a
   * card or an Add contact page is already right (Chats is the active tab on a phone: no tick or tab change refreshes it).
   */
  void SyncLists();
  /** Rebuilds the New chat page's frequent and lettered rows from the contacts and chats (and its search). */
  void SyncNewChat();
  void DirtyNewChat();
  /** Closes the New chat sheet when it is open. */
  void CloseNewChatPage();
  void OnNewChatPick(const std::string& contact_id) override;
  void OnNewChatAction(const std::string& action) override;
  void LoadSelectedDetail(const std::string& contact_id);
  /** A contact page covered by another (phones): what it showed, given back when the one over it is popped. */
  struct CoveredDetail {
    ContactDetail selected;
    GroupAdminCard admin;
  };
  /**
   * Shows the selected person: the wide layout's pane; on phones the contact page on top, else one pushed. `under`:
   * what a contact page deeper in the stack showed before the selection was loaded (it comes back on the way back).
   */
  void ShowDetailPage(std::optional<CoveredDetail> under = std::nullopt);
  /** Contact pages are pushed over where the user is (OnPushContact and its kin), in every layout. */
  bool PagesAvailable() const;
  /** The top pushed page is a contact page. */
  bool DetailPageOnTop() const;
  /** What the contact page in the stack shows now, when one is there (taken before another person is loaded). */
  std::optional<CoveredDetail> CoverDetail() const;
  /** The covered contact page's person and admin card, back in the shared detail. */
  void RestoreDetail(const CoveredDetail& under);
  /** Pushes a contact page; `under` is what the contact page under it showed (none: no contact page under it). */
  void PushDetailPage(std::optional<CoveredDetail> under);
  /**
   * Phones: the selection (`fill` loads it; false when there is nobody to show) on a contact page pushed over where the
   * user is; the contact page it covers keeps its own.
   */
  void PushPersonPage(const std::function<bool()>& fill);
  /** The selected contact cannot be messaged yet: ask for its account's card again (#409). */
  void MaybeRefreshContactCard(const std::string& contact_id);
  bool CloseContactDetailPane();
  void OnBackToList() override;
  void OnStartChat() override;
  void OnSecureMessage() override;
  void OnAddContactMenu(const MenuAnchor& at) override;
  void OnPeopleSearched(const std::string& query, Roe<std::vector<core::DirectoryHit>> hits);
  std::optional<Contact> FindContactByAccount(const std::string& account_id) const;
  void ShowAlreadyContact(const Contact& contact);
  void OnCopyId() override;
  void OnShareContact(const MenuAnchor& at) override;
  /**
   * The invite's person is asked about, then added. `show_contacts`: the contacts list is shown first (an invite the
   * OS opened: its tab or its page; a scan where the tabs have Contacts); a phone's scan stays on the page it came from
   * (New chat under it).
   */
  void AskToAddInvite(const std::string& link, bool show_contacts);
  /**
   * OfferInvite and OfferCardFile: the add question for a card or link that names someone, else, for a card file
   * (`card_file`: known by its name, or text that looks like one), its note.
   */
  void OfferInviteOrCardFile(const std::string& text, bool card_file, const std::string& save_label,
                             std::function<void()> save);
  /** What a card file that names nobody to message holds, or that it does not read (CardFileNote), in one alert. */
  void ShowCardFileNote(const std::string& text, const std::string& save_label, std::function<void()> save);
  /** "Add contact" with a pasted or scanned invite: the contact is stored, shown and confirmed at once (UI thread). */
  void OnAddedFromInvite(const Roe<std::string>& added);
  /** Its account's card was asked for (seconds later): an open page says whether the person can be messaged now. */
  void OnInviteCardAsked();
  void OnSetTrust(const std::string& trust);
  /** Block the selected contact, after the usual confirm. */
  void OnBlockSelected() override;
  /** The same confirm for `contact_id` (a list row), which need not be the selected contact. */
  void OnBlockContactById(const std::string& contact_id);
  /**
   * Runs `run` with `contact_id` as the selected contact (the existing flows read it) and then puts the previously
   * selected page back, so a swiped row never leaks into an open contact page. Nothing runs when the contact is gone.
   */
  void WithContactSelected(const std::string& contact_id, const std::function<void()>& run);
  /** The new contact's own page replaces the member page (after Add or Block from it). */
  void ShowPersonPage(const std::string& contact_id);
  /** Saves `trust` for the contact; false (and a failure shown) when it could not be saved. */
  bool SetContactTrust(const std::string& contact_id, const std::string& trust);
  void SyncBlocked();
  void DirtyBlocked();
  /** group_list_rows (while the page is up) and group_list_count (the Contacts / New chat row), from the store. */
  void SyncGroupList();
  void DirtyGroupList();
  /** The Groups page, New chat (its Groups row) or the Contacts tab (its Groups row) is on screen. */
  bool GroupsShown() const;
  void CloseGroupList();
  void OnUnblockListed(const std::string& contact_id) override;
  void OnOpenBlockedContact(const std::string& contact_id) override;
  void OnRemoveContact() override;
  void OnOpenThread(const std::string& thread_id) override;
  void OnSearchChanged() override;
  void OnContactFieldChanged() override;
  /** The remark field lost focus: save now and say so once (RemarkSaveNotice). */
  void OnContactFieldLeft() override;
  /** The edit is over (field left, page gone, typing paused): "Note saved" once if a save changed the remark. */
  void AnnounceRemarkSaved();
  /** The page's Refresh: starts the contact's refresh off the UI thread; OnContactRefreshed shows what it came to. */
  void OnRefreshContact() override;
  void OnContactRefreshed(const std::string& contact_id, const ContactRefreshResult& result);
  bool FlushSelectedContact();
  void UpdateMessagingEligibility(const Contact& contact);
  void DirtyAll() { model_.DirtyAll(); }

  ShellChromeSnapshot ChromeSnapshot() const;
  ContactsSurfaceSnapshot BuildSurfaceSnapshot() const;
  /** Push surface snapshot to app bridge (no shell chrome knowledge). */
  void NotifySurfaceChanged();
  void ShowToast(const std::string& message, ToastDuration duration = ToastDuration::Short);
  void ShowConfirm(const std::string& title, const std::string& message, std::function<void(bool)> on_result,
                   bool destructive = false);
  /** "Message" (and the safety-code chat): the chat with the selected contact opens by its route. */
  void NavigateToChatSession(const std::string& thread_id);

  bool new_chat_open_ = false;
  /** The Add contact page is a full-screen transient (phones), not a page sheet layer. */
  bool add_is_transient_ = false;
  bool blocked_open_ = false;
  /** Every Groups page on a stack (any tab's: Contacts and New chat both open it), in the order they were pushed. */
  std::vector<int> group_list_page_ids_;
  /** Every Contacts page on a stack (phones; any tab's), in the order they were pushed. */
  std::vector<int> contacts_page_ids_;
  /** The contact pages in the shell's stack (their page ids), bottom first. */
  /** Every contact page on a stack (any tab's), in the order they were pushed. */
  std::vector<int> detail_page_ids_;
  /** The contact page the one detail model shows now (-1: none). */
  int shown_detail_page_ = -1;
  /** What each other contact page showed when it was covered, by page id (projects/nav-stacks NV005). */
  std::map<int, CoveredDetail> covered_details_;
  RemarkSaveNotice remark_notice_;
  /** When a pause in the typing ends the remark edit (SDL ticks; 0: none pending). */
  uint64_t remark_notice_deadline_ms_ = 0;
  bool remark_wake_pending_ = false;
  void WakeForRemarkNotice();
  GroupAdminCard group_admin_;
  void ClearGroupAdminCard();
  // The Add contact sheet.
  std::vector<core::DirectoryHit> add_hits_;
  bool add_open_ = false;
  int add_layer_id_ = -1;
  /** When the typed query is searched (SDL ticks; 0: nothing pending). */
  uint64_t add_search_deadline_ms_ = 0;
  uint64_t add_search_generation_ = 0;
  std::string my_locator_;
  std::string my_nickname_;
  bool my_qr_open_ = false;
  QrOwner qr_owner_ = QrOwner::Mine;
  std::string qr_locator_;
  int my_qr_layer_id_ = -1;
  bool contact_dirty_ = false;
  uint64_t debounce_deadline_ms_ = 0;
  MessagingContactsPorts contacts_ports_;
  UnlockEnsurePorts unlock_ensure_;
  ChatSessionPorts chat_ports_;
  ShellNavigationPorts shell_navigation_;
  ShellFeedbackPorts shell_feedback_;
  FlowCoordinatorPorts flow_coordinator_;
  ContactsSurfaceNotifyPorts surface_notify_;
  ScanPorts scan_ports_;
  std::function<bool(const std::string& text)> offer_group_join_;
  std::function<bool(const std::string& text)> offer_relay_link_;
  ContactsAccountPorts account_ports_;
  CallActionsPorts call_actions_;
  std::function<void(const std::string& path, const std::string& name)> open_profile_photo_;
  std::function<Roe<std::string>(const std::string& account_id)> block_stranger_;
  std::function<Roe<std::string>(const std::string& account_id)> add_stranger_;
  std::function<bool(const std::string& account_id)> uses_node_;
  SessionStore* session_store_ = nullptr;
  /** Contacts whose Refresh runs. */
  std::set<std::string> refreshing_contacts_;

  // ContactsActions with nothing more to them than one call or a check.
  void OnAddMemberContact() override;
  void OnShareQrImageAt(const TapRect& tap) override { OnShareQrImage(ShareAnchorOf(tap)); }
  void OnShareCardFileAt(const TapRect& tap) override { OnShareCardFile(ShareAnchorOf(tap)); }
  void OnToggleTrustFriendly() override;
  void OnUnblockSelected() override { OnSetTrust("unknown"); }
  void OnGroupAdminRemoveAdded() override;
  void OnGroupAdminReinviteRemoved() override;
  void OnAddShareAt(const TapRect& tap) override { OnAddShare(ShareAnchorOf(tap)); }
  void OnNewChatSearchChanged() override;
  std::vector<ContextMenuAction> ContactRowMenu(const std::string& contact_id) override;

  ::pp::dude::view::ContactsState& view() { return model_.state(); }
  const ::pp::dude::view::ContactsState& view() const { return model_.state(); }

  ::pp::dude::view::ContactsModel model_{*this};
  /** Last: what was bound to this controller stops first. */
  pp::Lifetime lifetime_;

  static ContactsController* installed_instance_;
};

/** Whether a contact shows for a Contacts search: name, remark, nickname (case-blind or by pinyin initials) or part of an ID. */
bool ContactMatchesQuery(const Contact& contact, const std::string& query);

/** Detail form for a contact (title, remark, their nickname, ...). Exposed for tests. */
ContactsController::ContactDetail ToContactDetail(const Contact& contact, const MessagingContactsPorts& ports);
/** The page of a group member who is not a contact: name (else "Unnamed"), photo, last six of the account id. */
ContactsController::ContactDetail MemberPreviewDetail(const std::string& account_id, const std::string& name,
                                                      const std::string& icon_src, bool from_dm = false);
/** Apply the editable detail fields (the remark, capped at kMaxNicknameChars) to a copy of the contact. */
Contact BuildContactFromDetail(const Contact& existing, const ContactsController::ContactDetail& detail);

/** What a contact's Refresh says: a success (Ok) or a failure (Fail), and its words. */
struct ContactRefreshNotice {
  bool ok = false;
  std::string text;
};
/**
 * Words for a refresh's outcome: that a relay's answer did not verify, else what changed, else up to date, else which
 * sources could not be reached or did not know the account.
 */
ContactRefreshNotice DescribeContactRefresh(const ContactRefreshResult& result);

/** The contact page's relay rows (multi-relay R3): the preferred relay by host, and its reachability. */
struct ContactRelayLine {
  std::string relay;
  /** Empty when no relay is listed (the mesh only, or none known yet). */
  std::string reach;
};
ContactRelayLine DescribeContactRelay(const ContactRelayView& view);

/** The blocked ones of `contacts`, sorted by name as the Contacts list sorts them. */
std::vector<Contact> BlockedContactsByName(const std::vector<Contact>& contacts);

/** The Groups page's rows from the store's entries: by name as the Contacts list sorts, "N members" under each. */
std::vector<ContactsController::GroupListRow> GroupListRowsByName(std::vector<GroupListEntry> entries);

} // namespace pp::dude::present
