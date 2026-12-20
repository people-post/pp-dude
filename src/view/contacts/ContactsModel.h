#pragma once

#include "common/Lifetime.h"
#include "view/ContextMenuHost.h"
#include "view/QrDisplay.h"
#include "view/TapAnchor.h"

#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
class Element;
class Event;
} // namespace ui

namespace pp::dude::view {

struct ContactListRow {
  ui::String id;
  ui::String title;
  ui::String subtitle;
  /** Last 6 characters of the account id, for the phone row (never the whole id). */
  ui::String short_id;
  ui::String trust;
  int unread_count = 0;
  ui::String unread_display;
  bool has_icon = false;
  ui::String icon_src;
  ui::String avatar_letter = "?";
  int avatar_tone = 0;
  /** Starred as a favourite: the phone Contacts list shows a small star after the name. */
  bool starred = false;
  /** They receive on a node, their own or a friend's: a small mark on the avatar (NodeUsers). */
  bool uses_node = false;
};

/** One row of the Groups page (view `group_list`, binding `group_list_rows`): a group this account is in. */
struct GroupListRow {
  ui::String thread_id;
  ui::String title;
  /** "5 members" (group_info.members). */
  ui::String members;
  ui::String avatar_letter = "?";
  int avatar_tone = 0;
};

/** One lettered group of a contact list: the phone "New chat" page, the Contacts tab. */
struct NewChatSectionRow {
  ui::String letter;
  std::vector<ContactListRow> rows;
};

/** One letter of the phone Contacts index strip (A-Z, #); `present` when a section has that letter. */
struct IndexLetterRow {
  ui::String letter;
  bool present = false;
};

/** One directory hit in the Add contact sheet: `index` is its place in the hits kept for the pick. */
struct AddHitRow {
  ui::String index;
  ui::String title;
  ui::String short_id;
  ui::String avatar_letter = "?";
  int avatar_tone = 0;
};

struct ContactIdentityRow {
  ui::String label;
  ui::String value;
  ui::String kind;
  bool is_primary = false;
};

struct ContactThreadRow {
  ui::String id;
  ui::String title;
  ui::String channel_label;
  ui::String kind;
  int unread_count = 0;
  ui::String unread_display;
};

struct ContactDetail {
  ui::String id;
  ui::String title;
  ui::String subtitle;
  /** Last 6 characters of the account id, for the phone detail header. */
  ui::String short_id;
  ui::String display_name;
  ui::String nickname;
  /** Placeholder of the remark field. */
  ui::String name_placeholder;
  /** "Their nickname: X" under the remark field; empty when the contact has no nickname. */
  ui::String their_nickname;
  ui::String account_id;
  ui::String peer_id;
  ui::String multiaddrs_text;
  ui::String multiaddrs_summary;
  ui::String trust;
  ui::String trust_key;
  ui::String signing_fingerprint;
  ui::String message_hint;
  ui::String remote_updated;
  std::vector<ContactIdentityRow> identities;
  std::vector<ContactThreadRow> threads;
  bool can_message = false;
  bool has_icon = false;
  ui::String icon_src;
  ui::String avatar_letter = "?";
  int avatar_tone = 0;
  /** A group member who is not a contact (opened from a group chat): only name, photo, Account ID and Add. */
  bool member_preview = false;
  /** That member's account id (what Add contact looks up). */
  ui::String member_account;
  /**
   * The page was opened from this person's own 1:1 chat (not from a group): the chat's Block, copy ID and Add show,
   * the sheet says "Contact info", and they can be messaged (the chat is open).
   */
  bool member_from_dm = false;
  /**
   * The page was opened from a contact card in a chat: the name is the card's, and Add uses that card (kept here, so
   * the chat or the message may be gone by the time it is pressed). `member_same_name` is the reminder line when a
   * saved contact has the same name, empty otherwise.
   */
  bool member_from_card = false;
  ui::String member_same_name;
  std::string member_card_json;
  std::string member_card_name;
  /** Starred as a favourite (the phone page's star button reads "Favorite" and is filled). */
  bool starred = false;
  /** Its Refresh runs (the button reads "Refreshing…" and a press does nothing). */
  bool refreshing = false;
  /** "Share with others" (a friend's page): the id the account text names (relay, else account), the locator the
   *  QR code and the text carry (empty without an Account ID), and which of the two choices exist. The friend's own
   *  nickname goes into both, never the remark. */
  std::string share_account_id;
  std::string share_locator;
  bool can_share_account = false;
  bool can_share_qr = false;
  /** Its preferred relay's host, else "Mesh only" or "Not known yet"; empty on a member's page (multi-relay R3). */
  ui::String relay_host;
  /** Whether that relay answered for it at the last refresh; empty when no relay is listed. */
  ui::String relay_reach;
  /** They receive on a node, their own or a friend's: a small mark on the avatar (NodeUsers). */
  bool uses_node = false;
};

/** What the "contacts" data model binds: the Contacts tab, the contact page, New chat, Add contact, QR, Groups. */
struct ContactsState {
  std::vector<ContactListRow> contacts;
  std::vector<NewChatSectionRow> contact_sections;
  std::vector<IndexLetterRow> contact_index;
  /** The letter in the centred bubble while a finger is on the index strip; empty otherwise. */
  ui::String contact_index_bubble;
  std::vector<NewChatSectionRow> new_chat_sections;
  /** The New chat page's own A-Z strip (from new_chat_sections) and whether there are any contacts at all. */
  std::vector<IndexLetterRow> new_chat_index;
  bool new_chat_has_contacts = false;
  ui::String new_chat_query;
  /** Blocked people, by name (OpenBlockedPeople). */
  std::vector<ContactListRow> blocked_rows;
  /** The Groups page's rows, by name (OpenGroupList), and how many groups there are (its entry rows). */
  std::vector<GroupListRow> group_list_rows;
  int group_list_count = 0;
  // The group owner's card on a member's page.
  bool admin_shown = false;
  bool group_role_shown = false;
  ui::String group_role_text;
  bool admin_can_reinvite = false;
  bool admin_can_remove = false;
  bool admin_can_set_admin = false;
  bool admin_is_admin = false;
  ui::String admin_reinvite_note;
  bool admin_can_remove_added = false;
  ui::String admin_remove_added_label;
  bool admin_can_reinvite_removed = false;
  ui::String admin_reinvite_removed_label;
  ui::String search_query;
  // The Add contact sheet.
  ui::String add_query;
  std::vector<AddHitRow> add_rows;
  bool add_searching = false;
  /** The last finished search found no one. */
  bool add_no_results = false;
  bool my_has_account = false;
  ui::String my_name;
  ui::String my_account_id;
  ui::String my_account_id_shown;
  bool my_has_icon = false;
  bool account_sync_syncing = false;
  bool account_sync_delayed = false;
  ui::String my_icon_src;
  ui::String my_avatar_letter = "?";
  int my_avatar_tone = 0;
  ui::String my_qr_svg_rml;
  /** The QR code's side as CSS ("320dp"): see QrPhoneDisplayDp. */
  ui::String qr_size;
  bool can_scan = false;
  bool can_new_group = false;
  ui::String qr_name;
  ui::String qr_hint;
  bool qr_can_share = false;
  bool qr_can_share_file = false;
  /** The second button's words ("Save to Photos", "Save image…"); empty: not shown. */
  ui::String qr_save_label;
  bool advanced = false;
  ContactDetail selected;
};

/**
 * What the contacts views' taps ask for. Text fields are already in ContactsState when their change arrives
 * (OnSearchChanged, OnAddSearchChanged, OnNewChatSearchChanged).
 */
class ContactsActions {
public:
  virtual ~ContactsActions() = default;

