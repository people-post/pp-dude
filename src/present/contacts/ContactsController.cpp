#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "present/contacts/ContactsController.h"
#include "present/ErrorText.h"
#include "view/ViewSystem.h"

#include "present/AccountGate.h"
#include "present/ContactCardShare.h"
#include "config/SessionStore.h"
#include "core/product/DeploymentProfile.h"
#include "core/product/DevTools.h"
#include "core/types/ContactLimits.h"

#include "account/ContactLocator.h"

#include "view/BadgeAggregator.h"
#include "core/crypto/CryptoUtil.h"
#include "delivery/PskFingerprint.h"
#include "core/net/certificate/RelayOrigins.h"
#include "delivery/DirectChatTargetFromContact.h"
#include "delivery/types/MessagingJson.h"
#include "core/people/types/DirectoryJson.h"
#include "core/people/types/ShortPersonId.h"
#include "platform/ui/RmlUi_Backend.h"
#include "present/AccountInvite.h"
#include "present/QrPng.h"
#include "view/QrSvg.h"
#include "present/QrBrightness.h"
#include "view/QrDisplay.h"
#include "present/QrShownMetrics.h"
#include "conversation/types/ThreadTypes.h"
#include "core/people/AvatarGlyph.h"
#include "core/people/CardKeys.h"
#include "core/people/card/Card.h"
#include "platform/PlatformShareFile.h"
#include "core/people/ContactJson.h"
#include "core/people/ContactTypes.h"
#include "common/runtime/AppRuntime.h"
#include "core/people/ContactIdentity.h"
#include "core/people/DirectoryHitRank.h"
#include "core/people/PeopleLookupFailure.h"
#include "view/contacts/AddFromSearchDecision.h"
#include "core/error/AppError.h"
#include "core/people/PeerDisplayLabel.h"
#include "view/Clipboard.h"
#include "view/ContextMenuHost.h"
#include "view/TapAnchor.h"
#include "common/Utilities.h"
#include "core/base/Metrics.h"
#include "present/ChatSessionPorts.h"
#include "core/people/ContactReachability.h"
#include "messaging/hub/MessagingContactsPorts.h"
#include "present/UnlockEnsurePorts.h"
#include "view/UiEditSession.h"
#include "view/NameIndex.h"
#include "view/NewChatList.h"
#include "view/UserFeedback.h"

#include "view/ShellTypes.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <string_view>
#include <utility>
#include <cctype>
#include <sstream>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

constexpr uint32_t kContactDebounceMs = 400;
/** Typing paused this long (and saved): the edit is over, the "Note saved" pill shows (once, RemarkSaveNotice). */
constexpr uint32_t kRemarkNoticeQuietMs = 1500;

std::string MultiaddrsToText(const std::vector<std::string>& multiaddrs) {
  std::ostringstream out;
  for (size_t i = 0; i < multiaddrs.size(); ++i) {
    if (i > 0) {
      out << '\n';
    }
    out << multiaddrs[i];
  }
  return out.str();
}

std::string MultiaddrsSummary(const std::vector<std::string>& multiaddrs) {
  if (multiaddrs.empty()) {
    return {};
  }
  if (multiaddrs.size() == 1) {
    return ViewText("contacts.addresses_one");
  }
  return ViewText("contacts.addresses_many", {{"count", std::to_string(multiaddrs.size())}});
}

bool IsContactDetailTransientActive(const ShellChromeSnapshot& chrome) {
  return chrome.contact_detail_transient;
}

std::string IdentityKindLabel(const mesh::ContactIdKind kind) {
  switch (kind) {
    case mesh::ContactIdKind::Account:
      return ViewText("contacts.id_kind.account");
    case mesh::ContactIdKind::PeerId:
      return ViewText("contacts.id_kind.peer");
    case mesh::ContactIdKind::Blockchain:
      return ViewText("contacts.id_kind.blockchain");
    case mesh::ContactIdKind::Custom:
      return ViewText("contacts.id_kind.custom");
  }
  return ViewText("contacts.id_kind.generic");
}

std::string TrustDisplayLabel(const TrustLevel level) {
  switch (level) {
    case TrustLevel::Friendly:
      return ViewText("contacts.trust.friendly");
    case TrustLevel::Blocked:
      return ViewText("contacts.trust.blocked");
    case TrustLevel::Unknown:
      return ViewText("contacts.trust.unknown");
  }
  return ViewText("contacts.trust.unknown");
}

std::string PrimaryIdentityValue(const Contact& contact) {
  if (const std::string account = PrimaryIdOfKind(contact, mesh::ContactIdKind::Account); !account.empty()) {
    return account;
  }
  if (const std::string peer = PrimaryIdOfKind(contact, mesh::ContactIdKind::PeerId); !peer.empty()) {
    return peer;
  }
  for (const mesh::ContactId& id : contact.ids) {
    if (id.primary) {
      return id.value;
    }
  }
  if (!contact.ids.empty()) {
    return contact.ids.front().value;
  }
  return {};
}

/** The last 6 characters of an id: enough to tell people apart without showing the whole id. */
std::string LastSixChars(const std::string& id) {
  constexpr size_t kKeep = 6;
  return id.size() <= kKeep ? id : id.substr(id.size() - kKeep);
}

std::string ChannelLabel(const ThreadChannel channel) {
  switch (channel) {
    case ThreadChannel::E2e:
      return ViewText("contacts.channel.secure");
    case ThreadChannel::E2ePublic:
      return ViewText("contacts.channel.public");
    case ThreadChannel::None:
      return ViewText("contacts.channel.chat");
  }
  return ViewText("contacts.channel.chat");
}

std::string ThreadKindClass(const ThreadChannel channel) {
  switch (channel) {
    case ThreadChannel::E2e:
      return "private";
    case ThreadChannel::E2ePublic:
      return "public";
    case ThreadChannel::None:
      return "ai";
  }
  return "ai";
}

ContactsController::ContactListRow ToContactListRow(const Contact& contact, const MessagingContactsPorts& ports) {
  ContactsController::ContactListRow row;
  row.id = contact.id.c_str();
  const std::string title = ContactEffectiveTitle(contact);
  row.title = title.empty() ? ViewText("people_picker.unnamed").c_str() : title.c_str();
  row.subtitle = PrimaryIdentityValue(contact).c_str();
  if (row.subtitle.empty() && !contact.server_nickname.empty() && contact.server_nickname != contact.display_name) {
    row.subtitle = contact.server_nickname.c_str();
  }
  {
    const std::string primary = PrimaryIdentityValue(contact);
    row.short_id = (primary.empty() ? row.subtitle.c_str() : LastSixChars(primary).c_str());
  }
  row.trust = TrustLevelToString(contact.trust).c_str();
  if (ports.contact_icon_local_path) {
    const std::string path = ports.contact_icon_local_path(contact);
    if (!path.empty()) {
      row.has_icon = true;
      row.icon_src = path.c_str();
    }
  }
  {
    // Colour seeded with the person's id, as on every other screen: one person, one colour everywhere.
    const AvatarGlyph glyph =
        MakeAvatarGlyph(title.empty() ? ViewText("people_picker.unnamed") : title, ContactAvatarStableId(contact));
    row.avatar_letter = glyph.letter.c_str();
    row.avatar_tone = glyph.tone;
  }
  if (ports.ensure_contact_icon_cached && contact.remote.icon && !contact.remote.icon->url.empty()) {
    ports.ensure_contact_icon_cached(contact);
  }
  if (ports.snapshot && ports.snapshot().initialized && ports.sum_unread_for_contact) {
    row.unread_count = ports.sum_unread_for_contact(contact.id);
    row.unread_display = FormatBadgeCount(row.unread_count).c_str();
  }
  return row;
}

} // namespace

bool ContactMatchesQuery(const Contact& contact, const std::string& query) {
  if (query.empty()) {
    return true;
  }
  if (TextMatchesQuery(ContactEffectiveTitle(contact), query) || TextMatchesQuery(contact.display_name, query) ||
      TextMatchesQuery(contact.server_nickname, query)) {
    return true;
  }
  // Account IDs match as plain text (a fragment of the ID), not by initials.
  const auto lower = [](std::string text) {
    for (char& c : text) {
      c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return text;
  };
  const std::string needle = lower(query);
  for (const mesh::ContactId& id : contact.ids) {
    if (lower(id.value).find(needle) != std::string::npos) {
      return true;
    }
  }
  return false;
}

ContactsController::ContactDetail ToContactDetail(const Contact& contact, const MessagingContactsPorts& ports) {
  ContactsController::ContactDetail detail;
  detail.id = contact.id.c_str();
  const std::string title = ContactEffectiveTitle(contact);
  detail.title = title.empty() ? ViewText("people_picker.unnamed").c_str() : title.c_str();
  detail.display_name = contact.local.display_name.c_str();
  detail.nickname = contact.remote.nickname.c_str();
  detail.name_placeholder = ViewText("contacts.remark.placeholder").c_str();
  if (!contact.remote.nickname.empty()) {
    detail.their_nickname = ViewText("contacts.remark.their_nickname", {{"nickname", contact.remote.nickname}}).c_str();
  }
  detail.account_id = PrimaryIdOfKind(contact, mesh::ContactIdKind::Account).c_str();
  detail.peer_id = PrimaryIdOfKind(contact, mesh::ContactIdKind::PeerId).c_str();
  if (!detail.account_id.empty()) {
    detail.subtitle = ShortPersonId(detail.account_id.c_str()).c_str();
  } else if (!detail.peer_id.empty()) {
    detail.subtitle = ShortPersonId(detail.peer_id.c_str()).c_str();
  }
  {
    const std::string primary = PrimaryIdentityValue(contact);
    detail.short_id = primary.empty() ? detail.subtitle : ui::String(LastSixChars(primary).c_str());
  }
  detail.trust = TrustDisplayLabel(contact.trust).c_str();
  detail.trust_key = TrustLevelToString(contact.trust).c_str();
  {
    // "Share with others": the account text and the locator both name the Account ID, and carry the friend's own
    // nickname, never the remark.
    detail.share_account_id = ContactAccountId(contact).value_or("");
    detail.share_locator = ContactShareLocator(contact);
    detail.can_share_account = !detail.share_account_id.empty();
    detail.can_share_qr = !detail.share_locator.empty();
  }
  if (ports.contact_icon_local_path) {
    const std::string path = ports.contact_icon_local_path(contact);
    if (!path.empty()) {
      detail.has_icon = true;
      detail.icon_src = path.c_str();
    }
  }
  {
    // Colour seeded with the person's id, as on every other screen: one person, one colour everywhere.
    const AvatarGlyph glyph =
        MakeAvatarGlyph(title.empty() ? ViewText("people_picker.unnamed") : title, ContactAvatarStableId(contact));
    detail.avatar_letter = glyph.letter.c_str();
    detail.avatar_tone = glyph.tone;
  }
  if (ports.ensure_contact_icon_cached && contact.remote.icon && !contact.remote.icon->url.empty()) {
    ports.ensure_contact_icon_cached(contact);
  }
  if (ports.contact_relay) {
    const ContactRelayLine relay = DescribeContactRelay(ports.contact_relay(contact));
    detail.relay_host = relay.relay.c_str();
    detail.relay_reach = relay.reach.c_str();
  }
  if (contact.remote.fetched_at > 0) {
    detail.remote_updated = ViewText("contacts.from_directory").c_str();
  } else {
    detail.remote_updated = ViewText("contacts.not_synced").c_str();
  }

  detail.identities.reserve(contact.ids.size());
  for (const mesh::ContactId& id : contact.ids) {
    ContactsController::ContactIdentityRow row;
    row.label = IdentityKindLabel(id.kind).c_str();
    row.value = id.value.c_str();
    row.kind = ContactIdKindToString(id.kind).c_str();
    row.is_primary = id.primary;
    detail.identities.push_back(std::move(row));
  }

  if (ports.snapshot && ports.snapshot().initialized) {
    const std::string account_id = PrimaryIdOfKind(contact, mesh::ContactIdKind::Account);
    if (!account_id.empty() && ports.get_signing_key) {
      if (auto key = ports.get_signing_key(ContactIdKindToString(mesh::ContactIdKind::Account), account_id)) {
        if (auto bytes = RawSigningPublicKey(key->signing_public_key_b64)) {
          if (auto digest = PskFingerprint::Compute(*bytes)) {
            detail.signing_fingerprint = PskFingerprint::FormatDisplay(*digest).c_str();
          }
        }
      }
    }

    if (ports.list_threads) {
      if (auto threads = ports.list_threads()) {
        for (const Thread& thread : *threads) {
          if (thread.kind != ThreadKind::Direct) {
            continue;
          }
          const bool matches = std::find(thread.participant_contact_ids.begin(), thread.participant_contact_ids.end(),
                                         contact.id) != thread.participant_contact_ids.end();
          if (!matches) {
            continue;
          }
          ContactsController::ContactThreadRow row;
          row.id = thread.id.c_str();
          row.title = thread.title.empty() ? ChannelLabel(thread.channel).c_str() : thread.title.c_str();
          row.channel_label = ChannelLabel(thread.channel).c_str();
          row.kind = ThreadKindClass(thread.channel).c_str();
          row.unread_count = thread.unread_count;
          row.unread_display = FormatBadgeCount(thread.unread_count).c_str();
          detail.threads.push_back(std::move(row));
        }
        std::sort(detail.threads.begin(), detail.threads.end(),
                  [](const ContactsController::ContactThreadRow& a, const ContactsController::ContactThreadRow& b) {
                    return a.channel_label < b.channel_label;
                  });
      }
    }
  }
  return detail;
}

namespace {

void ApplyMessagingEligibility(ContactsController::ContactDetail& detail, const Contact& contact,
                               const MessagingContactsPorts& ports) {
  detail.multiaddrs_text = MultiaddrsToText(contact.multiaddrs).c_str();
  detail.multiaddrs_summary = MultiaddrsSummary(contact.multiaddrs).c_str();
  const DirectChatTarget target = DirectChatTargetFromContact(contact, ThreadChannel::E2ePublic);
  if (target.peer_identity_value.empty()) {
    detail.can_message = false;
    detail.message_hint = ViewText("contacts.hint.add_id").c_str();
    return;
  }
  if (ports.snapshot && ports.snapshot().messaging_ready && ports.is_contact_reachable) {
    detail.can_message = ports.is_contact_reachable(contact);
    if (!detail.can_message) {
      // The offline demo app reaches nobody by design; the hint would sit on every contact.
      if (PeerLinkStatusVisible(kUiDemoBuild)) {
        detail.message_hint = ViewText("contacts.hint.not_dialable").c_str();
      }
      return;
    }
    if (contact.multiaddrs.empty()) {
      detail.message_hint = ViewText("contacts.hint.relay_pinned").c_str();
    } else {
      detail.message_hint = "";
    }
    return;
  }
  if (target.peer_identity_kind == ContactIdKindToString(mesh::ContactIdKind::PeerId) && contact.multiaddrs.empty()) {
    detail.can_message = false;
    detail.message_hint = ViewText("contacts.hint.direct_no_relay").c_str();
    return;
  }
  detail.can_message = true;
  if (contact.multiaddrs.empty()) {
    detail.message_hint = ViewText("contacts.hint.relay_direct").c_str();
  } else {
    detail.message_hint = "";
  }
}

} // namespace

ContactsController::ContactDetail MemberPreviewDetail(const std::string& account_id, const std::string& name,
                                                      const std::string& icon_src, const bool from_dm) {
  ContactsController::ContactDetail detail;
  const std::string title = name.empty() ? ViewText("people_picker.unnamed") : name;
  detail.title = title.c_str();
  detail.short_id = LastSixChars(account_id).c_str();
  detail.has_icon = !icon_src.empty();
  detail.icon_src = icon_src.c_str();
  // Same colour seed as everywhere else (the account id), so the avatar matches the one in the chat.
  const AvatarGlyph glyph = MakeAvatarGlyph(title, account_id);
  detail.avatar_letter = glyph.letter.c_str();
  detail.avatar_tone = glyph.tone;
  detail.member_preview = true;
  detail.member_account = account_id.c_str();
  detail.member_from_dm = from_dm;
  detail.can_message = from_dm; // opened from their own chat: they are being messaged right now
  return detail;
}

Contact BuildContactFromDetail(const Contact& existing, const ContactsController::ContactDetail& detail) {
  Contact contact = existing;
  // Only local annotations are editable from the detail form.
  contact.local.display_name = TruncateCodePoints(detail.display_name.c_str(), kMaxNicknameChars);
  SyncContactMirrors(contact);
  return contact;
}

ContactsController* ContactsController::installed_instance_ = nullptr;

void ContactsController::InstallInstance(ContactsController& controller) {
  installed_instance_ = &controller;
}

void ContactsController::ClearInstance() {
  installed_instance_ = nullptr;
}

ContactsController& ContactsController::Instance() {
  if (!installed_instance_) {
    throw std::runtime_error("ContactsController not installed");
  }
  return *installed_instance_;
}

ContactsController::ContactsController() {
  redirectLogger("ContactsController");
}

void ContactsController::BindContactsPorts(MessagingContactsPorts ports) {
  contacts_ports_ = std::move(ports);
}

void ContactsController::BindUnlockEnsure(UnlockEnsurePorts ports) {
  unlock_ensure_ = std::move(ports);
}

void ContactsController::BindChatPorts(ChatSessionPorts ports) {
  chat_ports_ = std::move(ports);
}

void ContactsController::BindShellNavigation(ShellNavigationPorts ports) {
  shell_navigation_ = std::move(ports);
}

void ContactsController::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_coordinator_ = std::move(ports);
}

