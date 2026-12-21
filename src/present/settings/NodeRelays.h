#pragma once

#include "present/settings/SettingsPortsViews.h"
#include "core/net/OurRelaysStore.h"
#include "messaging/hub/ConversationsFacade.h" // NodeRelayStatus, IssuedInvite: what the facade lists

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/** Someone we invited to a relay of ours, as the page shows them (the app maps RelayInvites' list into it). */
struct NodeRelayInviteeFacts {
  std::string account_id;
  /** Their name as this device shows it; empty: their Account ID is shown short. */
  std::string name;
  int64_t expires_at_ms = 0;
  /** They kept the invite (`relay_invite_ack`). */
  bool confirmed = false;
};

/** What the page knows of one node relay (the app maps the hub's NodeRelays() and invites into it). */
struct NodeRelayFacts {
  RelayId relay_id;
  /** Ours: its certificate names this account. Else whose it is (`owner_name`, empty: the owner's id short). */
  bool ours = false;
  std::string owner_name;
  /** A friend's relay: the owner's Account ID (Message on its page); empty for ours. */
  std::string owner_account_id;
  RelayRegistrationRecord registration;
  enum class Reach { Unknown, Ok, Failed };
  Reach reach = Reach::Unknown;
  std::vector<NodeRelayInviteeFacts> invitees;
};

/** An invite waiting for the person (RelayInvites::Pending, mapped by the app). */
struct PendingRelayInviteFacts {
  RelayId relay_id;
  std::string from_account_id;
  /** Their name as this device shows it; empty: their Account ID short. */
  std::string from_name;
  int64_t expires_at_ms = 0;
};

/**
 * Me → My relays, its node relays (node-relay NR4): ours and the friends' we were invited to, after the https relays.
 * On the main device (`editable`) each may be removed, ours invited to (who is invited shows under it, each revocable),
 * another added while there are fewer than four, and the delivery chosen (`first` / `all`, NR009); elsewhere it shows.
 */
NodeRelaysView NodeRelaysViewFor(const std::vector<NodeRelayFacts>& relays, bool delivery_all, bool editable);

/** Invites to others' relays waiting for the person, newest last. */
std::vector<PendingRelayInviteView> PendingRelayInvitesViewFor(const std::vector<PendingRelayInviteFacts>& invites);

/** What My relays' one Add field was given, by the kind of what it holds (own-node-screens ON003, ON007). */
enum class RelayAddKind {
  /** Anything else: an https relay's link (`https://host#…`), checked by the https add. */
  kHttps,
  /** A node relay's link (`pp-relay-v1:`, pp-specs LINK.md): AddNodeRelay. */
  kNodeLink,
  /** A new node's claim code (`pp-node-claim-v1:`, pp-specs CLAIM.md): the claim (NodeClaim.h), then AddNodeRelay. */
  kNodeClaim,
};

/** The kind of `text`, found anywhere in it (a chat line may wrap it in words); both prefixes: the first one. */
RelayAddKind RelayAddKindOf(const std::string& text);

/**
 * One node relay as the messaging facade lists it (NodeRelays(); RelayInvitesIssued() for ours) as the page's facts:
 * its reach from its last poll (none yet: unknown), whose it is and who is invited, by the name this device shows
 * (`name_of`: empty when it has none; then an Account ID shows short).
 */
NodeRelayFacts NodeRelayFactsFor(const NodeRelayStatus& status, const std::vector<IssuedInvite>& issued,
                                 const std::function<std::string(const std::string& account_id)>& name_of);

/**
 * What a refused node relay change says (add, remove, delivery, revoke): MyRelaysFailureText's words for the codes, the
 * engine's few plain messages in words too, and anything else (a node that did not answer a revoke, a file not
 * written) as one general line: never a raw code or an engine's message.
 */
std::string NodeRelayFailureText(const Error& error);

/** "2027-03-01" of a Unix ms time (UTC: the day an invite or registration ends). */
std::string NodeRelayDay(int64_t unix_ms);

} // namespace pp::dude::present
