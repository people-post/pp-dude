#pragma once

#include "present/settings/NodeRelays.h"
#include "present/settings/RelayPayment.h"
#include "view/nodes/NodeViews.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The node screens' words and rules (pp-dude projects/node-screens, ND008): facts in, the view's types out. Pure: no
 * engine call, no clock (the time is given), so each is tested alone. The controllers (NodesController) read the facts
 * on a worker and hand what these make to the view.
 */

/** What Nodes reads in one go: the node relays, the invites waiting for the person, and this device's part. */
struct NodesFacts {
  std::vector<NodeRelayFacts> relays;
  std::vector<PendingRelayInviteFacts> pending;
  /** The main device: only it changes the list (adds, removes, invites, prices, answers). */
  bool editable = false;
  /** The account's node keys have no backup (no recovery phrase, own-node-screens ON008). */
  bool key_without_backup = false;
};

/** The last payment status read for each friend's node, by relay key: the rows and the badge read it, never ask. */
using LastPayByNode = std::map<std::string, NodeRelayPayment>;

/**
 * Something is left to pay on a friend's node at `now_ms`: a payment request is open, or the node asks a price and the
 * paid time (and any admission on a payment seen) is over.
 */
bool NodePaymentDue(const NodeRelayPayment& payment, int64_t now_ms);

/** How the page names a node: "Your node" (with its short id when there are several of ours), "Ann's node". */
std::string NodeTitleFor(const NodeRelayFacts& facts, size_t ours_count);

/** One node as a row of Nodes and the head of its page; `last_pay`: a friend's node's last status read, if any. */
view::NodeRow NodeRowFor(const NodeRelayFacts& facts, size_t ours_count, const NodeRelayPayment* last_pay,
                         int64_t now_ms);

/** An invite waiting for the person, as a row of Nodes I use: the owner's node, with Answer. */
view::NodeRow InvitedNodeRowFor(const PendingRelayInviteFacts& invite);

/**
 * The Nodes list: ours, then the friends' we use and those we are invited to (Answer first); room to add on the main
 * device; the badge counts the invites to answer and the payments due.
 */
view::NodesShown NodesShownFor(const NodesFacts& facts, const LastPayByNode& last_pay, int64_t now_ms);

/** What a node keeps and asks for (`answer`: what it says of itself; `offer`: the owner's to friends). */
view::NodeTerms NodeTermsFor(const RelayOffersAnswer& answer, const std::optional<RelayOffer>& offer, int64_t now_ms);

/** Someone we invited to a node of ours. Remove access ends their invites to all our nodes (one call, by account). */
view::NodePerson InviteePersonFor(const NodeRelayInviteeFacts& invitee, bool editable);

/** The owner of a friend's node, on its page. */
view::NodePerson OwnerPersonFor(const std::string& account_id, const std::string& name);

/**
 * The Pay page for `payment` on the node the page calls `node_title`: what is left to pay, to which account on which
 * network, before when, the request text, where it stands. `can_open_wallet`: this device can hand a payment link to a
 * wallet (ND006).
 */
view::PayRequestView PayRequestFor(const NodeRelayPayment& payment, const std::string& node_title, int64_t now_ms,
                                   bool can_open_wallet);

/** The Pay page when the node could not be asked: why, in words, and nothing to pay. */
view::PayRequestView PayRequestRefused(const Error& error);

/**
 * What our node says of itself to its owner (ND003), read when its page opens: its status and who it holds. Each part
 * is absent until read; `error` is why the status could not be read, `members_error` why its members could not.
 */
struct NodeOwnerFacts {
  std::optional<RelayOwnerStatus> status;
  std::optional<Error> error;
  /** Every registration the node holds (RelayOwnerMember: standing, until when, payment), the owner's included. */
  std::optional<std::vector<RelayOwnerMember>> members;
  std::optional<Error> members_error;
  /** A member's name as this device shows it, by Account ID; absent: their Account ID short. */
  std::map<std::string, std::string> names;
};

/**
 * Our node's Status block: version and whether an update is due, how long it has been up, how it is reached and why
 * not, when it stops, what it holds, its storage, each in its tone (what needs the owner stands out), and why its
 * members could not be read. One line, "update your node" or why not, when it could not be read.
 */
std::vector<view::NodeStatusLine> NodeStatusLines(const NodeOwnerFacts& owner);

/** What a node page needs beyond the list. */
struct NodePageFacts {
  /** A friend's node's last payment status. */
  const NodeRelayPayment* last_pay = nullptr;
  /** What the node says of itself, once read (the page reads it when it opens). */
  const RelayOffersAnswer* offers = nullptr;
  /** The engine gives our node's link (Share node link); a build without it hides Share. */
  bool can_share_link = false;
  /** Our node's status and members, once read (ND003). */
  const NodeOwnerFacts* owner = nullptr;
};

/**
 * The page of node `key` (ours, a friend's, or one we are invited to); none when the list has it no more (removed,
 * declined, ended on another device).
 */
std::optional<view::NodePageShown> NodePageFor(const NodesFacts& facts, const std::string& key,
                                               const NodePageFacts& page, int64_t now_ms);

} // namespace pp::dude::present
