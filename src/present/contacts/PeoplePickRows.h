#pragma once

#include "messaging/hub/MessagingContactsPorts.h"
#include "present/CallActionsPorts.h"
#include "product/MessagingPeoplePickerPorts.h"
#include "view/contacts/PeoplePickerModel.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace pp::dude::present {

/**
 * Who a people picker lists, worked out from the ports alone: the rows for a search (`search`, as typed) with the
 * ticked ones (`selected`, by row id) ticked. The picker shows them; these read nothing of it.
 */
struct PickSources {
  const MessagingPeoplePickerPorts& picker;
  const MessagingContactsPorts& contacts;
  const CallActionsPorts& call;
};

struct PickRows {
  std::vector<::pp::dude::view::PeoplePickerRow> rows;
  /** Each row's account to invite (a contact's for a contact row, the row's own for an account row). */
  std::unordered_map<std::string, std::string> identity_for_row;
};

/** A group call's people: the group chat `thread_id`'s members but us and the blocked, by name. */
PickRows GroupCallRows(const PickSources& sources, const std::string& thread_id, const std::string& search,
                       const std::unordered_set<std::string>& selected);
/** Guests for the call `call_id`: contacts who can be reached and are not in it (and may be added, V062 2). */
PickRows CallAddGuestRows(const PickSources& sources, const std::string& call_id, const std::string& search,
                          const std::unordered_set<std::string>& selected);
/** G022: the call `call_id`'s people but us, as account rows (they need not be contacts). */
PickRows CallMakeGroupRows(const PickSources& sources, const std::string& call_id, const std::string& search,
                           const std::unordered_set<std::string>& selected);

/** Someone in a call by their account: their contact's name, the nickname on their card, else unnamed. */
std::string CallMemberName(const MessagingPeoplePickerPorts& picker, const std::string& identity);
/** A group member's contact: by the roster's contact id, else by their account. */
std::optional<Contact> ContactForMember(const MessagingPeoplePickerPorts& picker,
                                        const MessagingContactsPorts& contacts, const GroupRosterMember& member);

/** A contact a picker may list: not blocked, with an account to reach, and reachable once messaging is up. */
bool ContactIsSelectable(const Contact& contact, const MessagingContactsPorts& ports);
/** Under a contact's name: their short account id, else their peer id, else a server nickname unlike the name. */
std::string ContactSubtitle(const Contact& contact);
/** `search` in lower case, as the matches below take it. */
std::string LowerQuery(std::string search);
bool ContainsIgnoreCase(const std::string& hay, const std::string& query_lower);
/** The contact's name, server nickname or one of its ids holds the query (all do for an empty one). */
bool MatchesQuery(const Contact& contact, const std::string& query_lower);
bool MatchesIdentityQuery(const std::string& title, const std::string& identity, const std::string& query_lower);

} // namespace pp::dude::present
