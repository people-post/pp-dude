#pragma once

#include "delivery/types/ChatPayloadTypes.h"

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The group owner's "Group admin" card at the bottom of a member's person page (phones, Kenneth 2026-11-04): shown
 * only when the owner opened the sheet from that group. Re-invite carries a grey note (why it is offered); Remove asks
 * first and calls `done` once the person is out, so the sheet can close.
 */
struct GroupAdminCard {
  /** "In this group" row: their role and who added them ("Member · Added by Ann"); the card shows whenever it is set. */
  std::string role_text;
  bool can_reinvite = false;
  std::string reinvite_note;
  /** G017: Make admin, or Remove as admin when `is_admin`. */
  bool can_set_admin = false;
  bool is_admin = false;
  bool can_remove = false;
  std::function<void()> reinvite;
  std::function<void()> set_admin;
  std::function<void(std::function<void()> done)> remove;
  /** G020 6: "Remove everyone {name} added…" (owner, admins) and "Re-invite everyone {name} removed…" (owner). */
  std::string remove_added_label;
  std::function<void()> remove_added;
  std::string reinvite_removed_label;
  std::function<void()> reinvite_removed;
};

/**
 * Contacts list/detail notify ports for ChatController (no ContactsController::Instance()).
 * Application fills from ContactsController. Clear via BindContactsNotify({}).
 */
struct ContactsNotifyPorts {
  std::function<void()> refresh;
  /**
   * The chats changed (ChatController::RefreshFromMessaging: a message, a chat deleted or a group left): Contacts'
   * Groups page, when open, reads its rows again. Cheap when it is closed.
   */
  std::function<void()> threads_changed;
  std::function<void(const std::string& contact_id)> select_contact;
  /**
   * From where the user is (a chat's title or a sender, a group's info page, its member list, a card): the contact's
   * page pushed over it on phones (nothing under it changes; its back returns there); the desktop as select_contact.
   */
  std::function<void(const std::string& contact_id)> push_contact;
  /**
   * The same for a group member who is not a contact: their page in its member state (account id, name, photo).
   * `from_dm`: the page was opened from that person's own 1:1 chat (it then also offers copy ID, Block and Add; a
   * group member's page does not).
   */
  std::function<void(const std::string& account_id, const std::string& name, const std::string& icon_src, bool from_dm)>
      push_member;
  /**
   * A tap on a contact card in a chat, the person not yet a contact: their member page carrying the card (Add uses it).
   * `same_name_contact` is a saved contact's name when one has the card's name, else empty.
   */
  std::function<void(const std::string& account_id, const ChatContactCardFields& card,
                     const std::string& same_name_contact)>
      push_card;
  /**
   * Right after push_contact / push_member from a group: the owner's admin card for that person on their
   * page. Opening any person's page clears it first, so only the owner's tap from that group shows one.
   */
  std::function<void(GroupAdminCard card)> set_group_admin;
  /**
   * A card file tapped in a chat (its text; empty when too large to be a card): the add question for the person it
   * names, else what it holds, with `save_label`'s button running `save` when set (ContactsController::OfferCardFile).
   */
  std::function<void(const std::string& text, const std::string& save_label, std::function<void()> save)>
      offer_card_file;
  /** Phone Chats "compose": pushes the full-screen New chat page. */
  std::function<void()> open_new_chat;
  /** The Add contact page (scan, my QR code, search by account ID): the empty Chats page's button, the AI "Find someone". */
  std::function<void()> open_add_contact;
  /** New chat and Add contact close (a chat or a group made from them opens in their place, on whichever stack). */
  std::function<void()> close_start_pages;
  /** Home's Favorites, a starred contact with no chat yet: opens (or starts) the chat their page's Message would. */
  std::function<void(const std::string& contact_id)> message_contact;
};

} // namespace pp::dude::present
