#include "view/contacts/ContactsModel.h"

#include "view/DataEvent.h"
#include "view/NameIndex.h"
#include "view/shell/DataModelHost.h"

#include <ui/Core.h>
#include <ui/base/SystemInterface.h>
#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/Event.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace pp::dude::view {

namespace {
constexpr const char* kModel = "contacts";
constexpr std::string_view kIndexLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ#";

/** The keyboard's search / return key arrives as a change event with linebreak set: it only dismisses the keyboard. */
void DismissKeyboardOnReturn(ui::Event& ev) {
  if (!ev.GetParameter<bool>("linebreak", false)) {
    return;
  }
  if (ui::Element* target = ev.GetTargetElement()) {
    target->Blur();
  }
  if (ui::SystemInterface* system = ui::GetSystemInterface()) {
    system->DeactivateKeyboard();
  }
}

// A change event runs before data-value has copied the field into the model, so the model still holds the text from one
// keystroke ago (Kenneth 2026-11-04: "输入了以后没什么反应"). The event carries the new text: take it from there.
void TakeEventValue(ui::Event& ev, ui::String& field) {
  const ui::String value = ev.GetParameter<ui::String>("value", field);
  if (value != field) {
    field = value;
  }
}
} // namespace

bool ContactsModel::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  context_ = context;
  ContactsActions& actions = actions_;
  const bool registered =
      DataModelHost::Instance().Register(context, kModel, [this, &actions](ui::DataModelConstructor& ctor) {
        if (auto list_handle = ctor.RegisterStruct<ContactListRow>()) {
          list_handle.RegisterMember("id", &ContactListRow::id);
          list_handle.RegisterMember("title", &ContactListRow::title);
          list_handle.RegisterMember("subtitle", &ContactListRow::subtitle);
          list_handle.RegisterMember("short_id", &ContactListRow::short_id);
          list_handle.RegisterMember("trust", &ContactListRow::trust);
          list_handle.RegisterMember("unread_count", &ContactListRow::unread_count);
          list_handle.RegisterMember("unread_display", &ContactListRow::unread_display);
          list_handle.RegisterMember("has_icon", &ContactListRow::has_icon);
          list_handle.RegisterMember("icon_src", &ContactListRow::icon_src);
          list_handle.RegisterMember("avatar_letter", &ContactListRow::avatar_letter);
          list_handle.RegisterMember("avatar_tone", &ContactListRow::avatar_tone);
          list_handle.RegisterMember("starred", &ContactListRow::starred);
        }
        if (auto identity_handle = ctor.RegisterStruct<ContactIdentityRow>()) {
          identity_handle.RegisterMember("label", &ContactIdentityRow::label);
          identity_handle.RegisterMember("value", &ContactIdentityRow::value);
          identity_handle.RegisterMember("kind", &ContactIdentityRow::kind);
          identity_handle.RegisterMember("is_primary", &ContactIdentityRow::is_primary);
        }
        if (auto thread_handle = ctor.RegisterStruct<ContactThreadRow>()) {
          thread_handle.RegisterMember("id", &ContactThreadRow::id);
          thread_handle.RegisterMember("title", &ContactThreadRow::title);
          thread_handle.RegisterMember("channel_label", &ContactThreadRow::channel_label);
          thread_handle.RegisterMember("kind", &ContactThreadRow::kind);
          thread_handle.RegisterMember("unread_count", &ContactThreadRow::unread_count);
          thread_handle.RegisterMember("unread_display", &ContactThreadRow::unread_display);
        }
        if (auto hit_handle = ctor.RegisterStruct<AddHitRow>()) {
          hit_handle.RegisterMember("index", &AddHitRow::index);
          hit_handle.RegisterMember("title", &AddHitRow::title);
          hit_handle.RegisterMember("short_id", &AddHitRow::short_id);
          hit_handle.RegisterMember("avatar_letter", &AddHitRow::avatar_letter);
          hit_handle.RegisterMember("avatar_tone", &AddHitRow::avatar_tone);
        }
        // Arrays must be registered before they are used as struct members.
        ctor.RegisterArray<std::vector<AddHitRow>>();
        ctor.RegisterArray<std::vector<ContactListRow>>();
        if (auto section_handle = ctor.RegisterStruct<NewChatSectionRow>()) {
          section_handle.RegisterMember("letter", &NewChatSectionRow::letter);
          section_handle.RegisterMember("rows", &NewChatSectionRow::rows);
        }
        ctor.RegisterArray<std::vector<NewChatSectionRow>>();
        if (auto index_handle = ctor.RegisterStruct<IndexLetterRow>()) {
          index_handle.RegisterMember("letter", &IndexLetterRow::letter);
          index_handle.RegisterMember("present", &IndexLetterRow::present);
        }
        ctor.RegisterArray<std::vector<IndexLetterRow>>();
        ctor.RegisterArray<std::vector<ContactIdentityRow>>();
        ctor.RegisterArray<std::vector<ContactThreadRow>>();
        if (auto group_handle = ctor.RegisterStruct<GroupListRow>()) {
          group_handle.RegisterMember("thread_id", &GroupListRow::thread_id);
          group_handle.RegisterMember("title", &GroupListRow::title);
          group_handle.RegisterMember("members", &GroupListRow::members);
          group_handle.RegisterMember("avatar_letter", &GroupListRow::avatar_letter);
          group_handle.RegisterMember("avatar_tone", &GroupListRow::avatar_tone);
        }
        ctor.RegisterArray<std::vector<GroupListRow>>();
        if (auto detail_handle = ctor.RegisterStruct<ContactDetail>()) {
          detail_handle.RegisterMember("id", &ContactDetail::id);
          detail_handle.RegisterMember("title", &ContactDetail::title);
          detail_handle.RegisterMember("subtitle", &ContactDetail::subtitle);
          detail_handle.RegisterMember("short_id", &ContactDetail::short_id);
          detail_handle.RegisterMember("display_name", &ContactDetail::display_name);
          detail_handle.RegisterMember("nickname", &ContactDetail::nickname);
          detail_handle.RegisterMember("their_nickname", &ContactDetail::their_nickname);
          detail_handle.RegisterMember("account_id", &ContactDetail::account_id);
          detail_handle.RegisterMember("peer_id", &ContactDetail::peer_id);
          detail_handle.RegisterMember("multiaddrs_text", &ContactDetail::multiaddrs_text);
          detail_handle.RegisterMember("multiaddrs_summary", &ContactDetail::multiaddrs_summary);
          detail_handle.RegisterMember("trust", &ContactDetail::trust);
          detail_handle.RegisterMember("trust_key", &ContactDetail::trust_key);
          detail_handle.RegisterMember("signing_fingerprint", &ContactDetail::signing_fingerprint);
          detail_handle.RegisterMember("message_hint", &ContactDetail::message_hint);
          detail_handle.RegisterMember("remote_updated", &ContactDetail::remote_updated);
          detail_handle.RegisterMember("can_message", &ContactDetail::can_message);
          detail_handle.RegisterMember("name_placeholder", &ContactDetail::name_placeholder);
          detail_handle.RegisterMember("refreshing", &ContactDetail::refreshing);
          detail_handle.RegisterMember("relay_host", &ContactDetail::relay_host);
          detail_handle.RegisterMember("relay_reach", &ContactDetail::relay_reach);
          detail_handle.RegisterMember("has_icon", &ContactDetail::has_icon);
          detail_handle.RegisterMember("icon_src", &ContactDetail::icon_src);
          detail_handle.RegisterMember("avatar_letter", &ContactDetail::avatar_letter);
          detail_handle.RegisterMember("avatar_tone", &ContactDetail::avatar_tone);
          detail_handle.RegisterMember("identities", &ContactDetail::identities);
          detail_handle.RegisterMember("threads", &ContactDetail::threads);
          detail_handle.RegisterMember("member_preview", &ContactDetail::member_preview);
          detail_handle.RegisterMember("member_from_dm", &ContactDetail::member_from_dm);
          detail_handle.RegisterMember("member_from_card", &ContactDetail::member_from_card);
          detail_handle.RegisterMember("member_same_name", &ContactDetail::member_same_name);
          detail_handle.RegisterMember("starred", &ContactDetail::starred);
          detail_handle.RegisterMember("can_share_account", &ContactDetail::can_share_account);
          detail_handle.RegisterMember("can_share_qr", &ContactDetail::can_share_qr);
        }
        ctor.Bind("contacts", &state_.contacts);
        ctor.Bind("contact_sections", &state_.contact_sections);
        ctor.Bind("contact_index", &state_.contact_index);
        ctor.Bind("contact_index_bubble", &state_.contact_index_bubble);
        ctor.Bind("search_query", &state_.search_query);
        ctor.Bind("account_sync_syncing", &state_.account_sync_syncing);
        ctor.Bind("account_sync_delayed", &state_.account_sync_delayed);
        ctor.Bind("add_query", &state_.add_query);
        ctor.Bind("add_rows", &state_.add_rows);
        ctor.Bind("add_searching", &state_.add_searching);
        ctor.Bind("add_no_results", &state_.add_no_results);
        ctor.Bind("my_has_account", &state_.my_has_account);
        ctor.Bind("my_name", &state_.my_name);
        ctor.Bind("my_account_id", &state_.my_account_id);
        ctor.Bind("my_account_id_shown", &state_.my_account_id_shown);
        ctor.Bind("my_has_icon", &state_.my_has_icon);
        ctor.Bind("my_icon_src", &state_.my_icon_src);
        ctor.Bind("my_avatar_letter", &state_.my_avatar_letter);
        ctor.Bind("my_avatar_tone", &state_.my_avatar_tone);
        ctor.Bind("my_qr_svg_rml", &state_.my_qr_svg_rml);
        ctor.Bind("qr_size", &state_.qr_size);
        ctor.Bind("qr_name", &state_.qr_name);
        ctor.Bind("qr_hint", &state_.qr_hint);
        ctor.Bind("qr_can_share", &state_.qr_can_share);
        ctor.Bind("qr_can_share_file", &state_.qr_can_share_file);
        ctor.Bind("qr_save_label", &state_.qr_save_label);
        ctor.Bind("can_scan", &state_.can_scan);
        ctor.Bind("can_new_group", &state_.can_new_group);
        ctor.Bind("nc_sections", &state_.new_chat_sections);
        ctor.Bind("nc_index", &state_.new_chat_index);
        ctor.Bind("nc_has_contacts", &state_.new_chat_has_contacts);
        ctor.Bind("nc_query", &state_.new_chat_query);
        ctor.Bind("blocked_rows", &state_.blocked_rows);
        ctor.Bind("group_list_rows", &state_.group_list_rows);
        ctor.Bind("group_list_count", &state_.group_list_count);
        ctor.Bind("compact_layout", &state_.compact_layout);
        ctor.Bind("advanced", &state_.advanced);
        ctor.Bind("selected", &state_.selected);
        ctor.Bind("admin_shown", &state_.admin_shown);
        ctor.Bind("group_role_shown", &state_.group_role_shown);
        ctor.Bind("group_role_text", &state_.group_role_text);
        ctor.Bind("admin_can_reinvite", &state_.admin_can_reinvite);
        ctor.Bind("admin_can_remove", &state_.admin_can_remove);
        ctor.Bind("admin_can_set_admin", &state_.admin_can_set_admin);
        ctor.Bind("admin_is_admin", &state_.admin_is_admin);
        ctor.Bind("admin_reinvite_note", &state_.admin_reinvite_note);
        ctor.Bind("admin_can_remove_added", &state_.admin_can_remove_added);
        ctor.Bind("admin_remove_added_label", &state_.admin_remove_added_label);
        ctor.Bind("admin_can_reinvite_removed", &state_.admin_can_reinvite_removed);
        ctor.Bind("admin_reinvite_removed_label", &state_.admin_reinvite_removed_label);
        ctor.BindEventCallback("select_contact", DataEvent<std::string>([&actions](const std::string& id) {
                                 actions.OnSelectContact(id);
                               }));
        ctor.BindEventCallback("back_to_list", DataEvent<>([&actions]() { actions.OnBackToList(); }));
        ctor.BindEventCallback("start_chat", DataEvent<>([&actions]() { actions.OnStartChat(); }));
        ctor.BindEventCallback("secure_message", DataEvent<>([&actions]() { actions.OnSecureMessage(); }));
        ctor.BindEventCallback("add_member_contact", DataEvent<>([&actions]() { actions.OnAddMemberContact(); }));
        ctor.BindEventCallback("on_add_contact_menu", DataEventAt([&actions](ui::Event& ev) {
                                 actions.OnAddContactMenu(MenuAnchorBelow(ev));
                               }));
        ctor.BindEventCallback("find_someone", DataEvent<>([&actions]() { actions.OnFindSomeone(); }));
        ctor.BindEventCallback("call_contact_voice",
                               DataEvent<>([this]() { actions_.OnCallContact(state_.selected.id.c_str(), false); }));
        ctor.BindEventCallback("call_contact_video",
                               DataEvent<>([this]() { actions_.OnCallContact(state_.selected.id.c_str(), true); }));
        ctor.BindEventCallback("block_member", DataEvent<>([&actions]() { actions.OnBlockMember(); }));
        ctor.BindEventCallback("copy_contact_id", DataEvent<>([&actions]() { actions.OnCopyId(); }));
        ctor.BindEventCallback("share_contact",
                               DataEventAt([&actions](ui::Event& ev) { actions.OnShareContact(MenuAnchorBelow(ev)); }));
        ctor.BindEventCallback("share_friend",
                               DataEventAt([&actions](ui::Event& ev) { actions.OnShareFriend(MenuAnchorBelow(ev)); }));
        ctor.BindEventCallback("share_qr_image",
                               DataEventAt([&actions](ui::Event& ev) { actions.OnShareQrImageAt(TapRectOf(ev)); }));
        ctor.BindEventCallback("share_card_file",
                               DataEventAt([&actions](ui::Event& ev) { actions.OnShareCardFileAt(TapRectOf(ev)); }));
        ctor.BindEventCallback("save_qr_image", DataEvent<>([&actions]() { actions.OnSaveQrImage(); }));
        ctor.BindEventCallback("toggle_trust_friendly", DataEvent<>([&actions]() { actions.OnToggleTrustFriendly(); }));
        ctor.BindEventCallback("tap_contact_avatar", DataEvent<>([&actions]() { actions.OnTapAvatar(); }));
        ctor.BindEventCallback("toggle_star", DataEvent<>([&actions]() { actions.OnToggleStar(); }));
        ctor.BindEventCallback("block_contact", DataEvent<>([&actions]() { actions.OnBlockSelected(); }));
        ctor.BindEventCallback("unblock_contact", DataEvent<>([&actions]() { actions.OnUnblockSelected(); }));
        ctor.BindEventCallback("remove_contact", DataEvent<>([&actions]() { actions.OnRemoveContact(); }));
        ctor.BindEventCallback("open_thread",
                               DataEvent<std::string>([&actions](const std::string& id) { actions.OnOpenThread(id); }));
        ctor.BindEventCallback("on_search_changed", DataEventAt([this](ui::Event& ev) {
                                 TakeEventValue(ev, state_.search_query);
                                 actions_.OnSearchChanged();
                                 DismissKeyboardOnReturn(ev);
                               }));
        ctor.BindEventCallback("on_contact_field_changed",
                               DataEvent<>([&actions]() { actions.OnContactFieldChanged(); }));
        ctor.BindEventCallback("on_contact_field_left", DataEvent<>([&actions]() { actions.OnContactFieldLeft(); }));
        ctor.BindEventCallback("admin_menu", DataEvent<>([&actions]() { actions.OnGroupAdminMenu(); }));
        ctor.BindEventCallback("admin_remove_added", DataEvent<>([&actions]() { actions.OnGroupAdminRemoveAdded(); }));
        ctor.BindEventCallback("admin_reinvite_removed",
                               DataEvent<>([&actions]() { actions.OnGroupAdminReinviteRemoved(); }));
        ctor.BindEventCallback("admin_reinvite", DataEvent<>([&actions]() { actions.OnGroupAdminReinvite(); }));
        ctor.BindEventCallback("admin_remove", DataEvent<>([&actions]() { actions.OnGroupAdminRemove(); }));
        ctor.BindEventCallback("admin_set_admin", DataEvent<>([&actions]() { actions.OnGroupAdminSetAdmin(); }));
        ctor.BindEventCallback("refresh_contact", DataEvent<>([&actions]() { actions.OnRefreshContact(); }));
        ctor.BindEventCallback("add_search_changed", DataEventAt([this](ui::Event& ev) {
                                 TakeEventValue(ev, state_.add_query);
                                 actions_.OnAddSearchChanged();
                                 DismissKeyboardOnReturn(ev);
                               }));
        ctor.BindEventCallback("add_pick",
                               DataEvent<std::string>([&actions](const std::string& i) { actions.OnAddPick(i); }));
        ctor.BindEventCallback("add_action",
                               DataEvent<std::string>([&actions](const std::string& a) { actions.OnAddAction(a); }));
        ctor.BindEventCallback("add_copy_id", DataEvent<>([&actions]() { actions.OnAddCopyId(); }));
        ctor.BindEventCallback("add_share",
                               DataEventAt([&actions](ui::Event& ev) { actions.OnAddShareAt(TapRectOf(ev)); }));
        ctor.BindEventCallback(
            "new_chat_pick", DataEvent<std::string>([&actions](const std::string& id) { actions.OnNewChatPick(id); }));
        ctor.BindEventCallback("new_chat_action", DataEvent<std::string>([&actions](const std::string& a) {
                                 actions.OnNewChatAction(a);
                               }));
        ctor.BindEventCallback("new_chat_search_changed", DataEventAt([this](ui::Event& ev) {
                                 TakeEventValue(ev, state_.new_chat_query);
                                 actions_.OnNewChatSearchChanged();
                                 DismissKeyboardOnReturn(ev);
                               }));
        ctor.BindEventCallback("blocked_unblock", DataEvent<std::string>([&actions](const std::string& id) {
                                 actions.OnUnblockListed(id);
                               }));
        ctor.BindEventCallback("blocked_open_contact", DataEvent<std::string>([&actions](const std::string& id) {
                                 actions.OnOpenBlockedContact(id);
                               }));
        ctor.BindEventCallback("open_group_list", DataEvent<>([&actions]() { actions.OpenGroupList(); }));
        ctor.BindEventCallback("group_list_open", DataEvent<std::string>([&actions](const std::string& id) {
                                 actions.OnGroupListOpen(id);
                               }));
        // The strip says which list it drives: contacts_index_at('new_chat'); no argument is the Contacts tab.
        ctor.BindEventCallback("contacts_index_at",
                               [this](ui::DataModelHandle, ui::Event& ev, const ui::VariantList& args) {
                                 OnIndexAt(ev, EventArgAsString(args, 0).value_or("contacts"));
                               });
        ctor.BindEventCallback("contacts_index_end", DataEventAt([this](ui::Event&) { OnIndexEnd(); }));
        // The wide Contacts list's hover buttons (contacts_wide.rml): what a left swipe does on the phone's New chat
        // rows (Info, Voice, Video, More), as `contact_row_action('voice', contact.id)`.
        ctor.BindEventCallback("contact_row_action",
                               [&actions](ui::DataModelHandle, ui::Event& ev, const ui::VariantList& args) {
                                 const std::optional<std::string> action = EventArgAsString(args, 0);
                                 const std::optional<std::string> id = EventArgAsString(args, 1);
                                 if (!action || !id) {
                                   return;
                                 }
                                 ev.StopPropagation(); // the button sits in a row that selects the contact
                                 actions.OnContactRowAction(*id, *action, MenuAnchorBelow(ev));
                               });
      });

  if (registered && !row_menu_registered_) {
    row_menu_registered_ = true;
    // A right click on a wide Contacts row opens the swipe's four actions as a menu (the actions say when there is
    // none, e.g. on a phone, where the long press keeps doing nothing on a contact row).
    ContextMenuHost::Instance().RegisterProvider(
        [this, token = lifetime_.token(), snapshot = lifetime_.Snapshot()](const ContextMenuRequest& request) {
          if (!pp::Lifetime::Alive(token, snapshot)) {
            return std::vector<ContextMenuAction>{};
          }
          for (ui::Element* cur = request.target; cur != nullptr; cur = cur->GetParentNode()) {
            if (cur->HasAttribute("contact-id")) {
              return actions_.ContactRowMenu(std::string(cur->GetAttribute("contact-id", ui::String()).c_str()));
            }
          }
          return std::vector<ContextMenuAction>{};
        });
  }
  return registered;
}