void ContactsController::BindShellFeedback(ShellFeedbackPorts ports) {
  shell_feedback_ = std::move(ports);
}

void ContactsController::BindSurfaceNotify(ContactsSurfaceNotifyPorts ports) {
  surface_notify_ = std::move(ports);
}

void ContactsController::BindScanPorts(ScanPorts ports) {
  scan_ports_ = std::move(ports);
}

void ContactsController::BindAccountPorts(ContactsAccountPorts ports) {
  account_ports_ = std::move(ports);
}

void ContactsController::BindCallActions(CallActionsPorts ports) {
  call_actions_ = std::move(ports);
}

void ContactsController::BindSessionStore(SessionStore* store) {
  session_store_ = store;
}

std::vector<std::string> ContactsController::Starred() const {
  return session_store_ ? session_store_->Snapshot().profile_prefs.starred_contacts : std::vector<std::string>{};
}

ShellChromeSnapshot ContactsController::ChromeSnapshot() const {
  return shell_navigation_.snapshot ? shell_navigation_.snapshot() : ShellChromeSnapshot{};
}

ContactsSurfaceSnapshot ContactsController::BuildSurfaceSnapshot() const {
  ContactsSurfaceSnapshot snap;
  snap.detail_open = !view().selected.id.empty();
  // The Contacts tab badge is reserved for the tab's own queues (docs/ui/WINDOW_SHELL.md); chat unread is
  // the Sessions tab's badge. Summing the rows' unread here lit both tabs for every message (Kenneth,
  // 2026-10-07). The per-contact count stays on the rows.
  return snap;
}

void ContactsController::NotifySurfaceChanged() {
  if (surface_notify_.push_surface) {
    surface_notify_.push_surface(BuildSurfaceSnapshot());
  }
}

void ContactsController::ShowToast(const std::string& message, const ToastDuration duration) {
  if (shell_feedback_.show_toast) {
    shell_feedback_.show_toast(message, duration);
  }
}

void ContactsController::ShowConfirm(const std::string& title, const std::string& message,
                                     std::function<void(bool)> on_result, const bool destructive) {
  if (destructive && shell_feedback_.show_confirm_destructive) {
    shell_feedback_.show_confirm_destructive(title, message, std::move(on_result), {});
  } else if (shell_feedback_.show_confirm) {
    shell_feedback_.show_confirm(title, message, std::move(on_result), {});
  }
}

void ContactsController::NavigateToChatSession() {
  // On a phone the contact's page is pushed over a chat, a group's info, Add contact or New chat: they all go, or the
  // chat opens underneath and "Message" looks dead. Top of the stack first.
  LeavePages();
  CloseAddContactPage();
  CloseNewChatPage();
  SelectChatsToOpen();
  if (shell_navigation_.set_primary_pane) {
    shell_navigation_.set_primary_pane("chat");
  }
  if (chat_ports_.finalize_thread_display) {
    chat_ports_.finalize_thread_display();
  }
}

void ContactsController::OnContactRowAction(const std::string& contact_id, const std::string& action,
                                            const MenuAnchor& at) {
  if (action != "more") {
    OnNewChatSwipeAction(contact_id, action);
    return;
  }
  std::string title;
  std::vector<ContextMenuAction> actions = NewChatMoreActions(contact_id, &title);
  if (!actions.empty()) {
    ShowMenuAt(at, std::move(actions), title);
  }
}

void ContactsController::OnAddMemberContact() {
  // The usual add-by-Account-ID path (directory lookup, keys from it, never from the group); once added, the page
  // turns into the contact's own (AddContactFromHit selects it).
  if (!view().selected.member_preview) {
    return;
  }
  if (view().selected.member_from_card) {
    // Opened from a contact card: the card in hand makes the contact (it holds the keys; no directory is asked).
    OnAddMemberFromCard();
    return;
  }
  if (view().selected.member_from_dm && add_stranger_) {
    // From their 1:1 chat: the chat menu's own Add (the local directory copy; the chat goes to the new contact).
    OnAddMemberFromChat();
    return;
  }
  AddContactByQuery(view().selected.member_account.c_str());
}

void ContactsController::OnToggleTrustFriendly() {
  OnSetTrust(view().selected.trust_key == "friendly" ? "unknown" : "friendly");
}

void ContactsController::OnNewChatSearchChanged() {
  SyncNewChat();
  DirtyNewChat();
}

void ContactsController::OnGroupAdminRemoveAdded() {
  if (view().admin_can_remove_added && group_admin_.remove_added) {
    group_admin_.remove_added();
  }
}

void ContactsController::OnGroupAdminReinviteRemoved() {
  if (view().admin_can_reinvite_removed && group_admin_.reinvite_removed) {
    group_admin_.reinvite_removed();
  }
}

std::vector<ContextMenuAction> ContactsController::ContactRowMenu(const std::string& contact_id) {
  // The phone's long press keeps doing what it did (nothing on a contact row): only the wide layout has the menu.
  if (ChromeSnapshot().layout_mode == LayoutMode::Compact) {
    return {};
  }
  return ContactRowMenuActions(contact_id);
}

std::vector<ContextMenuAction> ContactsController::ContactRowMenuActions(const std::string& contact_id) {
  if (contact_id.empty()) {
    return {};
  }
  std::vector<ContextMenuAction> actions = {
      {"contact_info", ViewText("new_chat.swipe.info"), nullptr,
       [this, contact_id]() { OnNewChatSwipeAction(contact_id, "info"); }, "../icons/v2/info.svg"},
      {"contact_voice", ViewText("call.start.voice"), nullptr,
       [this, contact_id]() { OnNewChatSwipeAction(contact_id, "voice"); }, "../icons/v2/phone.svg"},
      {"contact_video", ViewText("call.start.video"), nullptr,
       [this, contact_id]() { OnNewChatSwipeAction(contact_id, "video"); }, "../icons/v2/video.svg"},
  };
  for (ContextMenuAction& more : NewChatMoreActions(contact_id)) {
    actions.push_back(std::move(more));
  }
  return actions;
}

void ContactsController::SetShowAdvanced(const bool advanced) {
  if (view().advanced == advanced) {
    return;
  }
  view().advanced = advanced;
  model_.Dirty("advanced");
}

void ContactsController::SyncLayoutMode() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  const bool compact = chrome.layout_mode == LayoutMode::Compact;
  if (view().compact_layout == compact) {
    return;
  }

  view().compact_layout = compact;
  if (!compact) {
    if (IsContactDetailTransientActive(chrome) && shell_navigation_.pop_transient) {
      shell_navigation_.pop_transient();
    }
    if (!view().selected.id.empty() && shell_navigation_.set_primary_pane) {
      shell_navigation_.set_primary_pane("contact_detail");
    }
  } else if (!view().selected.id.empty()) {
    if (shell_navigation_.clear_primary_pane) {
      shell_navigation_.clear_primary_pane();
    }
    if (!IsContactDetailTransientActive(chrome)) {
      PushDetailPage(std::nullopt);
    }
  } else if (IsContactDetailTransientActive(chrome) && shell_navigation_.pop_transient) {
    shell_navigation_.pop_transient();
  }
  DirtyAll();
}

void ContactsController::SyncFromStore() {
  view().contacts.clear();
  view().contact_sections.clear();
  view().contact_index.clear();
  view().contact_index_bubble = "";
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized) {
    return;
  }

  const std::string query = util::Trim(view().search_query.c_str());
  Roe<std::vector<Contact>> stored = contacts_ports_.list_contacts
                                         ? contacts_ports_.list_contacts()
                                         : Roe<std::vector<Contact>>::error(Error("contacts port unavailable"));
  if (!stored) {
    return;
  }

  const std::vector<std::string> starred = Starred();
  std::vector<ContactListRow> rows;
  rows.reserve(stored->size());
  for (const Contact& contact : *stored) {
    if (ContactMatchesQuery(contact, query)) {
      rows.push_back(ToContactListRow(contact, contacts_ports_));
      rows.back().starred = StarRank(starred, contact.id) >= 0;
    }
  }
  view().contact_sections = ContactsModel::ContactSections(std::move(rows));
  view().contact_index = ContactsModel::ContactIndexLetters(view().contact_sections);
  for (const NewChatSectionRow& section : view().contact_sections) {
    view().contacts.insert(view().contacts.end(), section.rows.begin(), section.rows.end());
  }
}

void ContactsController::SyncLists() {
  SyncFromStore();
  model_.Dirty("contacts"); // a rebuilt list is redrawn only once its variables are marked
  model_.Dirty("contact_sections");
  model_.Dirty("contact_index");
  if (new_chat_open_) {
    SyncNewChat();
    DirtyNewChat();
  }
  if (blocked_open_) {
    SyncBlocked();
    DirtyBlocked();
  }
  // The Groups row's count, and the page when it is up — only while one of them is on screen: this runs at every
  // incoming message, and the groups are read from the store (Contacts and New chat read them again when shown).
  if (GroupsShown()) {
    SyncGroupList();
    DirtyGroupList();
  }
}

void ContactsController::SetAccountSync(const bool syncing, const bool delayed) {
  if (view().account_sync_syncing == syncing && view().account_sync_delayed == delayed) {
    return;
  }
  view().account_sync_syncing = syncing;
  view().account_sync_delayed = delayed;
  model_.Dirty("account_sync_syncing");
  model_.Dirty("account_sync_delayed");
}

void ContactsController::OnContactsChanged() {
  SyncLists(); // only the lists: an open page's fields (a remark being typed) are left as they are
}

void ContactsController::Refresh() {
  FlushPending();
  SyncLists();
  if (!view().selected.id.empty()) {
    LoadSelectedDetail(view().selected.id.c_str());
  }
  DirtyAll();
  // Do not call context_->Update() here: Refresh runs from UI PostTasks (thread/message
  // notify, directory shadow reply) that can interleave with SyncLayout remounts.
  NotifySurfaceChanged();
}

void ContactsController::ShowContacts() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (chrome.layout_mode != LayoutMode::Compact) {
    if (shell_navigation_.select_nav_tab) {
      shell_navigation_.select_nav_tab(NavTab::Contacts);
    }
    return;
  }
  if (chrome.top_page_key == "contacts" || !shell_navigation_.push_transient) {
    return;
  }
  OnNavTabActivated();
  PushContactsPage();
}

void ContactsController::PushContactsPage() {
  if (shell_navigation_.push_transient) {
    contacts_page_ids_.push_back(shell_navigation_.push_transient(PaneSpec{.key = "contacts", .hides_tab_bar = true}));
  }
}

std::string ContactsController::PageTitle(const std::string& key, const int page_id) const {
  if (key == "contact_detail") {
    if (page_id == shown_detail_page_) {
      return view().selected.title.c_str();
    }
    const auto covered = covered_details_.find(page_id);
    return covered != covered_details_.end() ? std::string(covered->second.selected.title.c_str()) : std::string();
  }
  if (key == "contacts") {
    return ViewText("nav.contacts");
  }
  if (key == "new_chat") {
    return ViewText("new_chat.title");
  }
  if (key == "add_contact") {
    return ViewText("contacts.add");
  }
  if (key == "blocked_people") {
    return ViewText("contacts.blocked.title");
  }
  if (key == "group_list") {
    return ViewText("groups.title");
  }
  return {};
}

void ContactsController::OnContactsPagePopped(const int page_id) {
  std::erase(contacts_page_ids_, page_id);
}

void ContactsController::OnLayoutModeChanged() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (chrome.layout_mode == LayoutMode::Compact) {
    if (chrome.nav_tab != NavTab::Contacts) {
      return;
    }
    // Phones have no Contacts tab: Chats, with the list pushed over it and the contact the wide pane showed over that.
    if (shell_navigation_.select_nav_tab) {
      shell_navigation_.select_nav_tab(NavTab::Sessions);
    }
    PushContactsPage();
    SyncLayoutMode();
  } else {
    // The wide layout has the Contacts tab: a Contacts page on the shown stack (the shell dropped the other tabs')
    // becomes it, with what was over it.
    const bool was_shown = !contacts_page_ids_.empty();
    for (const int page_id : std::vector<int>(contacts_page_ids_)) {
      if (shell_navigation_.close_transient) {
        shell_navigation_.close_transient(page_id);
      }
    }
    contacts_page_ids_.clear();
    if (was_shown && shell_navigation_.select_nav_tab) {
      shell_navigation_.select_nav_tab(NavTab::Contacts);
    }
    if (ChromeSnapshot().nav_tab == NavTab::Contacts) {
      SyncLayoutMode();
    }
  }
}

