#include "present/contacts/PeoplePickRows.h"

#include "core/people/ContactReachability.h"
#include "core/people/ContactTypes.h"
#include "core/people/PeerDisplayLabel.h"
#include "core/directory/DirectoryCodecs.h"
#include "core/directory/DirectoryWords.h"
#include "delivery/DirectChatTargetFromContact.h"
#include "present/types/Names.h"
#include "view/PeoplePickerLogic.h"
#include "view/ViewSystem.h"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace pp::dude::present {
namespace {

using PickerRow = ::pp::dude::view::PeoplePickerRow;

bool Initialized(const MessagingContactsPorts& contacts) {
  return contacts.snapshot && contacts.snapshot().initialized;
}

} // namespace

std::string LowerQuery(std::string search) {
  std::transform(search.begin(), search.end(), search.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return search;
}

std::optional<Contact> ContactForMember(const MessagingPeoplePickerPorts& picker,
                                        const MessagingContactsPorts& contacts, const GroupRosterMember& member) {
  if (!member.contact_id.empty() && contacts.get_contact) {
    if (auto loaded = contacts.get_contact(member.contact_id); loaded && *loaded) {
      return **loaded;
    }
  }
  if (picker.find_contact_by_identity) {
    if (auto found = picker.find_contact_by_identity(member.member_identity, core::ContactIdKind::Account);
        found && *found) {
      return **found;
    }
  }
  return std::nullopt;
}

bool ContactIsSelectable(const Contact& contact, const MessagingContactsPorts& ports) {
  if (contact.trust == TrustLevel::Blocked) {
    return false;
  }
  const DirectChatTarget target = DirectChatTargetFromContact(contact, ThreadChannel::E2ePublic);
  if (target.peer_identity_value.empty()) {
    return false;
  }
  if (ports.snapshot && ports.snapshot().messaging_ready && ports.is_contact_reachable) {
    return ports.is_contact_reachable(contact);
  }
  if (target.peer_identity_kind == ContactIdKindToString(core::ContactIdKind::PeerId) && contact.multiaddrs.empty()) {
    return false;
  }
  return true;
}

std::string ContactSubtitle(const Contact& contact) {
  for (const core::ContactId& id : contact.ids) {
    if (id.kind == core::ContactIdKind::Account && id.primary) {
      return ShortPersonId(id.value);
    }
  }
  for (const core::ContactId& id : contact.ids) {
    if (id.kind == core::ContactIdKind::PeerId) {
      return ShortPersonId(id.value);
    }
  }
  if (!contact.server_nickname.empty() && contact.server_nickname != contact.display_name) {
    return contact.server_nickname;
  }
  return {};
}

bool ContainsIgnoreCase(const std::string& hay, const std::string& query_lower) {
  if (query_lower.empty()) {
    return true;
  }
  std::string lower = hay;
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return lower.find(query_lower) != std::string::npos;
}

bool MatchesQuery(const Contact& contact, const std::string& query_lower) {
  if (query_lower.empty()) {
    return true;
  }
  if (ContainsIgnoreCase(contact.display_name, query_lower) ||
      ContainsIgnoreCase(contact.server_nickname, query_lower)) {
    return true;
  }
  for (const core::ContactId& id : contact.ids) {
    if (ContainsIgnoreCase(id.value, query_lower)) {
      return true;
    }
  }
  return false;
}

bool MatchesIdentityQuery(const std::string& title, const std::string& identity, const std::string& query_lower) {
  if (query_lower.empty()) {
    return true;
  }
  return ContainsIgnoreCase(title, query_lower) || ContainsIgnoreCase(identity, query_lower);
}

PickRows GroupCallRows(const PickSources& sources, const std::string& thread_id, const std::string& search,
                       const std::unordered_set<std::string>& selected) {
  PickRows out;
  if (!Initialized(sources.contacts) || thread_id.empty() || !sources.picker.get_thread ||
      !sources.picker.list_group_roster) {
    return out;
  }
  auto thread = sources.picker.get_thread(thread_id);
  if (!thread || !*thread || !(*thread)->group_id) {
    return out;
  }
  auto roster = sources.picker.list_group_roster(*(*thread)->group_id);
  if (!roster) {
    return out;
  }
  std::string local_identity;
  if (sources.picker.local_account_identity) {
    if (auto identity = sources.picker.local_account_identity()) {
      local_identity = *identity;
    }
  }
  const std::string query = LowerQuery(search);

  struct RowCandidate {
    std::string identity;
    std::string title;
    std::string subtitle;
  };
  std::vector<RowCandidate> candidates;
  for (const GroupRosterMember& member : *roster) {
    if (member.member_identity.empty() || member.member_identity == local_identity) {
      continue;
    }
    const std::string& identity = member.member_identity;
    const std::optional<Contact> contact = ContactForMember(sources.picker, sources.contacts, member);
    if (contact && contact->trust == TrustLevel::Blocked) {
      continue;
    }

    RowCandidate candidate;
    candidate.identity = identity;
    if (contact) {
      candidate.title = FormatContactTitle(*contact);
      candidate.subtitle = ContactSubtitle(*contact);
      if (!MatchesQuery(*contact, query) && !ContainsIgnoreCase(identity, query)) {
        continue;
      }
    } else {
      candidate.title = ShortPersonId(identity);
      if (!MatchesIdentityQuery(candidate.title, identity, query)) {
        continue;
      }
    }
    if (candidate.title.empty()) {
      candidate.title = ViewText("people_picker.unnamed");
    }
    candidates.push_back(std::move(candidate));
  }
  std::sort(candidates.begin(), candidates.end(),
            [](const RowCandidate& a, const RowCandidate& b) { return a.title < b.title; });

  out.rows.reserve(candidates.size());
  for (const RowCandidate& candidate : candidates) {
    PickerRow row;
    row.id = candidate.identity.c_str();
    row.title = candidate.title.c_str();
    row.subtitle = candidate.subtitle.c_str();
    row.locked = false;
    row.selected = selected.count(candidate.identity) > 0;
    out.identity_for_row[candidate.identity] = candidate.identity;
    out.rows.push_back(std::move(row));
  }
  return out;
}

PickRows CallAddGuestRows(const PickSources& sources, const std::string& call_id, const std::string& search,
                          const std::unordered_set<std::string>& selected) {
  PickRows out;
  if (!Initialized(sources.contacts) || call_id.empty() || !sources.call.invite_identities ||
      !sources.contacts.list_contacts || !sources.picker.list_call_participants) {
    return out;
  }
  std::unordered_set<std::string> joined_identities;
  if (auto participants = sources.picker.list_call_participants(call_id)) {
    for (const CallParticipant& row : *participants) {
      joined_identities.insert(row.identity);
    }
  }

  auto stored = sources.contacts.list_contacts();
  if (!stored) {
    return out;
  }
  const std::string query = LowerQuery(search);

  std::vector<Contact> candidates;
  for (const Contact& contact : *stored) {
    if (!ContactIsSelectable(contact, sources.contacts)) {
      continue;
    }
    const DirectChatTarget target = DirectChatTargetFromContact(contact, ThreadChannel::E2ePublic);
    if (target.peer_identity_value.empty()) {
      continue;
    }
    // Joined only — Left/Declined remain selectable for re-invite after eject/drop.
    if (joined_identities.count(target.peer_identity_value) > 0) {
      continue;
    }
    // V062 2: in a group's call, someone outside the group only for a member the preset lets bring guests.
    if (sources.call.may_add_to_call && !sources.call.may_add_to_call(target.peer_identity_value)) {
      continue;
    }
    if (!MatchesQuery(contact, query)) {
      continue;
    }
    candidates.push_back(contact);
  }
  std::sort(candidates.begin(), candidates.end(),
            [](const Contact& a, const Contact& b) { return FormatContactTitle(a) < FormatContactTitle(b); });

  out.rows.reserve(candidates.size());
  for (const Contact& contact : candidates) {
    const DirectChatTarget target = DirectChatTargetFromContact(contact, ThreadChannel::E2ePublic);
    PickerRow row;
    row.id = contact.id.c_str();
    row.title = FormatContactTitle(contact).c_str();
    if (row.title.empty()) {
      row.title = ViewText("people_picker.unnamed").c_str();
    }
    row.subtitle = ContactSubtitle(contact).c_str();
    row.locked = false;
    row.selected = selected.count(contact.id) > 0;
    out.identity_for_row[contact.id] = target.peer_identity_value;
    out.rows.push_back(std::move(row));
  }
  return out;
}

PickRows CallMakeGroupRows(const PickSources& sources, const std::string& call_id, const std::string& search,
                           const std::unordered_set<std::string>& selected) {
  PickRows out;
  if (!Initialized(sources.contacts) || call_id.empty() || !sources.picker.list_call_participants) {
    return out;
  }
  std::vector<std::string> joined;
  if (auto participants = sources.picker.list_call_participants(call_id)) {
    for (const CallParticipant& row : *participants) {
      joined.push_back(row.identity);
    }
  }
  std::string self;
  if (sources.picker.local_account_identity) {
    self = sources.picker.local_account_identity().value_or("");
  }
  const std::string query = LowerQuery(search);
  for (const std::string& identity : CallMakeGroupPick(joined, self)) {
    const std::string title = CallMemberName(sources.picker, identity);
    if (!MatchesIdentityQuery(title, identity, query)) {
      continue;
    }
    PickerRow row;
    row.id = identity.c_str();
    row.title = title.c_str();
    std::optional<Contact> contact;
    if (sources.picker.find_contact_by_identity) {
      if (auto found = sources.picker.find_contact_by_identity(identity, core::ContactIdKind::Account); found) {
        contact = *found;
      }
    }
    row.subtitle = contact ? ContactSubtitle(*contact).c_str() : ViewText("people_picker.in_this_call").c_str();
    row.selected = selected.count(identity) > 0;
    out.rows.push_back(std::move(row));
  }
  return out;
}

std::string CallMemberName(const MessagingPeoplePickerPorts& picker, const std::string& identity) {
  if (picker.find_contact_by_identity) {
    if (auto contact = picker.find_contact_by_identity(identity, core::ContactIdKind::Account); contact && *contact) {
      if (std::string title = FormatContactTitle(**contact); !title.empty()) {
        return title;
      }
    }
  }
  if (picker.kept_card_nickname) {
    if (std::string nickname = picker.kept_card_nickname(identity); !nickname.empty()) {
      return nickname;
    }
  }
  return ViewText("people_picker.unnamed");
}

} // namespace pp::dude::present