void ContactsModel::Dirty(const char* key) {
  DataModelHost::Instance().Dirty(kModel, key);
}

void ContactsModel::DirtyAll() {
  for (const char* key : {"contacts",
                          "contact_sections",
                          "contact_index",
                          "contact_index_bubble",
                          "search_query",
                          "compact_layout",
                          "advanced",
                          "selected",
                          "admin_shown",
                          "group_role_shown",
                          "group_role_text",
                          "admin_can_reinvite",
                          "admin_can_remove",
                          "admin_can_set_admin",
                          "admin_is_admin",
                          "admin_reinvite_note",
                          "admin_can_remove_added",
                          "admin_remove_added_label",
                          "admin_can_reinvite_removed",
                          "admin_reinvite_removed_label"}) {
    Dirty(key);
  }
}

QrDisplay ContactsModel::QrSide(const bool compact) const {
  return QrDisplayFor(compact, context_);
}

std::vector<NewChatSectionRow> ContactsModel::ContactSections(std::vector<ContactListRow> rows) {
  std::stable_sort(rows.begin(), rows.end(), [](const ContactListRow& a, const ContactListRow& b) {
    return NameIndexLess(a.title.c_str(), b.title.c_str());
  });
  std::vector<NewChatSectionRow> sections;
  for (ContactListRow& row : rows) {
    const ui::String letter(1, NameIndexLetter(row.title.c_str()));
    if (sections.empty() || sections.back().letter != letter) {
      sections.push_back({letter, {}});
    }
    sections.back().rows.push_back(std::move(row));
  }
  return sections;
}