void ContactsController::OnNavTabActivated() {
  FlushPending();
  if (!DetailPageOpen()) {
    // A contact page kept on a tab's stack (projects/nav-stacks NV002) still shows the person it was pushed for.
    view().selected = {};
  }
  contact_dirty_ = false;
  debounce_deadline_ms_ = 0;
  view().search_query = "";
  view().compact_layout = ChromeSnapshot().layout_mode == LayoutMode::Compact;
  SyncFromStore();
  SyncGroupList();
  DirtyGroupList();
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OnBlockSelected() {
  const std::string name =
      view().selected.title.empty() ? ViewText("contacts.this_contact") : std::string(view().selected.title.c_str());
  ShowConfirm(
      ViewText("contacts.block_confirm_title"), ViewText("contacts.block_confirm_body", {{"name", name}}),
      [](const bool ok) {
        if (ok) {
          Instance().OnSetTrust("blocked");
        }
      },
      true);
}

void ContactsController::LoadSelectedDetail(const std::string& contact_id) {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || !contacts_ports_.get_contact) {
    view().selected = {};
    return;
  }
  auto contact = contacts_ports_.get_contact(contact_id);
  if (!contact || !*contact) {
    view().selected = {};
    return;
  }
  view().selected = ToContactDetail(**contact, contacts_ports_);
  view().selected.starred = StarRank(Starred(), contact_id) >= 0;
  view().selected.refreshing = refreshing_contacts_.count(contact_id) > 0;
  ApplyMessagingEligibility(view().selected, **contact, contacts_ports_);
}

void ContactsController::UpdateMessagingEligibility(const Contact& contact) {
  ApplyMessagingEligibility(view().selected, contact, contacts_ports_);
}