  // The list and the contact page.
  virtual void OnSelectContact(const std::string& contact_id) = 0;
  virtual void OnBackToList() = 0;
  virtual void OnStartChat() = 0;
  virtual void OnSecureMessage() = 0;
  /** A member page's Add. */
  virtual void OnAddMemberContact() = 0;
  virtual void OnAddContactMenu(const MenuAnchor& at) = 0;
  virtual void OnFindSomeone() = 0;
  virtual void OnCallContact(const std::string& contact_id, bool video) = 0;
  virtual void OnBlockMember() = 0;
  virtual void OnCopyId() = 0;
  virtual void OnShareContact(const MenuAnchor& at) = 0;
  virtual void OnShareFriend(const MenuAnchor& at) = 0;
  virtual void OnShareQrImageAt(const TapRect& tap) = 0;
  virtual void OnShareCardFileAt(const TapRect& tap) = 0;
  virtual void OnSaveQrImage() = 0;
  virtual void OnToggleTrustFriendly() = 0;
  virtual void OnTapAvatar() = 0;
  virtual void OnToggleStar() = 0;
  virtual void OnBlockSelected() = 0;
  virtual void OnUnblockSelected() = 0;
  virtual void OnRemoveContact() = 0;
  virtual void OnOpenThread(const std::string& thread_id) = 0;
  virtual void OnSearchChanged() = 0;
  virtual void OnContactFieldChanged() = 0;
  virtual void OnContactFieldLeft() = 0;
  virtual void OnRefreshContact() = 0;