std::vector<IndexLetterRow> ContactsModel::ContactIndexLetters(const std::vector<NewChatSectionRow>& sections) {
  std::vector<IndexLetterRow> letters;
  for (const char letter : kIndexLetters) {
    const bool present = std::any_of(sections.begin(), sections.end(), [&](const NewChatSectionRow& section) {
      return section.letter.size() == 1 && section.letter[0] == letter;
    });
    letters.push_back({ui::String(1, letter), present});
  }
  return letters;
}

int ContactsModel::ContactSectionForLetter(const std::vector<NewChatSectionRow>& sections, const char letter) {
  if (sections.empty()) {
    return -1;
  }
  const size_t wanted = kIndexLetters.find(letter);
  for (size_t i = 0; i < sections.size(); ++i) {
    const size_t at = sections[i].letter.empty() ? std::string_view::npos : kIndexLetters.find(sections[i].letter[0]);
    if (wanted != std::string_view::npos && at != std::string_view::npos && at >= wanted) {
      return static_cast<int>(i);
    }
  }
  return static_cast<int>(sections.size()) - 1;
}

void ContactsModel::OnIndexAt(ui::Event& ev, const std::string& target) {
  ui::Element* strip = ev.GetCurrentElement();
  if (!strip) {
    return;
  }
  // The letter whose centre is nearest the finger (above the first or below the last picks that end).
  const float y = static_cast<float>(ev.GetParameter<int>("mouse_y", 0));
  ui::ElementList letters;
  strip->QuerySelectorAll(letters, ".contacts-index-letter");
  int nearest = -1;
  float nearest_distance = 0.f;
  for (size_t i = 0; i < letters.size() && i < kIndexLetters.size(); ++i) {
    const float centre = letters[i]->GetAbsoluteOffset(ui::BoxArea::Border).y +
                         letters[i]->GetBox().GetSize(ui::BoxArea::Border).y * 0.5f;
    const float distance = std::abs(centre - y);
    if (nearest < 0 || distance < nearest_distance) {
      nearest = static_cast<int>(i);
      nearest_distance = distance;
    }
  }
  if (nearest < 0) {
    return;
  }
  const char letter = kIndexLetters[static_cast<size_t>(nearest)];
  if (state_.contact_index_bubble != ui::String(1, letter)) {
    state_.contact_index_bubble = ui::String(1, letter);
    Dirty("contact_index_bubble");
  }
  ScrollIndexListTo(strip, target, target == "new_chat" ? state_.new_chat_sections : state_.contact_sections, letter);
}