void ContactsController::OnSelectContact(const std::string& contact_id) {
  FlushPending();
  // Phones: a contact page deeper in the stack (not on top) keeps what it shows; the new one is pushed over.
  std::optional<CoveredDetail> under = PagesAvailable() && !DetailPageOnTop() ? CoverDetail() : std::nullopt;
  ClearGroupAdminCard();
  LoadSelectedDetail(contact_id);
  if (view().selected.id.empty()) {
    if (under) {
      RestoreDetail(*under);
    }
    return;
  }
  MaybeRefreshContactCard(contact_id);
  if (contacts_ports_.refresh_contact_profile) {
    contacts_ports_.refresh_contact_profile(contact_id); // a changed photo or name shows up; silent when fresh
  }

  OpenContactDetailPane(std::move(under));
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OnShowMember(const std::string& account_id, const std::string& name,
                                      const std::string& icon_src, const bool from_dm) {
  if (account_id.empty()) {
    return;
  }
  FlushPending();
  std::optional<CoveredDetail> under = PagesAvailable() && !DetailPageOnTop() ? CoverDetail() : std::nullopt;
  ClearGroupAdminCard();
  view().selected = MemberPreviewDetail(account_id, name, icon_src, from_dm);
  OpenContactDetailPane(std::move(under));
  DirtyAll();
  NotifySurfaceChanged();
}

bool ContactsController::PagesAvailable() const {
  return ChromeSnapshot().layout_mode == LayoutMode::Compact && shell_navigation_.push_transient;
}

bool ContactsController::DetailPageOnTop() const {
  return IsContactDetailTransientActive(ChromeSnapshot());
}

std::optional<ContactsController::CoveredDetail> ContactsController::CoverDetail() const {
  if (shown_detail_page_ < 0) {
    return std::nullopt;
  }
  return CoveredDetail{.selected = view().selected, .admin = group_admin_};
}

void ContactsController::RestoreDetail(const CoveredDetail& under) {
  contact_dirty_ = false;
  debounce_deadline_ms_ = 0;
  if (!under.selected.member_preview && !under.selected.id.empty()) {
    LoadSelectedDetail(under.selected.id.c_str()); // read again: it may have changed while covered
  } else {
    view().selected = under.selected;
  }
  SetGroupAdminCard(under.admin); // the owner's card it had, or none
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::PushDetailPage(std::optional<CoveredDetail> under) {
  if (!shell_navigation_.push_transient) {
    return;
  }
  if (shown_detail_page_ >= 0) {
    // The contact page the model showed keeps its person (none was given: it comes back empty).
    covered_details_[shown_detail_page_] = under ? std::move(*under) : CoveredDetail{};
  }
  PaneSpec spec;
  spec.key = "contact_detail";
  shown_detail_page_ = shell_navigation_.push_transient(spec);
  detail_page_ids_.push_back(shown_detail_page_);
}

void ContactsController::PushPersonPage(const std::function<bool()>& fill) {
  FlushPending();
  std::optional<CoveredDetail> under = CoverDetail();
  ClearGroupAdminCard();
  if (!fill()) {
    if (under) {
      RestoreDetail(*under);
    }
    return;
  }
  view().compact_layout = true;
  PushDetailPage(std::move(under));
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OnPushContact(const std::string& contact_id) {
  if (!PagesAvailable()) {
    OnSelectContact(contact_id);
    return;
  }
  PushPersonPage([this, &contact_id]() {
    LoadSelectedDetail(contact_id);
    if (view().selected.id.empty()) {
      return false;
    }
    MaybeRefreshContactCard(contact_id);
    if (contacts_ports_.refresh_contact_profile) {
      contacts_ports_.refresh_contact_profile(contact_id);
    }
    return true;
  });
}

void ContactsController::OnPushMember(const std::string& account_id, const std::string& name,
                                      const std::string& icon_src, const bool from_dm) {
  if (!PagesAvailable()) {
    OnShowMember(account_id, name, icon_src, from_dm);
    return;
  }
  if (account_id.empty()) {
    return;
  }
  PushPersonPage([&]() {
    view().selected = MemberPreviewDetail(account_id, name, icon_src, from_dm);
    return true;
  });
}

void ContactsController::OnPushCard(const std::string& account_id, const ChatContactCardFields& card,
                                    const std::string& same_name_contact) {
  OnPushMember(account_id, card.display_name, /*icon_src=*/"", /*from_dm=*/false);
  if (!view().selected.member_preview || view().selected.member_account != account_id.c_str()) {
    return; // not opened (no account)
  }
  view().selected.member_from_card = true;
  view().selected.member_card_json = card.card_json;
  view().selected.member_card_name = card.display_name;
  view().selected.member_same_name =
      same_name_contact.empty() ? "" : ViewText("contacts.member.same_name", {{"name", same_name_contact}}).c_str();
  DirtyAll();
}

void ContactsController::RefreshMemberIcon(const std::function<std::string(const std::string&)>& icon_for) {
  if (!view().selected.member_preview || !icon_for) {
    return;
  }
  const std::string icon = icon_for(view().selected.member_account.c_str());
  if (icon == view().selected.icon_src.c_str()) {
    return;
  }
  view().selected.has_icon = !icon.empty();
  view().selected.icon_src = icon.c_str();
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::SelectChatsToOpen() {
  if (shell_navigation_.select_nav_tab_to_open) {
    shell_navigation_.select_nav_tab_to_open(NavTab::Sessions); // Chats' own chat is not shown again first
  } else if (shell_navigation_.select_nav_tab) {
    shell_navigation_.select_nav_tab(NavTab::Sessions);
  }
}

void ContactsController::LeavePages() {
  if (shell_navigation_.pop_all_transients) {
    shell_navigation_.pop_all_transients(); // each page's owner hears it go (OnDetailDismissed for a contact page)
  } else if (DetailPageOnTop() && shell_navigation_.pop_transient) {
    shell_navigation_.pop_transient();
  }
}

void ContactsController::SetGroupAdminCard(GroupAdminCard card) {
  group_admin_ = std::move(card);
  view().admin_can_reinvite = group_admin_.can_reinvite && group_admin_.reinvite;
  view().admin_can_remove = group_admin_.can_remove && group_admin_.remove;
  view().admin_can_set_admin = group_admin_.can_set_admin && group_admin_.set_admin;
  view().admin_is_admin = group_admin_.is_admin;
  view().admin_reinvite_note = group_admin_.reinvite_note.c_str();
  view().admin_can_remove_added = static_cast<bool>(group_admin_.remove_added);
  view().admin_remove_added_label = group_admin_.remove_added_label.c_str();
  view().admin_can_reinvite_removed = static_cast<bool>(group_admin_.reinvite_removed);
  view().admin_reinvite_removed_label = group_admin_.reinvite_removed_label.c_str();
  view().admin_shown = view().admin_can_reinvite || view().admin_can_set_admin || view().admin_can_remove ||
                       view().admin_can_remove_added || view().admin_can_reinvite_removed;
  view().group_role_text = group_admin_.role_text.c_str();
  view().group_role_shown = !group_admin_.role_text.empty();
  DirtyAll();
}

std::vector<ContextMenuAction> ContactsController::GroupAdminActions() {
  std::vector<ContextMenuAction> actions;
  auto add = [&actions](const char* id, std::string label, std::function<void()> run, const char* icon, bool danger) {
    ContextMenuAction action;
    action.id = id;
    action.label = std::move(label);
    action.run = std::move(run);
    action.icon = icon;
    action.danger = danger;
    actions.push_back(std::move(action));
  };
  if (view().admin_can_set_admin) {
    add(
        "admin_set_admin", ViewText(view().admin_is_admin ? "people_picker.remove_admin" : "people_picker.make_admin"),
        [this]() { OnGroupAdminSetAdmin(); }, "../icons/v2/shield.svg", false);
  }
  if (view().admin_can_reinvite) {
    add(
        "admin_reinvite", ViewText("people_picker.reinvite"), [this]() { OnGroupAdminReinvite(); },
        "../icons/v2/send.svg", false);
  }
  if (view().admin_can_reinvite_removed && group_admin_.reinvite_removed) {
    add(
        "admin_reinvite_removed", group_admin_.reinvite_removed_label, [this]() { group_admin_.reinvite_removed(); },
        "../icons/v2/send.svg", false);
  }
  if (view().admin_can_remove_added && group_admin_.remove_added) {
    add(
        "admin_remove_added", group_admin_.remove_added_label, [this]() { group_admin_.remove_added(); },
        "../icons/v2/user-minus.svg", true);
  }
  if (view().admin_can_remove) {
    add(
        "admin_remove", ViewText("people_picker.remove_from_group"), [this]() { OnGroupAdminRemove(); },
        "../icons/v2/user-minus.svg", true);
  }
  return actions;
}

void ContactsController::OnGroupAdminMenu() {
  std::vector<ContextMenuAction> actions = GroupAdminActions();
  if (actions.empty()) {
    return;
  }
  ShowMenuAt({}, std::move(actions), view().selected.title.c_str());
}

void ContactsController::ClearGroupAdminCard() {
  if (!view().admin_shown && !view().group_role_shown && !group_admin_.reinvite && !group_admin_.set_admin &&
      !group_admin_.remove && !group_admin_.remove_added && !group_admin_.reinvite_removed) {
    return;
  }
  group_admin_ = {};
  view().admin_shown = false;
  view().group_role_shown = false;
  view().group_role_text = "";
  view().admin_can_reinvite = false;
  view().admin_can_set_admin = false;
  view().admin_is_admin = false;
  view().admin_can_remove = false;
  view().admin_reinvite_note = "";
  view().admin_can_remove_added = false;
  view().admin_remove_added_label = "";
  view().admin_can_reinvite_removed = false;
  view().admin_reinvite_removed_label = "";
  DirtyAll();
}

void ContactsController::OnGroupAdminReinvite() {
  if (view().admin_can_reinvite && group_admin_.reinvite) {
    group_admin_.reinvite();
  }
}

void ContactsController::OnGroupAdminSetAdmin() {
  if (view().admin_can_set_admin && group_admin_.set_admin) {
    group_admin_.set_admin();
  }
}

void ContactsController::OnGroupAdminRemove() {
  if (!view().admin_can_remove || !group_admin_.remove) {
    return;
  }
  // Asks first; once the person is out their page closes and the pages under it stay (Kenneth 2026-11-04).
  const int page = shown_detail_page_;
  const auto remove = group_admin_.remove;
  remove([this, page]() {
    ClearGroupAdminCard();
    if (page >= 0 && shell_navigation_.close_transient) {
      shell_navigation_.close_transient(page); // nothing when it was left meanwhile
    }
  });
}

void ContactsController::MaybeRefreshContactCard(const std::string& contact_id) {
  // Not messageable yet: its card may never have arrived (its devices were out of reach when it was added,
  // #409). Opening it asks once more; the page updates when the card comes.
  if (view().selected.can_message || !contacts_ports_.refresh_contact_card || !contacts_ports_.get_contact) {
    return;
  }
  auto contact = contacts_ports_.get_contact(contact_id);
  if (!contact || !*contact) {
    return;
  }
  contacts_ports_.refresh_contact_card(**contact, [](bool kept) {
    if (kept) {
      AppRuntime::PostUI([]() { ContactsController::Instance().Refresh(); });
    }
  });
}

void ContactsController::OpenContactDetailPane(std::optional<CoveredDetail> under) {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  view().compact_layout = chrome.layout_mode == LayoutMode::Compact;
  if (view().compact_layout) {
    if (IsContactDetailTransientActive(chrome)) {
      return; // the contact page on top shows the new person (a member just added there turns into the contact)
    }
    if (shell_navigation_.clear_primary_pane) {
      shell_navigation_.clear_primary_pane();
    }
    PushDetailPage(std::move(under));
    return;
  }

  if (IsContactDetailTransientActive(chrome) && shell_navigation_.pop_transient) {
    shell_navigation_.pop_transient();
  }
  if (shell_navigation_.set_primary_pane) {
    shell_navigation_.set_primary_pane("contact_detail");
  }
}

bool ContactsController::CloseContactDetailPane() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (IsContactDetailTransientActive(chrome) && shell_navigation_.pop_transient) {
    shell_navigation_.pop_transient();
    return true;
  }
  if (chrome.layout_mode != LayoutMode::Compact && shell_navigation_.clear_primary_pane) {
    shell_navigation_.clear_primary_pane();
  }
  return false;
}

void ContactsController::OnDetailPagePopped(const int page_id) {
  std::erase(detail_page_ids_, page_id);
  covered_details_.erase(page_id);
  if (page_id == shown_detail_page_) {
    shown_detail_page_ = -1;
    OnDetailDismissed(); // empty until the shell names the contact page under it, if any (OnDetailPageShown)
  }
}

void ContactsController::OnDetailPageShown(const int page_id) {
  if (page_id == shown_detail_page_) {
    return;
  }
  if (std::optional<CoveredDetail> covered = CoverDetail()) {
    FlushPending(); // the page leaving the model keeps its saved person
    covered_details_[shown_detail_page_] = std::move(*covered);
  }
  shown_detail_page_ = page_id;
  const auto kept = covered_details_.find(page_id);
  if (kept == covered_details_.end()) {
    return;
  }
  const CoveredDetail detail = std::move(kept->second);
  covered_details_.erase(kept);
  RestoreDetail(detail); // read again: it may have changed while covered
}

void ContactsController::OnDetailDismissed() {
  FlushPending(); // its edits are saved
  ClearGroupAdminCard();
  view().selected = {};
  contact_dirty_ = false;
  debounce_deadline_ms_ = 0;
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OnProfileReset() {
  view().selected = {};
  contact_dirty_ = false;
  debounce_deadline_ms_ = 0;
  view().search_query = "";
  SyncFromStore();
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OpenNewChatPage() {
  if (!AccountAllows([this]() { OpenNewChatPage(); })) {
    return; // DEV/DESIGN-register-later.md § 2: the account card
  }
  if (new_chat_open_ || !shell_navigation_.push_transient) {
    return;
  }
  view().new_chat_query = "";
  SyncNewChat();
  SyncGroupList(); // its Groups row's count
  DirtyGroupList();
  new_chat_open_ = true;
  model_.Dirty("nc_query");
  DirtyNewChat();
  // A full-screen page over the Chats list (DEV/PLAN-minimal-nav.md E, Kenneth 2026-11-07): the shell's round back,
  // the edge swipe and the system back close it; the shell tells us when it is gone (OnNewChatDismissed).
  PaneSpec spec;
  spec.key = "new_chat";
  shell_navigation_.push_transient(spec);
}

void ContactsController::OnNewChatDismissed() {
  new_chat_open_ = false;
}

void ContactsController::CloseNewChatPage() {
  if (!new_chat_open_) {
    return;
  }
  if (shell_navigation_.pop_transient) {
    shell_navigation_.pop_transient(); // the shell reports it back through OnNewChatDismissed
  }
  OnNewChatDismissed();
}

void ContactsController::DirtyNewChat() {
  model_.Dirty("nc_sections");
  model_.Dirty("nc_index");
  model_.Dirty("nc_has_contacts");
}

void ContactsController::SyncNewChat() {
  view().new_chat_sections.clear();
  view().new_chat_index.clear();
  view().new_chat_has_contacts = false;
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || !contacts_ports_.list_contacts) {
    return;
  }
  auto stored = contacts_ports_.list_contacts();
  if (!stored) {
    return;
  }
  const std::vector<std::string> starred = Starred();
  std::vector<NewChatContact> input;
  std::vector<ContactListRow> rows;
  for (const Contact& contact : *stored) {
    ContactListRow row = ToContactListRow(contact, contacts_ports_);
    row.starred = StarRank(starred, contact.id) >= 0;
    input.push_back(
        {contact.id, row.title.c_str(), contact.trust == TrustLevel::Blocked, StarRank(starred, contact.id)});
    rows.push_back(std::move(row));
  }
  std::vector<NewChatDirectChat> chats;
  if (contacts_ports_.list_threads) {
    if (auto threads = contacts_ports_.list_threads()) {
      for (const Thread& thread : *threads) {
        if (thread.kind != ThreadKind::Direct || !thread.listed) {
          continue;
        }
        for (const std::string& contact_id : thread.participant_contact_ids) {
          chats.push_back({contact_id, thread.updated_at});
        }
      }
    }
  }
  const NewChatList list = BuildNewChatList(input, chats, util::Trim(view().new_chat_query.c_str()));
  for (const NewChatSection& section : list.sections) {
    NewChatSectionRow out;
    out.letter = section.letter.c_str();
    for (const size_t i : section.contacts) {
      out.rows.push_back(rows[i]);
    }
    view().new_chat_sections.push_back(std::move(out));
  }
  view().new_chat_index = ContactsModel::ContactIndexLetters(view().new_chat_sections);
  view().new_chat_has_contacts = !rows.empty();
}

void ContactsController::MessageContact(const std::string& contact_id) {
  LoadSelectedDetail(contact_id);
  if (view().selected.id.empty()) {
    return;
  }
  if (!view().selected.can_message) {
    if (!view().selected.message_hint.empty()) {
      ShowToast(view().selected.message_hint.c_str());
    }
    view().selected = {};
    return;
  }
  OnStartChat();
  view().selected = {};
  DirtyAll();
}

// A contact chosen on the New chat page opens (or creates) the same chat the contact page's "Message" does.
void ContactsController::OnNewChatPick(const std::string& contact_id) {
  LoadSelectedDetail(contact_id);
  if (view().selected.id.empty()) {
    return;
  }
  if (!view().selected.can_message) {
    if (!view().selected.message_hint.empty()) {       // the demo app has no hint: no empty pill
      ShowToast(view().selected.message_hint.c_str()); // the page stays; the person cannot be messaged yet
    }
    view().selected = {};
    return;
  }
  CloseNewChatPage();
  OnStartChat();
  view().selected = {};
  DirtyAll();
}

void ContactsController::OnNewChatSwipeAction(const std::string& contact_id, const std::string& action) {
  if (contact_id.empty()) {
    return;
  }
  if (action == "info") {
    OnSelectContact(contact_id);
  } else if (action == "voice") {
    OnCallContact(contact_id, false);
  } else if (action == "video") {
    OnCallContact(contact_id, true);
  } else if (action == "more") {
    std::string title;
    std::vector<ContextMenuAction> actions = NewChatMoreActions(contact_id, &title);
    if (!actions.empty()) {
      // A bottom action sheet on phones: it ignores the position, as the Chats list's More does.
      ShowMenuAt({}, std::move(actions), title);
    }
  }
}

std::vector<std::string> ContactsController::NewChatRowIds() const {
  std::vector<std::string> ids;
  for (const NewChatSectionRow& section : view().new_chat_sections) {
    for (const ContactListRow& row : section.rows) {
      ids.push_back(row.id.c_str());
    }
  }
  return ids;
}

void ContactsController::WithContactSelected(const std::string& contact_id, const std::function<void()>& run) {
  FlushPending();
  ContactDetail previous = std::move(view().selected);
  LoadSelectedDetail(contact_id);
  if (!view().selected.id.empty()) {
    run();
  }
  view().selected = std::move(previous); // another contact's page that was showing stays what it was
  DirtyAll();
}

void ContactsController::OnBlockContactById(const std::string& contact_id) {
  std::string name = ViewText("contacts.this_contact");
  WithContactSelected(contact_id, [this, &name]() {
    if (!view().selected.title.empty()) {
      name = view().selected.title.c_str();
    }
  });
  ShowConfirm(
      ViewText("contacts.block_confirm_title"), ViewText("contacts.block_confirm_body", {{"name", name}}),
      [this, contact_id](const bool ok) {
        if (ok) {
          WithContactSelected(contact_id, [this]() { OnSetTrust("blocked"); });
        }
      },
      true);
}

std::vector<ContextMenuAction> ContactsController::NewChatMoreActions(const std::string& contact_id,
                                                                      std::string* title_out) {
  bool found = false;
  bool blocked = false;
  WithContactSelected(contact_id, [&]() {
    found = true;
    blocked = view().selected.trust_key == "blocked";
    if (title_out) {
      *title_out = view().selected.title.c_str();
    }
  });
  if (!found) {
    return {};
  }
  // Each item works on this contact and puts back whatever page was showing (the existing flows read the selected one).
  std::vector<ContextMenuAction> actions;
  if (blocked) {
    actions.push_back({"unblock", ViewText("contacts.unblock"), nullptr,
                       [this, contact_id]() { WithContactSelected(contact_id, [this]() { OnSetTrust("unknown"); }); },
                       "../icons/v2/block.svg"});
  } else {
    actions.push_back({"block", ViewText("contacts.block"), nullptr,
                       [this, contact_id]() { OnBlockContactById(contact_id); }, "../icons/v2/block.svg",
                       /*danger=*/true});
  }
  actions.push_back({"remove", ViewText("contacts.remove"), nullptr,
                     [this, contact_id]() { WithContactSelected(contact_id, [this]() { OnRemoveContact(); }); },
                     "../icons/trash.svg", /*danger=*/true});
  return actions;
}

void ContactsController::OnNewChatAction(const std::string& action) {
  if (action == "add") {
    // Add contact opens over New chat: back, or a person added there (scan, search), comes back to this list.
    OnAddContact();
    return;
  }
  CloseNewChatPage();
  if (action == "ai") {
    if (chat_ports_.new_ai_chat) {
      chat_ports_.new_ai_chat();
    }
  } else if (action == "group") {
    OnNewGroup();
  }
}

void ContactsController::OnBackToList() {
  FlushPending();
  if (!CloseContactDetailPane()) {
    OnDetailDismissed();
  }
}

void ContactsController::OnContactFieldChanged() {
  if (view().selected.id.empty() || UiEditSession::Instance().RemountBlocking()) {
    return;
  }
  contact_dirty_ = true;
  debounce_deadline_ms_ = SDL_GetTicks() + kContactDebounceMs;
  remark_notice_deadline_ms_ = SDL_GetTicks() + kRemarkNoticeQuietMs;
  WakeForRemarkNotice();

  if (contacts_ports_.snapshot && contacts_ports_.snapshot().initialized && contacts_ports_.get_contact) {
    if (auto existing = contacts_ports_.get_contact(view().selected.id.c_str())) {
      if (*existing) {
        const Contact preview = BuildContactFromDetail(**existing, view().selected);
        UpdateMessagingEligibility(preview);
        model_.Dirty("selected");
      }
    }
  }
}

void ContactsController::Tick() {
  if (add_search_deadline_ms_ != 0 && SDL_GetTicks() >= add_search_deadline_ms_) {
    add_search_deadline_ms_ = 0;
    RunAddSearch();
  }
  if (contact_dirty_ && debounce_deadline_ms_ != 0 && SDL_GetTicks() >= debounce_deadline_ms_) {
    debounce_deadline_ms_ = 0;
    (void)FlushSelectedContact();
  }
  // A pause in the typing ends the edit (a tap elsewhere on a phone does not always take the focus from the field).
  if (remark_notice_deadline_ms_ != 0 && !contact_dirty_ && SDL_GetTicks() >= remark_notice_deadline_ms_) {
    AnnounceRemarkSaved();
  }
}

void ContactsController::WakeForRemarkNotice() {
  // An idle phone draws no frames, so nothing would tick when the pause is over: wake the loop then.
  if (remark_wake_pending_ || remark_notice_deadline_ms_ == 0 || !AppRuntime::IsRunning()) {
    return;
  }
  remark_wake_pending_ = true;
  const uint64_t now = SDL_GetTicks();
  const uint64_t delay = remark_notice_deadline_ms_ > now ? remark_notice_deadline_ms_ - now : 0;
  std::thread([this, delay]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(delay + 20));
    AppRuntime::PostUI([this]() {
      remark_wake_pending_ = false;
      Tick();
      WakeForRemarkNotice(); // typing went on meanwhile: wait for the new pause
    });
  }).detach();
}

void ContactsController::AnnounceRemarkSaved() {
  remark_notice_deadline_ms_ = 0;
  if (const std::string notice = remark_notice_.Take(); !notice.empty()) {
    ShowToast(ViewText(notice));
  }
}

void ContactsController::FlushPending() {
  if (contact_dirty_) {
    debounce_deadline_ms_ = 0;
    (void)FlushSelectedContact();
  }
  // Leaving the field or the page (closed, another person, back) also ends the edit.
  AnnounceRemarkSaved();
}

void ContactsController::OnContactFieldLeft() {
  FlushPending();
}

bool ContactsController::FlushSelectedContact() {
  if (UiEditSession::Instance().RemountBlocking()) {
    return true; // keep dirty; Tick/FlushPending will retry after remount settles
  }
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || view().selected.id.empty() ||
      !contacts_ports_.get_contact || !contacts_ports_.upsert_contact) {
    contact_dirty_ = false;
    return true;
  }

  auto existing = contacts_ports_.get_contact(view().selected.id.c_str());
  if (!existing || !*existing) {
    contact_dirty_ = false;
    return false;
  }

  Contact updated = BuildContactFromDetail(**existing, view().selected);
  const bool remark_changed = updated.local.display_name != (*existing)->local.display_name;
  if (!contacts_ports_.upsert_contact(updated)) {
    remark_notice_.OnSaved(remark_changed, false);
    UserFeedback::Fail(ViewText(remark_changed ? "contacts.remark.save_failed" : "contacts.err.save"));
    return false;
  }
  remark_notice_.OnSaved(remark_changed, true);

  if (contacts_ports_.register_contact_direct_endpoints) {
    contacts_ports_.register_contact_direct_endpoints(updated);
  }
  UpdateMessagingEligibility(updated);
  contact_dirty_ = false;
  SyncLists(); // a renamed contact reads the new name in New chat too
  model_.Dirty("contacts");
  model_.Dirty("selected");
  if (contacts_ports_.notify_thread_changed) {
    contacts_ports_.notify_thread_changed();
  }
  NotifySurfaceChanged();
  return true;
}

// The contact already holding this account id, if any (scans the store's list; no separate index exists).
std::optional<Contact> ContactsController::FindContactByAccount(const std::string& account_id) const {
  if (account_id.empty() || !contacts_ports_.list_contacts) {
    return std::nullopt;
  }
  auto all = contacts_ports_.list_contacts();
  if (!all) {
    return std::nullopt;
  }
  for (const Contact& contact : *all) {
    if (ContactAccountId(contact) == account_id) {
      return contact;
    }
  }
  return std::nullopt;
}

// Already in the contacts: say so and show them; nothing is added or changed.
void ContactsController::ShowAlreadyContact(const Contact& contact) {
  SyncFromStore();
  OnSelectContact(contact.id);
  const std::string name = !contact.display_name.empty() ? contact.display_name : contact.server_nickname;
  ShowToast(ViewText("contacts.already_contact", {{"name", name}}));
  NotifySurfaceChanged();
}

std::vector<ContextMenuAction> ContactsController::AddContactMenuActions() {
  return {
      {
          "add_contact",
          ViewText("contacts.add"),
          nullptr,
          []() { ContactsController::Instance().OnAddContact(); },
          "../icons/v2/user-plus.svg",
      },
      {
          "find_someone",
          ViewText("contacts.find_someone"),
          nullptr,
          []() { ContactsController::Instance().OnFindSomeone(); },
          "../icons/v2/search.svg",
      },
  };
}

void ContactsController::OnAddContactMenu(const MenuAnchor& at) {
  if (!AccountAllows([this]() { OnAddContact(); })) {
    return; // the event is not kept: after a new account, Add contact itself
  }
  if (view().compact_layout) {
    OpenAddContactPage(); // the phone "+": a page sheet like New chat, not a menu
    return;
  }
  ShowMenuAt(at, AddContactMenuActions());
}

void ContactsController::OnNewGroup() {
  if (!AccountAllows([this]() { OnNewGroup(); })) {
    return;
  }
  if (chat_ports_.open_new_group) {
    chat_ports_.open_new_group();
  }
}

void ContactsController::OnScanQr() {
  // No account: the card, before the camera (and its permission prompt) opens (DEV/DESIGN-register-later.md § 2).
  if (!AccountAllows([this]() { OnScanQr(); })) {
    return;
  }
  if (!scan_ports_.scan_qr) {
    return;
  }
  scan_ports_.scan_qr([this](std::string text) {
    if (offer_group_join_ && offer_group_join_(text)) {
      CloseNewChatPage(); // the group's chat opens where it can be seen, not under New chat
      return;             // an invite link to a group (G021): the join prompt asks its maker
    }
    if (offer_relay_link_ && offer_relay_link_(text)) {
      CloseNewChatPage(); // a relay's link: added on Me, where it can be seen
      return;
    }
    const bool valid = static_cast<bool>(FindContactLocator(text));
    MetricsLine("scan.contact").Add("valid_locator", valid).Emit();
    if (!valid) {
      ShowToast(ViewText("scan.not_contact"), ToastDuration::Long);
      return;
    }
    // A phone's scan (from Add contact, over New chat) stays there: the hidden Contacts tab would take the New chat
    // page away and show another list without the person.
    AskToAddInvite(text, ChromeSnapshot().layout_mode != LayoutMode::Compact);
  });
}

// "Add contact" asks the directory first: an account id or nickname is looked up and the person is
// added from the hit; no empty contacts (Kenneth 2026-10-23, TODO #33).
void ContactsController::OnAddContact() {
  if (!AccountAllows([this]() { OnAddContact(); })) {
    return;
  }
  // Read the layout now: view().compact_layout only follows the Contacts tab, and New chat (on Chats) gets here without it.
  view().compact_layout = ChromeSnapshot().layout_mode == LayoutMode::Compact;
  if (AddContactUsesPage(view().compact_layout)) {
    OpenAddContactPage(); // the phone: the Add contact page (scan, my QR, search), same as the Contacts "+"
    return;
  }
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || !contacts_ports_.search_people ||
      !contacts_ports_.add_contact_from_directory_hit || !shell_feedback_.show_prompt) {
    return;
  }
  shell_feedback_.show_prompt(ViewText("contacts.add_by_id_title"), ViewText("contacts.add_by_id_message"), "",
                              [](const bool confirmed, std::string value) {
                                if (confirmed) {
                                  ContactsController::Instance().AddContactByQuery(util::Trim(value));
                                }
                              });
}