  // The group owner's card.
  virtual void OnGroupAdminMenu() = 0;
  virtual void OnGroupAdminRemoveAdded() = 0;
  virtual void OnGroupAdminReinviteRemoved() = 0;
  virtual void OnGroupAdminReinvite() = 0;
  virtual void OnGroupAdminRemove() = 0;
  virtual void OnGroupAdminSetAdmin() = 0;

  // The Add contact sheet.
  virtual void OnAddSearchChanged() = 0;
  virtual void OnAddPick(const std::string& index) = 0;
  virtual void OnAddAction(const std::string& action) = 0;
  virtual void OnAddCopyId() = 0;
  virtual void OnAddShareAt(const TapRect& tap) = 0;

  // New chat, blocked people, Groups.
  virtual void OnNewChatPick(const std::string& contact_id) = 0;
  virtual void OnNewChatAction(const std::string& action) = 0;
  virtual void OnNewChatSearchChanged() = 0;
  virtual void OnUnblockListed(const std::string& contact_id) = 0;
  virtual void OnOpenBlockedContact(const std::string& contact_id) = 0;
  virtual void OpenGroupList() = 0;
  virtual void OnGroupListOpen(const std::string& thread_id) = 0;

  // The wide Contacts list's rows.
  /** A hover button of a row ("info", "voice", "video", "more"); `at` is under the button. */
  virtual void OnContactRowAction(const std::string& contact_id, const std::string& action, const MenuAnchor& at) = 0;
  /** A right click on a row: its menu (empty: none, e.g. on a phone). */
  virtual std::vector<ContextMenuAction> ContactRowMenu(const std::string& contact_id) = 0;
};

/** The "contacts" data model: binds ContactsState, turns its events into ContactsActions, runs the index strips. */
class ContactsModel {
public:
  explicit ContactsModel(ContactsActions& actions) : actions_(actions) {}

  bool RegisterModel(ui::Context* context);
  ContactsState& state() { return state_; }
  const ContactsState& state() const { return state_; }
  void Dirty(const char* key);
  /** The list, the page and the group owner's card. */
  void DirtyAll();
  /** The QR page's code size for the window now. */
  QrDisplay QrSide(bool compact) const;

  /** The Contacts tab's rows in index order (A-Z by name, Chinese by pinyin initial, then #), one section per letter. */
  static std::vector<NewChatSectionRow> ContactSections(std::vector<ContactListRow> rows);
  /** The index strip: every letter A-Z then #, marked present where `sections` has it. */
  static std::vector<IndexLetterRow> ContactIndexLetters(const std::vector<NewChatSectionRow>& sections);
  /** The section an index letter jumps to: that letter's, else the next one after it, else the last; -1 if none. */
  static int ContactSectionForLetter(const std::vector<NewChatSectionRow>& sections, char letter);
  /**
   * Scrolls the list an index strip belongs to so the section for `letter` sits at its top. `strip` is the strip
   * element; its parent holds the list: `.contacts-list-view` with `.contacts-section-header`s (`target` "contacts"), or
   * `.nc-scroll` with `.nc-section-header`s (`target` "new_chat"). The other list is not touched.
   */
  static void ScrollIndexListTo(ui::Element* strip, const std::string& target,
                                const std::vector<NewChatSectionRow>& sections, char letter);

private:
  /** A press or drag on a phone index strip (`target`: "contacts" or "new_chat"): jump that list to the letter under
   *  the finger, show it in the bubble. */
  void OnIndexAt(ui::Event& ev, const std::string& target);
  /** The finger left the index strip: hide the bubble. */
  void OnIndexEnd();

  ContactsActions& actions_;
  ContactsState state_;
  ui::Context* context_ = nullptr;
  bool row_menu_registered_ = false; // the wide Contacts row menu is registered once
  /** Last: the row menu stops before the rest goes. */
  pp::Lifetime lifetime_;
};

} // namespace pp::dude::view