void ContactsModel::ScrollIndexListTo(ui::Element* strip, const std::string& target,
                                      const std::vector<NewChatSectionRow>& sections, const char letter) {
  // Scroll so the section's header sits just under the bar (the list view's top padding).
  const bool new_chat = target == "new_chat";
  const int section = ContactSectionForLetter(sections, letter);
  ui::Element* panel = strip ? strip->GetParentNode() : nullptr;
  ui::Element* view = panel ? panel->QuerySelector(new_chat ? ".nc-scroll" : ".contacts-list-view") : nullptr;
  if (section < 0 || !view) {
    return;
  }
  ui::ElementList headers;
  view->QuerySelectorAll(headers, new_chat ? ".nc-section-header" : ".contacts-section-header");
  if (static_cast<size_t>(section) >= headers.size()) {
    return;
  }
  const float header_top = headers[static_cast<size_t>(section)]->GetAbsoluteOffset(ui::BoxArea::Border).y;
  const float view_top = view->GetAbsoluteOffset(ui::BoxArea::Border).y;
  const float under_bar = view->GetBox().GetEdge(ui::BoxArea::Padding, ui::BoxEdge::Top);
  const float max_top = std::max(0.f, view->Scroll().GetScrollHeight() - view->GetClientHeight());
  view->Scroll().SetScrollTop(
      std::clamp(view->Scroll().GetScrollTop() + header_top - view_top - under_bar, 0.f, max_top));
}

void ContactsModel::OnIndexEnd() {
  if (!state_.contact_index_bubble.empty()) {
    state_.contact_index_bubble = "";
    Dirty("contact_index_bubble");
  }
}

} // namespace pp::dude::view