void ContactsController::AddContactByQuery(const std::string& query) {
  if (query.empty()) {
    return;
  }
  if (offer_group_join_ && offer_group_join_(query)) {
    return; // a pasted group invite link (G021)
  }
  // A pasted invite names the person and their devices: no directory needed (ACCOUNT_CARD.md).
  if (HoldsContactLocator(query) && contacts_ports_.add_from_locator) {
    if (auto locator = FindContactLocator(query)) {
      if (auto known = FindContactByAccount(locator->account_id)) {
        ShowAlreadyContact(*known);
        return;
      }
    }
    // Shown as soon as the contact is stored; its card (asked of its devices, then relays: seconds) comes later.
    contacts_ports_.add_from_locator(
        query, [](Roe<std::string> added) { ContactsController::Instance().OnAddedFromInvite(added); },
        [](bool /*keys_known*/) { AppRuntime::PostUI([]() { ContactsController::Instance().OnInviteCardAsked(); }); });
    return;
  }
  if (!contacts_ports_.search_people) {
    return;
  }
  // The directory is an HTTP call: off the UI thread, the outcome comes back here.
  AppRuntime::PostWorkerAndReplyOnUI<Roe<std::vector<mesh::DirectoryHit>>>(
      WorkerLane::Normal, [search = contacts_ports_.search_people, query]() { return search(query); },
      [this, alive = alive_, query](Roe<std::vector<mesh::DirectoryHit>> hits) {
        if (!*alive) {
          return; // the controller was destroyed while the directory answered
        }
        OnPeopleSearched(query, std::move(hits));
      });
}

void ContactsController::OfferInvite(const std::string& link) {
  // A friend's invite link with no account yet: the card; after a new account, this confirmation (§ 2).
  if (!AccountAllows([this, link]() { OfferInvite(link); })) {
    return;
  }
  AskToAddInvite(link, /*show_contacts_tab=*/true);
}

void ContactsController::AskToAddInvite(const std::string& link, const bool show_contacts_tab) {
  auto locator = FindContactLocator(link);
  if (!locator) {
    return;
  }
  if (auto known = FindContactByAccount(locator->account_id)) {
    if (show_contacts_tab) {
      ShowContacts();
    }
    ShowAlreadyContact(*known);
    return;
  }
  const std::string name = locator->nickname.empty() ? locator->account_id : locator->nickname;
  std::string body = ViewText("contacts.invite.open_body", {{"name", name}, {"account", locator->account_id}});
  if (auto fingerprint = AccountIdFingerprint(locator->account_id)) {
    body += "\n" + ViewText("contacts.invite.fingerprint", {{"fingerprint", *fingerprint}});
  }
  auto ask = [this, link, body, show_contacts_tab]() {
    ShowConfirm(ViewText("contacts.invite.open_title"), body, [this, link, show_contacts_tab](const bool ok) {
      if (!ok) {
        return;
      }
      if (show_contacts_tab) {
        ShowContacts();
      }
      AddContactByQuery(link);
    });
  };
  if (!unlock_ensure_.ensure_unlocked) {
    ask();
    return;
  }
  unlock_ensure_.ensure_unlocked([ask = std::move(ask)](const bool unlocked) {
    if (unlocked) {
      ask();
    }
  });
}

void ContactsController::OnAddedFromInvite(const Roe<std::string>& added) {
  if (!added) {
    UserFeedback::Fail(added.error().message.empty() ? ViewText("contacts.err.add") : added.error().message);
    return;
  }
  SyncLists();
  OnSelectContact(added.value());
  // The same pill as an add from search. Whether they can be messaged yet is the page's to say (its card may not have
  // come yet; OnInviteCardAsked updates the page when it does).
  ShowToast(ViewText("contacts.added", {{"name", std::string(view().selected.title.c_str())}}));
  NotifySurfaceChanged();
}

void ContactsController::OnInviteCardAsked() {
  // Not Refresh(): that flushes pending edits and reloads the open page's fields, which can wipe a remark being typed
  // seconds after the add. Lists, plus the one thing the card changes on the open page: can it be messaged now.
  OnContactsChanged();
  if (view().selected.id.empty() || view().selected.member_preview || !contacts_ports_.get_contact) {
    return;
  }
  auto contact = contacts_ports_.get_contact(view().selected.id.c_str());
  if (!contact || !*contact) {
    return;
  }
  UpdateMessagingEligibility(**contact);
  model_.Dirty("selected");
  NotifySurfaceChanged();
}

namespace {

// A lookup's error can quote the words searched for (a server's echo): its kind and code only (DEV/PLAN-send-run-logs).
std::string LookupFailureForLog(Error err) {
  const size_t detail_len = err.message.size();
  err.message.clear();
  err.user.clear();
  return AppError::Log(err) + " detail_len=" + std::to_string(detail_len);
}

} // namespace

void ContactsController::OnPeopleSearched(const std::string& query, Roe<std::vector<mesh::DirectoryHit>> hits) {
  if (!hits) {
    // Not-found never arrives as an error: SearchDirectoryPeople turns it into an empty hit list.
    if (ClassifyPeopleLookupError(hits.error()) == PeopleLookupFailure::DirectoryUnreachable) {
      UserFeedback::Fail(ViewText("contacts.err.directory_unreachable"));
    } else {
      log().warning << "People lookup failed: " << LookupFailureForLog(hits.error());
      UserFeedback::Fail(ViewText("contacts.err.add"));
    }
    return;
  }
  if (hits->empty()) {
    UserFeedback::Fail(ViewText("contacts.err.user_not_found"));
    return;
  }
  if (hits->size() == 1) {
    OfferHit(hits->front(), query);
    return;
  }
  // Several people match: pick one (name · short id). The hits are ranked, exact matches first,
  // so the first ten are the ones worth offering.
  constexpr size_t kMaxChoices = 10;
  std::vector<ContextMenuAction> actions;
  for (size_t i = 0; i < hits->size() && i < kMaxChoices; ++i) {
    const mesh::DirectoryHit& hit = (*hits)[i];
    const std::string name = !hit.display_name.empty()
                                 ? hit.display_name
                                 : (!hit.nickname.empty() ? hit.nickname : ViewText("people.result.unknown_person"));
    const std::string id = PrimaryAccountIdFromHit(hit).value_or("");
    const std::string label = id.empty() ? name : name + " · " + ShortPersonId(id);
    actions.push_back({"add_hit_" + hit.hit_id, label, nullptr,
                       [hit]() {
                         ContactsController& self = ContactsController::Instance();
                         const std::string account = PrimaryAccountIdFromHit(hit).value_or("");
                         if (std::optional<Contact> known =
                                 account.empty() ? std::nullopt : self.FindContactByAccount(account)) {
                           self.ShowAlreadyContact(*known);
                           return;
                         }
                         self.AddContactFromHit(hit);
                       },
                       "../icons/contacts.svg"});
  }
  actions.push_back({"add_cancel", ViewText("common.cancel"), nullptr, []() {}, "../icons/v2/close.svg"});
  actions.back().cancel = true; // the phone sheet's close disc stands for it
  ShowMenuAt({160, 120}, std::move(actions), ViewText("contacts.add"));
}

void ContactsController::OfferHit(const mesh::DirectoryHit& hit, const std::string& query) {
  const std::string account = PrimaryAccountIdFromHit(hit).value_or("");
  // A hit without an Account ID shows its hit id in the dialog and skips the known-contact check.
  const std::string shown_id = !account.empty() ? account : hit.hit_id;
  std::optional<Contact> known = account.empty() ? std::nullopt : FindContactByAccount(account);
  switch (DecideAddFromSearch(HitMatchesExactPeopleId(hit, query), known.has_value())) {
    case AddFromSearchDecision::AlreadyContact:
      ShowAlreadyContact(*known);
      return;
    case AddFromSearchDecision::ConfirmByName: {
      const std::string name = !hit.display_name.empty() ? hit.display_name : hit.nickname;
      ShowConfirm(ViewText("contacts.confirm_add_title"),
                  ViewText("contacts.confirm_add_body", {{"name", name}, {"account", ShortPersonId(shown_id)}}),
                  [hit](const bool ok) {
                    if (ok) {
                      ContactsController::Instance().AddContactFromHit(hit);
                    }
                  });
      return;
    }
    case AddFromSearchDecision::AddDirect:
      AddContactFromHit(hit);
      return;
  }
}

void ContactsController::AddContactFromHit(const mesh::DirectoryHit& hit) {
  if (!contacts_ports_.add_contact_from_directory_hit) {
    return;
  }
  // Same steps as ContactActionDispatcher's add_contact: keys first, then the contact, then its direct endpoints.
  if (contacts_ports_.register_peer_keys_from_directory) {
    contacts_ports_.register_peer_keys_from_directory(hit);
  }
  auto created = contacts_ports_.add_contact_from_directory_hit(hit);
  if (!created) {
    UserFeedback::Fail(created.error().message.empty() ? ViewText("contacts.err.add") : created.error().message);
    return;
  }
  if (contacts_ports_.register_contact_direct_endpoints) {
    contacts_ports_.register_contact_direct_endpoints(*created);
  }
  if (contacts_ports_.ensure_directory_hit_icon_cached) {
    contacts_ports_.ensure_directory_hit_icon_cached(hit);
  }
  SyncLists();
  OnSelectContact(created->id);
  DirtyAll();
  NotifySurfaceChanged();
  const std::string name = !created->display_name.empty() ? created->display_name : hit.nickname;
  ShowToast(ViewText("contacts.added", {{"name", name}}).c_str());
}

void ContactsController::OnStartChat() {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || view().selected.id.empty() ||
      !contacts_ports_.get_contact || !contacts_ports_.find_or_create_direct_thread) {
    return;
  }
  if (!view().selected.can_message) {
    ShowToast(view().selected.message_hint.c_str());
    return;
  }
  FlushPending();

  const std::string contact_id = view().selected.id.c_str();
  auto contact = contacts_ports_.get_contact(contact_id);
  if (contact && *contact && contacts_ports_.register_contact_direct_endpoints) {
    contacts_ports_.register_contact_direct_endpoints(**contact);
  }
  auto thread = contacts_ports_.find_or_create_direct_thread(contact_id, ThreadChannel::E2ePublic);
  if (!thread) {
    return;
  }
  if (contacts_ports_.warm_peer_for_thread) {
    contacts_ports_.warm_peer_for_thread(thread->id);
  }
  NavigateToChatSession();
}

void ContactsController::OnCallContact(const std::string& contact_id, const bool video) {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || contact_id.empty() ||
      !contacts_ports_.get_contact || !contacts_ports_.find_direct_thread_quietly || !call_actions_.start_call) {
    return;
  }
  auto contact = contacts_ports_.get_contact(contact_id);
  if (!contact || !*contact) {
    return;
  }
  if ((*contact)->local.trust == TrustLevel::Blocked) {
    ShowToast(ViewText("contacts.call_blocked"));
    return;
  }
  // The same "can this person be reached" read the page's Message button goes by.
  ContactDetail eligibility;
  ApplyMessagingEligibility(eligibility, **contact, contacts_ports_);
  if (!eligibility.can_message) {
    ShowToast(eligibility.message_hint.empty() ? ViewText("contacts.cant_message_yet")
                                               : std::string(eligibility.message_hint.c_str()));
    return;
  }
  if (call_actions_.peer_calls_ready && !call_actions_.peer_calls_ready()) {
    ShowToast(ViewText("contacts.call_not_ready"));
    return;
  }
  FlushPending();
  if (contacts_ports_.register_contact_direct_endpoints) {
    contacts_ports_.register_contact_direct_endpoints(**contact);
  }
  // The chat OnStartChat uses, found or made but not opened: a call must not make it the active chat or mark it read.
  auto thread = contacts_ports_.find_direct_thread_quietly(contact_id, ThreadChannel::E2ePublic);
  if (!thread) {
    return;
  }
  if (contacts_ports_.warm_peer_for_thread) {
    contacts_ports_.warm_peer_for_thread(thread->id);
  }
  (void)call_actions_.start_call(thread->id, video); // the call screen comes up by itself; the page stays
}

void ContactsController::ShowPersonPage(const std::string& contact_id) {
  SyncLists();
  OnSelectContact(contact_id); // a contact page on top turns into theirs
}

void ContactsController::OnAddMemberFromChat() {
  if (!view().selected.member_preview || !view().selected.member_from_dm || view().selected.member_account.empty() ||
      !add_stranger_) {
    return;
  }
  auto added = add_stranger_(view().selected.member_account.c_str());
  if (!added) {
    UserFeedback::Fail(ViewText(added.error().message));
    return;
  }
  ShowPersonPage(*added); // they are a contact now: the page turns into their own
  NotifySurfaceChanged();
}

void ContactsController::OnAddMemberFromCard() {
  if (!view().selected.member_preview || !view().selected.member_from_card ||
      view().selected.member_card_json.empty() || !contacts_ports_.add_contact_from_card) {
    return;
  }
  const ChatContactCardFields card{.display_name = view().selected.member_card_name,
                                   .card_json = view().selected.member_card_json};
  auto created = contacts_ports_.add_contact_from_card(card);
  if (!created) {
    log().info << "add from a contact card failed: " << created.error().message;
    // A card that does not check out is refused outright: nothing is added by another way on its word.
    if (!contacts_ports_.check_contact_card || !contacts_ports_.check_contact_card(card)) {
      ShowToast(ViewText("chat.card.invalid"));
      return;
    }
    // It checks out, so the store refused it for another reason (this device already knows a newer card of theirs, or
    // messaging is down): the usual add by Account ID (what a group member's page does) takes over, and it says so
    // itself if it fails too.
    AddContactByQuery(view().selected.member_account.c_str());
    return;
  }
  if (contacts_ports_.register_contact_direct_endpoints) {
    contacts_ports_.register_contact_direct_endpoints(*created);
  }
  ShowPersonPage(created->id); // they are a contact now: the page turns into their own
  NotifySurfaceChanged();
  const std::string name = created->display_name.empty() ? card.display_name : created->display_name;
  ShowToast(ViewText("contacts.added", {{"name", name}}).c_str());
}

void ContactsController::OnBlockMember() {
  // Only from a person's own 1:1 chat: a group member's page has no Block (it would make a 1:1 chat out of nothing).
  if (!view().selected.member_preview || !view().selected.member_from_dm || view().selected.member_account.empty() ||
      !block_stranger_) {
    return;
  }
  const std::string account = view().selected.member_account.c_str();
  const std::string name =
      view().selected.title.empty() ? ViewText("contacts.this_contact") : std::string(view().selected.title.c_str());
  ShowConfirm(
      ViewText("contacts.block_confirm_title"), ViewText("contacts.block_confirm_body", {{"name", name}}),
      [this, account, name](const bool ok) {
        if (!ok || !view().selected.member_preview || view().selected.member_account != account.c_str()) {
          return;
        }
        // The chat menu's own path (ChatPresenter::BlockStranger): the chat they are in is the one handed to the new
        // contact; no other chat is made or opened.
        auto blocked = block_stranger_(account);
        if (!blocked) {
          UserFeedback::Fail(ViewText(blocked.error().message));
          return;
        }
        // They are a (blocked) contact now: the page turns into their own.
        ShowPersonPage(*blocked);
        ShowToast(ViewText("contacts.toast.blocked", {{"name", name}}));
        if (contacts_ports_.notify_thread_changed) {
          contacts_ports_.notify_thread_changed();
        }
        NotifySurfaceChanged();
      },
      true);
}

void ContactsController::OnSecureMessage() {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || view().selected.id.empty() ||
      !contacts_ports_.get_contact || !contacts_ports_.find_or_create_direct_thread) {
    return;
  }
  if (!view().selected.can_message) {
    ShowToast(view().selected.message_hint.c_str());
    return;
  }
  FlushPending();

  if (!unlock_ensure_.ensure_unlocked) {
    return;
  }
  unlock_ensure_.ensure_unlocked([this](const bool unlocked) {
    if (!unlocked) {
      ShowToast(ViewText("people_picker.pin_required"));
      return;
    }
    const std::string contact_id = view().selected.id.c_str();
    auto contact = contacts_ports_.get_contact(contact_id);
    if (contact && *contact && contacts_ports_.register_contact_direct_endpoints) {
      contacts_ports_.register_contact_direct_endpoints(**contact);
    }
    auto thread = contacts_ports_.find_or_create_direct_thread(contact_id, ThreadChannel::E2e);
    if (!thread) {
      return;
    }
    if (contacts_ports_.ensure_psk_generated) {
      (void)contacts_ports_.ensure_psk_generated(thread->id);
    }
    if (contacts_ports_.warm_peer_for_thread) {
      contacts_ports_.warm_peer_for_thread(thread->id);
    }
    NavigateToChatSession();
  });
}

void ContactsController::OnFindSomeone() {
  // Name search is off (pp-relay-apis#42), so "find someone" is the Add contact page, as everywhere else.
  OnAddContact();
}

void ContactsController::OnCopyId() {
  std::string value = view().selected.account_id.c_str();
  std::string label = ViewText("contacts.id_kind.account");
  if (view().selected.member_preview) {
    value = view().selected.member_account.c_str(); // a person who is not a contact: the account id the page looks up
  }
  if (value.empty()) {
    value = view().selected.peer_id.c_str();
    label = ViewText("contacts.id_kind.peer");
  }
  if (value.empty() && !view().selected.identities.empty()) {
    value = view().selected.identities.front().value.c_str();
    label = ViewText("contacts.id_kind.generic");
  }
  if (value.empty()) {
    ShowToast(ViewText("contacts.toast.no_id"));
    return;
  }
  CopyToClipboard(value);
  ShowToast(ViewText("contacts.toast.id_copied", {{"label", label}}));
}

// Share: the contact's card into one of your chats (ACCOUNT_CARD.md) — the person can add them with no
// directory; the direct chats, most recent first, not the contact's own.
void ContactsController::OnShareContact(const MenuAnchor& at) {
  if (view().selected.id.empty() || !contacts_ports_.list_threads || !contacts_ports_.share_contact) {
    return;
  }
  constexpr size_t kMaxShareTargets = 30;
  const std::string contact_id = view().selected.id.c_str();
  std::vector<Thread> targets;
  if (auto threads = contacts_ports_.list_threads()) {
    for (const Thread& thread : *threads) {
      const bool own_chat = std::find(thread.participant_contact_ids.begin(), thread.participant_contact_ids.end(),
                                      contact_id) != thread.participant_contact_ids.end();
      if (thread.kind == ThreadKind::Direct && !own_chat && !(thread.local_title.empty() && thread.title.empty())) {
        targets.push_back(thread);
      }
    }
  }
  std::sort(targets.begin(), targets.end(),
            [](const Thread& a, const Thread& b) { return a.updated_at > b.updated_at; });
  if (targets.size() > kMaxShareTargets) {
    targets.resize(kMaxShareTargets);
  }
  if (targets.empty()) {
    ShowToast(ViewText("contacts.share.no_chats"));
    return;
  }
  std::vector<ContextMenuAction> actions;
  for (const Thread& thread : targets) {
    const std::string name = thread.local_title.empty() ? thread.title : thread.local_title;
    actions.push_back({"share_contact_to_" + thread.id, name, nullptr, [thread_id = thread.id, contact_id, name]() {
                         ContactsController::Instance().ShareContactTo(thread_id, contact_id, name);
                       }});
  }
  ShowMenuAt(at, std::move(actions), ViewText("common.share"));
}

// The card a share sends is the contact's signed keys; a contact added while its devices were out of reach (and
// not in the directory) has none on this device yet (#409). Ask for it once, then say so in plain words.
void ContactsController::ShareContactTo(const std::string& thread_id, const std::string& contact_id,
                                        const std::string& name) {
  if (!contacts_ports_.share_contact) {
    return;
  }
  if (contacts_ports_.send_held && contacts_ports_.send_held(thread_id)) {
    ShowToast(ViewText("chat.send.held")); // B236: that chat sends nothing until they add us
    return;
  }
  const auto share = [share = contacts_ports_.share_contact, thread_id, contact_id]() -> ContactShareResult {
    auto sent = share(thread_id, contact_id);
    if (!sent) {
      ContactsController::Instance().log().info << "share contact: " << sent.error().message;
    }
    return sent;
  };
  std::function<void(std::function<void(bool)>)> refresh_card;
  if (contacts_ports_.refresh_contact_card && contacts_ports_.get_contact) {
    auto contact = contacts_ports_.get_contact(contact_id);
    if (contact && *contact) {
      refresh_card = [refresh = contacts_ports_.refresh_contact_card,
                      found = **contact](std::function<void(bool)> kept) {
        // The answer comes on a worker or I/O thread; the retry and the toast belong on the UI thread.
        refresh(found, [kept = std::move(kept)](const bool got) { AppRuntime::PostUI([kept, got]() { kept(got); }); });
      };
    }
  }
  // The directory lookup behind a missing card blocks: the share runs on a worker, the answer comes back on the UI.
  ShareContactCardWithRetry(
      share, refresh_card, [](std::function<void()> task) { AppRuntime::PostWorkerNormal(std::move(task)); },
      [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); },
      [name](const bool shared) {
        if (shared) {
          ContactsController::Instance().ShowToast(ViewText("contacts.share.sent", {{"name", name}}));
          return;
        }
        UserFeedback::Fail(ViewText("contacts.share.not_yet"));
      });
}

bool ContactsController::SetContactTrust(const std::string& contact_id, const std::string& trust) {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || contact_id.empty() ||
      !contacts_ports_.get_contact || !contacts_ports_.upsert_contact) {
    return false;
  }
  auto contact = contacts_ports_.get_contact(contact_id);
  if (!contact || !*contact) {
    return false;
  }
  Contact updated = **contact;
  updated.local.trust = TrustLevelFromString(trust);
  SyncContactMirrors(updated);
  if (!contacts_ports_.upsert_contact(updated)) {
    UserFeedback::Fail(ViewText("contacts.err.trust"));
    return false;
  }
  return true;
}

void ContactsController::OnTapAvatar() {
  const std::string src = view().selected.icon_src.c_str();
  if (!view().selected.has_icon || src.empty() || !open_avatar_viewer_) {
    return;
  }
  open_avatar_viewer_(src);
}

void ContactsController::OnToggleStar() {
  const std::string contact_id = view().selected.id.c_str();
  if (!session_store_ || contact_id.empty() || view().selected.member_preview) {
    return;
  }
  // Kept on this device only (preferences.json), like the chats' pin / mute: never synced or sent.
  ProfilePreferences prefs = session_store_->Snapshot().profile_prefs;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  prefs.starred_contacts = ToggleStarred(prefs.starred_contacts, contact_id);
  if (auto saved = session_store_->SaveProfilePrefs(prefs); !saved) {
    log().warning << "Contact star not saved: " << saved.error().message;
    ShowToast(FailWithError(saved.error()));
    return;
  }
  view().selected.starred = StarRank(prefs.starred_contacts, contact_id) >= 0;
  SyncLists(); // the list's star
  DirtyAll();
}

void ContactsController::OnSetTrust(const std::string& trust) {
  const bool was_blocked = view().selected.trust_key == "blocked";
  const std::string name =
      view().selected.title.empty() ? ViewText("contacts.this_contact") : std::string(view().selected.title.c_str());
  if (!SetContactTrust(view().selected.id.c_str(), trust)) {
    return;
  }
  LoadSelectedDetail(view().selected.id.c_str());
  SyncLists(); // New chat's list marks (or unmarks) the person at once; an unblocked one is gone from the blocked list
  DirtyAll();
  if (trust == "blocked") {
    ShowToast(ViewText("contacts.toast.blocked", {{"name", name}}));
  } else if (was_blocked) {
    ShowToast(ViewText("contacts.toast.unblocked", {{"name", name}}));
  } else {
    ShowToast(ViewText("contacts.toast.trust_updated"));
  }
  if (contacts_ports_.notify_thread_changed) {
    contacts_ports_.notify_thread_changed(); // the Chats list marks (or unmarks) the person's chat
  }
  NotifySurfaceChanged();
}

namespace {

using RelayAsk = ContactRefreshResult::RelayAsk;

/** "name, photo": what a refresh changed, in the user's words; empty when only something unnamed did. */
std::string RefreshedParts(const ContactRefreshResult& result) {
  std::vector<std::string> parts;
  if (result.name_changed) {
    parts.push_back(ViewText("contacts.refresh.part.name"));
  }
  if (result.photo_changed) {
    parts.push_back(ViewText("contacts.refresh.part.photo"));
  }
  if (result.keys_changed) {
    parts.push_back(ViewText("contacts.refresh.part.keys"));
  }
  if (result.devices_changed) {
    parts.push_back(ViewText("contacts.refresh.part.devices"));
  }
  std::string joined;
  for (const std::string& part : parts) {
    joined += (joined.empty() ? "" : ViewText("contacts.refresh.part_separator")) + part;
  }
  return joined;
}

/** Nothing answered: a relay could not be reached, else no relay knows the account, else no relay was asked. */
std::string RefreshUnreachableText(const ContactRefreshResult& result) {
  const bool relay_unreachable = std::any_of(result.relays.begin(), result.relays.end(), [](const RelayAsk& ask) {
    return ask.outcome == RelayAsk::Outcome::Unreachable;
  });
  if (relay_unreachable) {
    return ViewText("contacts.refresh.unreachable");
  }
  const bool devices_offline = result.devices == ContactRefreshResult::Devices::NotReached;
  if (!result.relays.empty()) { // every relay asked answered without the account
    return ViewText(devices_offline ? "contacts.refresh.offline_not_found" : "contacts.refresh.not_found");
  }
  return ViewText(devices_offline ? "contacts.refresh.devices_offline" : "contacts.refresh.nothing_to_ask");
}

} // namespace

ContactRefreshNotice DescribeContactRefresh(const ContactRefreshResult& result) {
  if (result.relay_keys_rejected) {
    return {.ok = false,
            .text = ViewText(result.Changed() ? "contacts.refresh.keys_rejected_updated"
                                              : "contacts.refresh.keys_rejected")};
  }
  if (result.NothingAnswered()) {
    return {.ok = false, .text = RefreshUnreachableText(result)};
  }
  if (result.Changed()) {
    const std::string parts = RefreshedParts(result);
    return {.ok = true,
            .text = parts.empty() ? ViewText("contacts.refresh.updated_plain")
                                  : ViewText("contacts.refresh.updated", {{"what", parts}})};
  }
  return {.ok = true, .text = ViewText("contacts.refresh.up_to_date")};
}

ContactRelayLine DescribeContactRelay(const ContactRelayView& view) {
  switch (view.list) {
    case ContactRelayView::List::NotKnown:
      return {.relay = ViewText("contacts.relay.not_known")};
    case ContactRelayView::List::NoneListed:
      return {.relay = ViewText("contacts.relay.none_listed")};
    case ContactRelayView::List::Listed:
      break;
  }
  ContactRelayLine line;
  line.relay = RelayOriginHost(view.origin);
  if (line.relay.empty()) {
    line.relay = view.origin;
  }
  switch (view.reach) {
    case ContactRelayView::Reach::NotKnown:
      line.reach = ViewText("contacts.relay.reach.not_known");
      break;
    case ContactRelayView::Reach::Reachable:
      line.reach = ViewText("contacts.relay.reach.reachable");
      break;
    case ContactRelayView::Reach::NotRegistered:
      line.reach = ViewText("contacts.relay.reach.not_registered");
      break;
    case ContactRelayView::Reach::Unreachable:
      line.reach = ViewText("contacts.relay.reach.unreachable");
      break;
    case ContactRelayView::Reach::IdentityMismatch:
      line.reach = ViewText("contacts.relay.reach.identity_mismatch");
      break;
  }
  return line;
}

std::vector<Contact> BlockedContactsByName(const std::vector<Contact>& contacts) {
  std::vector<Contact> blocked;
  for (const Contact& contact : contacts) {
    if (contact.trust == TrustLevel::Blocked) {
      blocked.push_back(contact);
    }
  }
  std::stable_sort(blocked.begin(), blocked.end(), [](const Contact& a, const Contact& b) {
    return NameIndexLess(ContactEffectiveTitle(a), ContactEffectiveTitle(b));
  });
  return blocked;
}

void ContactsController::SyncBlocked() {
  view().blocked_rows.clear();
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || !contacts_ports_.list_contacts) {
    return;
  }
  auto stored = contacts_ports_.list_contacts();
  if (!stored) {
    return;
  }
  for (const Contact& contact : BlockedContactsByName(*stored)) {
    view().blocked_rows.push_back(ToContactListRow(contact, contacts_ports_));
  }
}

void ContactsController::DirtyBlocked() {
  model_.Dirty("blocked_rows");
}

int ContactsController::BlockedCount() const {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || !contacts_ports_.list_contacts) {
    return 0;
  }
  auto stored = contacts_ports_.list_contacts();
  return stored ? static_cast<int>(BlockedContactsByName(*stored).size()) : 0;
}

void ContactsController::OpenBlockedPeople() {
  if (blocked_open_ || !shell_navigation_.push_transient) {
    return;
  }
  FlushPending();
  SyncBlocked();
  blocked_open_ = true;
  DirtyBlocked();
  PaneSpec spec;
  spec.key = "blocked_people";
  shell_navigation_.push_transient(spec);
}

void ContactsController::OnBlockedPeopleDismissed() {
  blocked_open_ = false;
  view().blocked_rows.clear();
}

std::vector<ContactsController::GroupListRow> GroupListRowsByName(std::vector<GroupListEntry> entries) {
  std::stable_sort(entries.begin(), entries.end(),
                   [](const GroupListEntry& a, const GroupListEntry& b) { return NameIndexLess(a.title, b.title); });
  std::vector<ContactsController::GroupListRow> rows;
  rows.reserve(entries.size());
  for (const GroupListEntry& entry : entries) {
    ContactsController::GroupListRow row;
    row.thread_id = entry.thread_id.c_str();
    row.title = entry.title.c_str();
    row.members = ViewText("group_info.members", {{"count", std::to_string(entry.member_count)}}).c_str();
    const AvatarGlyph glyph = MakeAvatarGlyph(entry.title, entry.stable_id);
    row.avatar_letter = glyph.letter;
    row.avatar_tone = glyph.tone;
    rows.push_back(std::move(row));
  }
  return rows;
}

bool ContactsController::GroupsShown() const {
  return !group_list_page_ids_.empty() || new_chat_open_ || ContactsPageOpen() ||
         ChromeSnapshot().nav_tab == NavTab::Contacts;
}

void ContactsController::OnThreadsChanged() {
  if (group_list_page_ids_.empty()) {
    return; // nothing else here shows chats: the closed pages read the groups when they open
  }
  SyncGroupList();
  DirtyGroupList();
}

void ContactsController::SyncGroupList() {
  view().group_list_rows.clear();
  view().group_list_count = 0;
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || !contacts_ports_.list_groups) {
    return;
  }
  auto groups = contacts_ports_.list_groups();
  if (!groups) {
    log().warning << "Groups not listed: " << groups.error().message;
    return;
  }
  view().group_list_count = static_cast<int>(groups->size());
  if (!group_list_page_ids_.empty()) {
    view().group_list_rows = GroupListRowsByName(std::move(*groups));
  }
}

void ContactsController::DirtyGroupList() {
  model_.Dirty("group_list_rows");
  model_.Dirty("group_list_count");
}

void ContactsController::OpenGroupList() {
  if (!shell_navigation_.push_transient || ChromeSnapshot().top_page_key == "group_list") {
    return;
  }
  FlushPending();
  const int page_id = shell_navigation_.push_transient(PaneSpec{.key = "group_list"});
  group_list_page_ids_.push_back(page_id);
  SyncGroupList();
  DirtyGroupList();
}

void ContactsController::OnGroupListDismissed(const int page_id) {
  std::erase(group_list_page_ids_, page_id);
  if (group_list_page_ids_.empty()) {
    view().group_list_rows.clear();
  }
}

void ContactsController::CloseGroupList() {
  // The Groups page on the shown stack, and whatever is over it; the shell reports each back (OnGroupListDismissed).
  for (auto it = group_list_page_ids_.rbegin(); it != group_list_page_ids_.rend(); ++it) {
    const int page_id = *it;
    const bool shown =
        shell_navigation_.transient_on_shown_stack ? shell_navigation_.transient_on_shown_stack(page_id) : true;
    if (!shown) {
      continue;
    }
    if (shell_navigation_.close_transient) {
      shell_navigation_.close_transient(page_id);
    } else if (shell_navigation_.pop_transient) {
      shell_navigation_.pop_transient();
    }
    if (std::find(group_list_page_ids_.begin(), group_list_page_ids_.end(), page_id) != group_list_page_ids_.end()) {
      OnGroupListDismissed(page_id); // a shell that did not report it
    }
    return;
  }
}

void ContactsController::OnGroupListOpen(const std::string& thread_id) {
  if (thread_id.empty()) {
    return;
  }
  // Top of the stack first: this page, then New chat when it was opened from there; then the chat.
  CloseGroupList();
  CloseNewChatPage();
  OnOpenThread(thread_id);
}

void ContactsController::OnUnblockListed(const std::string& contact_id) {
  std::string name;
  for (const ContactListRow& row : view().blocked_rows) {
    if (row.id == contact_id.c_str()) {
      name = row.title.c_str();
    }
  }
  if (name.empty() || !SetContactTrust(contact_id, "unknown")) {
    return;
  }
  // The row goes in place and the bottom pill says who was unblocked.
  SyncBlocked();
  DirtyBlocked();
  ShowToast(ViewText("contacts.blocked.unblocked", {{"name", name}}));
  SyncLists();
  DirtyAll();
  if (contacts_ports_.notify_thread_changed) {
    contacts_ports_.notify_thread_changed();
  }
  NotifySurfaceChanged();
}

void ContactsController::OnOpenBlockedContact(const std::string& contact_id) {
  FlushPending();
  std::optional<CoveredDetail> under = CoverDetail();
  LoadSelectedDetail(contact_id);
  if (view().selected.id.empty() || !shell_navigation_.push_transient) {
    if (under) {
      RestoreDetail(*under);
    }
    return;
  }
  // Pushed over the list (not through OpenContactDetailPane: the Settings tab keeps its page under both).
  PushDetailPage(std::move(under));
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OnRefreshContact() {
  if (view().selected.id.empty() || view().selected.member_preview || !contacts_ports_.refresh_contact) {
    return;
  }
  const std::string contact_id = view().selected.id.c_str();
  if (refreshing_contacts_.count(contact_id) > 0) {
    return; // pressed again while it runs
  }
  FlushPending();
  // The devices and the relays are asked off the UI thread; the outcome comes back here.
  const bool started = contacts_ports_.refresh_contact(
      contact_id, lifetime_.Bind([this, contact_id](const ContactRefreshResult& result) {
        OnContactRefreshed(contact_id, result);
      }));
  if (!started) {
    return;
  }
  refreshing_contacts_.insert(contact_id);
  view().selected.refreshing = true;
  model_.Dirty("selected");
}

void ContactsController::OnContactRefreshed(const std::string& contact_id, const ContactRefreshResult& result) {
  refreshing_contacts_.erase(contact_id);
  const ContactRefreshNotice notice = DescribeContactRefresh(result);
  if (notice.ok) {
    UserFeedback::Ok(notice.text);
  } else {
    UserFeedback::Fail(notice.text);
  }
  if (view().selected.id.c_str() != contact_id) {
    if (result.Changed()) {
      SyncLists();
      DirtyAll();
    }
    return; // another page is open now: its own state stays
  }
  LoadSelectedDetail(contact_id);
  if (result.Changed()) {
    SyncLists();
  }
  DirtyAll();
  NotifySurfaceChanged();
}

void ContactsController::OnRemoveContact() {
  if (!contacts_ports_.snapshot || !contacts_ports_.snapshot().initialized || view().selected.id.empty() ||
      !contacts_ports_.remove_contact) {
    return;
  }

  const std::string contact_id = view().selected.id.c_str();
  const std::string display_name =
      view().selected.display_name.empty() ? ViewText("contacts.this_contact") : view().selected.display_name.c_str();
  const std::string message = ViewText("contacts.remove_confirm_body", {{"name", display_name}});

  ShowConfirm(
      ViewText("contacts.remove"), message,
      [this, contact_id](const bool ok) {
        if (!ok) {
          return;
        }
        auto removed = contacts_ports_.remove_contact(contact_id);
        if (!removed) {
          UserFeedback::Fail(ViewText("contacts.err.remove"));
          return;
        }
        if (!*removed) {
          ShowToast(ViewText("contacts.err.not_found"));
          return;
        }
        // Another contact's page that is showing (a swiped row was removed) stays; the removed one's page goes.
        if (view().selected.id.empty() || view().selected.id == contact_id.c_str()) {
          if (!CloseContactDetailPane()) {
            OnDetailDismissed();
          }
        }
        SyncLists(); // the person is gone from New chat's list at once
        DirtyAll();
        ShowToast(ViewText("contacts.toast.removed"));
        if (contacts_ports_.notify_thread_changed) {
          contacts_ports_.notify_thread_changed();
        }
        NotifySurfaceChanged();
      },
      true);
}

void ContactsController::OnOpenThread(const std::string& thread_id) {
  if (thread_id.empty()) {
    return;
  }
  LeavePages();
  SelectChatsToOpen();
  if (shell_navigation_.set_primary_pane) {
    shell_navigation_.set_primary_pane("chat");
  }
  if (chat_ports_.select_thread) {
    chat_ports_.select_thread(thread_id);
  }
}

// The phone list renders contact_sections and the index strip, not `contacts`: all of them change with the filter.
void ContactsController::OnSearchChanged() {
  SyncFromStore();
  model_.Dirty("contacts");
  model_.Dirty("contact_sections");
  model_.Dirty("contact_index");
  model_.Dirty("contact_index_bubble");
  model_.Dirty("search_query");
}

// ---- The phone Add contact sheet (Kenneth 2026-11-04: the "+" opens a big sheet, not a small menu) ----

namespace {
constexpr uint32_t kAddSearchDebounceMs = 300;
constexpr size_t kAddMaxHits = 10;
} // namespace

void ContactsController::OpenAddContactPage() {
  if (!AccountAllows([this]() { OpenAddContactPage(); })) {
    return;
  }
  if (add_open_ || !shell_navigation_.push_layer) {
    return;
  }
  view().add_query = "";
  view().add_rows.clear();
  add_hits_.clear();
  view().add_searching = false;
  view().add_no_results = false;
  add_search_deadline_ms_ = 0;
  ++add_search_generation_;
  LoadMyAccount();
  view().can_scan = static_cast<bool>(scan_ports_.scan_qr);
  view().can_new_group = static_cast<bool>(chat_ports_.open_new_group);
  add_open_ = true;
  DirtyAddContact();
  if (view().compact_layout && shell_navigation_.push_transient) {
    // A full-screen page like New chat: the shell's round back, the edge swipe and the system back close it and
    // report it through OnAddContactDismissed (Application's transient-popped hook).
    add_is_transient_ = true;
    PaneSpec page;
    page.key = "add_contact";
    shell_navigation_.push_transient(page);
    return;
  }
  PaneSpec spec;
  spec.key = "add_contact";
  spec.page_sheet = true;
  add_layer_id_ = shell_navigation_.push_layer(spec);
  if (flow_coordinator_.begin_modal) {
    flow_coordinator_.begin_modal(add_layer_id_, {}, [this]() { OnAddContactDismissed(); });
  }
}

void ContactsController::OnAddContactDismissed() {
  add_open_ = false;
  add_is_transient_ = false;
  add_layer_id_ = -1;
  add_search_deadline_ms_ = 0;
  ++add_search_generation_; // a search still in flight answers into nothing
}

void ContactsController::CloseAddContactPage() {
  if (!add_open_) {
    return;
  }
  if (add_is_transient_) {
    if (shell_navigation_.pop_transient) {
      shell_navigation_.pop_transient();
    }
    OnAddContactDismissed();
    return;
  }
  const int layer_id = add_layer_id_;
  if (flow_coordinator_.end_modal) {
    flow_coordinator_.end_modal();
  }
  OnAddContactDismissed();
  if (layer_id >= 0 && shell_navigation_.close_layer) {
    shell_navigation_.close_layer(layer_id);
  }
}

void ContactsController::DirtyAddContact() {
  for (const char* name : {"add_query", "add_rows", "add_searching", "add_no_results", "my_has_account", "my_name",
                           "my_account_id", "my_account_id_shown", "my_has_icon", "my_icon_src", "my_avatar_letter",
                           "my_avatar_tone", "my_qr_svg_rml", "can_scan", "can_new_group"}) {
    model_.Dirty(name);
  }
}

void ContactsController::LoadMyAccount() {
  const ProfileIdentityView identity =
      account_ports_.load_identity ? account_ports_.load_identity() : ProfileIdentityView{};
  view().my_has_account = identity.ready && !identity.account_id.empty();
  my_nickname_ = identity.nickname;
  my_locator_ = identity.contact_locator;
  const std::string name = identity.nickname.empty() ? ViewText("people_picker.unnamed") : identity.nickname;
  view().my_name = name.c_str();
  view().my_account_id = identity.account_id.c_str();
  // Shown without the internal "account:" kind prefix; copy and share keep the full id.
  std::string shown_id = identity.account_id;
  if (constexpr std::string_view kPrefix = "account:"; shown_id.rfind(kPrefix, 0) == 0) {
    shown_id.erase(0, kPrefix.size());
  }
  view().my_account_id_shown = shown_id.c_str();
  view().my_has_icon = identity.profile_has_icon && !identity.profile_icon_path.empty();
  view().my_icon_src = identity.profile_icon_path.c_str();
  const AvatarGlyph glyph = MakeAvatarGlyph(name, AvatarStableId(identity.account_id, identity.peer_id));
  view().my_avatar_letter = glyph.letter.c_str();
  view().my_avatar_tone = glyph.tone;
}

void ContactsController::TypeInAddContact(const std::string& query) {
  view().add_query = query.c_str();
  OnAddSearchChanged();
}

// Typing searches as you type: each keystroke restarts a 300 ms wait, then the directory is asked once.
void ContactsController::OnAddSearchChanged() {
  ++add_search_generation_;
  view().add_rows.clear();
  add_hits_.clear();
  view().add_no_results = false;
  if (util::Trim(view().add_query.c_str()).empty()) {
    view().add_searching = false;
    add_search_deadline_ms_ = 0;
  } else {
    view().add_searching = true;
    add_search_deadline_ms_ = SDL_GetTicks() + kAddSearchDebounceMs;
  }
  DirtyAddContact();
}

void ContactsController::RunAddSearch() {
  const std::string query = util::Trim(view().add_query.c_str());
  if (query.empty()) {
    return;
  }
  if (!contacts_ports_.search_people) {
    view().add_searching = false;
    view().add_no_results = true;
    DirtyAddContact();
    return;
  }
  const uint64_t generation = add_search_generation_;
  AppRuntime::PostWorkerAndReplyOnUI<Roe<std::vector<mesh::DirectoryHit>>>(
      WorkerLane::Normal, [search = contacts_ports_.search_people, query]() { return search(query); },
      [query, generation](Roe<std::vector<mesh::DirectoryHit>> hits) {
        ContactsController::Instance().OnAddSearched(query, generation, std::move(hits));
      });
}

void ContactsController::OnAddSearched(const std::string& /*query*/, const uint64_t generation,
                                       Roe<std::vector<mesh::DirectoryHit>> hits) {
  if (!add_open_ || generation != add_search_generation_) {
    return; // typed on, or the sheet closed
  }
  view().add_searching = false;
  if (!hits) {
    if (ClassifyPeopleLookupError(hits.error()) == PeopleLookupFailure::DirectoryUnreachable) {
      UserFeedback::Fail(ViewText("contacts.err.directory_unreachable"));
    } else {
      log().warning << "People lookup failed: " << LookupFailureForLog(hits.error());
      UserFeedback::Fail(ViewText("contacts.err.add"));
    }
    DirtyAddContact();
    return;
  }
  view().add_no_results = hits->empty();
  for (size_t i = 0; i < hits->size() && i < kAddMaxHits; ++i) {
    const mesh::DirectoryHit& hit = (*hits)[i];
    const std::string name = !hit.display_name.empty()
                                 ? hit.display_name
                                 : (!hit.nickname.empty() ? hit.nickname : ViewText("people.result.unknown_person"));
    const std::string id = PrimaryAccountIdFromHit(hit).value_or("");
    AddHitRow row;
    row.index = std::to_string(add_hits_.size()).c_str();
    row.title = name.c_str();
    row.short_id = ShortPersonId(id).c_str();
    const AvatarGlyph glyph = MakeAvatarGlyph(name, id);
    row.avatar_letter = glyph.letter.c_str();
    row.avatar_tone = glyph.tone;
    view().add_rows.push_back(std::move(row));
    add_hits_.push_back(hit);
  }
  DirtyAddContact();
}

// A result chosen: the sheet goes, and the existing add flow (already a contact / ask first / add) takes over.
void ContactsController::OnAddPick(const std::string& index) {
  size_t i = 0;
  try {
    i = static_cast<size_t>(std::stoul(index));
  } catch (...) {
    return;
  }
  if (i >= add_hits_.size()) {
    return;
  }
  const mesh::DirectoryHit hit = add_hits_[i];
  const std::string query = util::Trim(view().add_query.c_str());
  CloseAddContactPage();
  OfferHit(hit, query);
}

void ContactsController::OnAddAction(const std::string& action) {
  if (action == "scan") {
    CloseAddContactPage();
    OnScanQr();
  } else if (action == "qr") {
    if (!view().my_has_account || my_locator_.empty()) {
      ShowToast(ViewText("settings.profile.no_peer_id"));
      return;
    }
    CloseAddContactPage();
    OpenMyQrPage();
  } else if (action == "invite") {
    OnAddShare({});
  } else if (action == "group") {
    CloseAddContactPage();
    CloseNewChatPage(); // as New chat's own New group: the group's chat must not open under it
    OnNewGroup();
  }
}

void ContactsController::OnAddCopyId() {
  if (!AccountAllows([this]() { OnAddCopyId(); })) {
    return;
  }
  if (!view().my_has_account) {
    return;
  }
  CopyToClipboard(view().my_account_id);
  ShowToast(ViewText("contacts.add_sheet.id_copied"));
}

void ContactsController::OnAddShare(const ShareAnchor anchor) {
  if (!AccountAllows([this, anchor]() { OnAddShare(anchor); })) {
    return;
  }
  // Same invite as Me > Profile > Share: name, account id and the locator a friend pastes into Add contact.
  if (!view().my_has_account) {
    ShowToast(ViewText("settings.profile.no_peer_id"));
    return;
  }
  ShareInviteOrCopy(
      AccountInviteText(my_nickname_, view().my_account_id.c_str(), my_locator_),
      [](const std::string& text, const ShareAnchor at) { return PlatformShareText(Backend::GetWindow(), text, at); },
      anchor, [](const std::string& text) { CopyToClipboard(text); });
}

void ContactsController::OpenMyQr() {
  if (!AccountAllows([this]() { OpenMyQr(); })) {
    return;
  }
  LoadMyAccount(); // the scanner may open from outside the Add contact sheet, which loads it otherwise
  if (!view().my_has_account || my_locator_.empty()) {
    ShowToast(ViewText("settings.profile.no_peer_id"));
    return;
  }
  OpenMyQrPage();
}

// My QR code: the invite locator as a QR in its own sheet.
void ContactsController::OpenMyQrPage() {
  OpenQrPage(QrOwner::Mine, view().my_name.c_str(), my_locator_, ViewText("contacts.my_qr_hint"));
}

void ContactsController::OpenQrPage(const QrOwner owner, const std::string& name, const std::string& locator,
                                    const std::string& hint) {
  qr_owner_ = owner;
  qr_locator_ = locator;
  view().qr_name = name.c_str();
  view().qr_hint = hint.c_str();
  QrShape shape;
  auto qr = QrSvgContent(locator, &shape);
  view().my_qr_svg_rml = qr ? qr.value().c_str() : "";
  const QrDisplay display = model_.QrSide(ChromeSnapshot().layout_mode == LayoutMode::Compact);
  view().qr_size = display.css.c_str();
  if (qr) {
    ReportQrShown(shape, display);
  }
  view().qr_can_share = static_cast<bool>(account_ports_.share_image);
  view().qr_can_share_file = PlatformCanShareFile() && !locator.empty();
  const ImageSaveKind kind = account_ports_.save_image ? account_ports_.save_image_kind : ImageSaveKind::None;
  view().qr_save_label = kind == ImageSaveKind::Photos ? ViewText("contacts.qr.save_photos").c_str()
                         : kind == ImageSaveKind::File ? ViewText("contacts.qr.save_file").c_str()
                                                       : "";
  for (const char* var :
       {"my_qr_svg_rml", "qr_size", "qr_name", "qr_hint", "qr_can_share", "qr_can_share_file", "qr_save_label"}) {
    model_.Dirty(var);
  }
  if (my_qr_open_ || !shell_navigation_.push_layer) {
    return; // already showing: what it shows is the new owner's now
  }
  my_qr_open_ = true;
  PaneSpec spec;
  spec.key = "my_qr";
  spec.page_sheet = true;
  my_qr_layer_id_ = shell_navigation_.push_layer(spec);
  if (flow_coordinator_.begin_modal) {
    flow_coordinator_.begin_modal(my_qr_layer_id_, {}, [this]() { OnMyQrDismissed(); });
  }
  if (shell_navigation_.watch_layer_closed) {
    // The brightness lives as long as the layer, whichever way it goes (the flow coordinator tracks only one page).
    const int layer_id = my_qr_layer_id_;
    shell_navigation_.watch_layer_closed(layer_id, [this, layer_id]() {
      if (my_qr_layer_id_ == layer_id) {
        OnMyQrDismissed();
      }
    });
  }
  QrBrightness().Want(QrBrightnessHold::kMyQr, true);
}

void ContactsController::OnViewportResized() {
  if (!my_qr_open_) {
    return;
  }
  const QrDisplay display = model_.QrSide(ChromeSnapshot().layout_mode == LayoutMode::Compact);
  if (view().qr_size != display.css.c_str()) {
    view().qr_size = display.css.c_str();
    model_.Dirty("qr_size");
  }
}

void ContactsController::OnShareQrImage(const ShareAnchor anchor) {
  if (!account_ports_.share_image || qr_locator_.empty()) {
    return;
  }
  auto png = QrPngBytes(qr_locator_);
  if (!png) {
    log().warning << "share QR image: " << png.error().message;
    ShowToast(ViewText("contacts.qr.share_failed"));
    return;
  }
  if (!account_ports_.share_image(*png, anchor)) {
    ShowToast(ViewText("contacts.qr.share_failed"));
  }
}

void ContactsController::OnShareCardFile(const ShareAnchor anchor) {
  std::string file;
  if (qr_owner_ == QrOwner::Mine && account_ports_.own_card_file) {
    if (auto made = account_ports_.own_card_file()) {
      file = *made;
    }
  }
  if (file.empty()) {
    auto locator = FindContactLocator(qr_locator_);
    auto made = locator ? ContactCardFile(*locator) : Roe<std::string>(locator.error());
    if (!made) {
      ShowToast(ViewText("contacts.qr.share_failed"));
      return;
    }
    file = *made;
  }
  // One folder holding the card being shared: the one before goes (the share sheet has read it by now), so cards do
  // not gather in the temporary folder. The file is named for its person, as the receiver sees it.
  std::error_code fs_error;
  const std::filesystem::path dir = std::filesystem::temp_directory_path(fs_error) / "pp-card-share";
  if (!fs_error) {
    std::filesystem::remove_all(dir, fs_error);
    fs_error.clear();
    std::filesystem::create_directories(dir, fs_error);
  }
  const std::string file_name = CardFileNameFor(view().qr_name.c_str());
  const std::filesystem::path path = dir / std::filesystem::path(std::u8string(file_name.begin(), file_name.end()));
  if (fs_error || !(std::ofstream(path, std::ios::binary) << file)) {
    ShowToast(ViewText("contacts.qr.share_failed"));
    return;
  }
  if (!PlatformShareFile(Backend::GetWindow(), path.string(), "application/json", anchor)) {
    ShowToast(ViewText("contacts.qr.share_failed"));
  }
}

void ContactsController::OnSaveQrImage() {
  if (!account_ports_.save_image || account_ports_.save_image_kind == ImageSaveKind::None || qr_locator_.empty()) {
    return;
  }
  auto png = QrPngBytes(qr_locator_);
  if (!png) {
    log().warning << "save QR image: " << png.error().message;
    ShowToast(ViewText("contacts.qr.save_failed"));
    return;
  }
  // The answer may come on any thread; the pill belongs on the UI thread.
  account_ports_.save_image("pp-qr-code.png", std::move(*png), [](const ImageSaveResult result) {
    AppRuntime::PostUI([result]() { ContactsController::Instance().OnQrImageSaved(result); });
  });
}

void ContactsController::OnQrImageSaved(const ImageSaveResult result) {
  switch (result) {
    case ImageSaveResult::Saved:
      ShowToast(ViewText(account_ports_.save_image_kind == ImageSaveKind::Photos ? "contacts.qr.saved_photos"
                                                                                 : "contacts.qr.saved_file"));
      break;
    case ImageSaveResult::Denied:
      ShowToast(ViewText("contacts.qr.save_denied"), ToastDuration::Long);
      break;
    case ImageSaveResult::Failed:
      ShowToast(ViewText("contacts.qr.save_failed"));
      break;
    case ImageSaveResult::Cancelled:
      break;
  }
}

// A friend's QR code in the same sheet: his Account ID and his own nickname (never the remark), so a scan adds him.
void ContactsController::OpenSelectedFriendQr() {
  if (view().selected.id.empty() || !view().selected.can_share_qr) {
    ShowToast(ViewText("contacts.share.no_account"));
    return;
  }
  const std::string name = view().selected.nickname.empty() ? std::string(view().selected.short_id.c_str())
                                                            : std::string(view().selected.nickname.c_str());
  OpenQrPage(QrOwner::Friend, name, view().selected.share_locator, ViewText("contacts.friend_qr_hint"));
}

std::string ContactsController::FriendShareText() const {
  return FriendInviteText(view().selected.nickname.c_str(), view().selected.share_account_id,
                          view().selected.share_locator);
}

void ContactsController::OnShareFriendAccount() {
  if (!view().selected.can_share_account) {
    ShowToast(ViewText("contacts.share.no_account"));
    return;
  }
  ShareInviteOrCopy(
      FriendShareText(),
      [](const std::string& text, const ShareAnchor at) { return PlatformShareText(Backend::GetWindow(), text, at); },
      {}, [](const std::string& text) { CopyToClipboard(text); });
}

std::vector<ContextMenuAction> ContactsController::ShareFriendActions(const MenuAnchor& at) {
  std::vector<ContextMenuAction> actions;
  if (view().selected.id.empty()) {
    return actions;
  }
  if (view().selected.can_share_account) {
    actions.push_back({.id = "share_friend_account",
                       .label = ViewText("contacts.share_others.account"),
                       .run = []() { ContactsController::Instance().OnShareFriendAccount(); },
                       .detail = ViewText("contacts.share_others.account_detail")});
  }
  actions.push_back({.id = "share_friend_card",
                     .label = ViewText("contacts.share_others.card"),
                     .run = [at]() { ContactsController::Instance().OnShareContact(at); },
                     .detail = ViewText("contacts.share_others.card_detail")});
  if (view().selected.can_share_qr) {
    actions.push_back({.id = "share_friend_qr",
                       .label = ViewText("contacts.share_others.qr"),
                       .run = []() { ContactsController::Instance().OpenSelectedFriendQr(); },
                       .detail = ViewText("contacts.share_others.qr_detail")});
  }
  return actions;
}

void ContactsController::OnShareFriend(const MenuAnchor& at) {
  std::vector<ContextMenuAction> actions = ShareFriendActions(at);
  if (actions.empty()) {
    return;
  }
  ShowMenuAt(at, std::move(actions), ViewText("contacts.share_others.title"));
}

void ContactsController::OnMyQrDismissed() {
  my_qr_open_ = false;
  my_qr_layer_id_ = -1;
  QrBrightness().Want(QrBrightnessHold::kMyQr, false);
}

} // namespace pp::dude::present
