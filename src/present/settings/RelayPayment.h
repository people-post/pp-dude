#pragma once

#include "messaging/hub/ConversationsFacade.h" // NodeRelayPayment, RelayOffer, RelayOfferSetOutcome
#include "common/Error.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Paying a node relay (pp-specs contracts/relay/PAYMENT.md; first-loop FL003, FL011, FL012), the words and the checks
 * the screens need, apart from the screens: the owner's price for friends as typed, read and shown back before it is
 * signed; the relay's answer to the offer in words; a friend's quote and its status as the page shows them. Amounts are
 * whole Credits (`pp_credit`'s minor unit, 1 to 1 with the ledger token's smallest unit: NS009), as the call prices are.
 */

/** The owner's price for friends as typed in its three fields. */
struct RelayOfferDraft {
  /** Credits a month; empty or 0: free. */
  std::string price;
  /** The ledger's network id, exactly as the wallet shows it. */
  std::string network;
  /** The ledger account number friends pay to (the wallet's "account <number>"). */
  std::string account;
};

/** The draft, read: what the offer carries. `pay_to` only for a price above 0. */
struct RelayOfferTerms {
  uint64_t price = 0;
  std::optional<RelayPayTo> pay_to;
};

/** NR007's mailbox defaults, the limits an owner's first offer states (no offer to keep them from yet). */
inline constexpr uint32_t kDefaultOfferRetentionDays = 7;
inline constexpr uint64_t kDefaultOfferMaxRecords = 1000;
inline constexpr uint64_t kDefaultOfferMaxBytes = 16ULL * 1024 * 1024;

/** A ledger account number as typed: spaces, tabs and commas go (a wallet groups digits); then digits only, a u64. */
Roe<uint64_t> ReadLedgerAccountNumber(const std::string& text);

/**
 * The three fields read: the price whole Credits (0 or empty: free, and the other two are not needed), at most what a
 * year of it can be paid in (kMaxRelayOfferPriceMinor); for a price, the network id (trimmed, no control character)
 * and the account number. An error worded for the field that is wrong.
 */
Roe<RelayOfferTerms> ReadRelayOfferDraft(const RelayOfferDraft& draft);

/** The offer to friends among the relay's offers (one per `who`); none: free. */
std::optional<RelayOffer> FriendsOffer(const std::vector<RelayOffer>& offers);

/** The fields as an offer fills them (its price and pay_to; empty for none). */
RelayOfferDraft RelayOfferDraftOf(const std::optional<RelayOffer>& offer);

/**
 * The offer's terms for `terms`: to friends, monthly, the held friends offer's limits kept (none: the NR007 defaults:
 * a new node serves no offer). The hub sets provider, relay id, issued_at and the pay_to entry, and signs.
 */
RelayOffer RelayOfferFor(const RelayOfferTerms& terms, const std::optional<RelayOffer>& held);

/** What the person is asked to check before it is signed: "Friends pay 500 Credits a month to …" or free. */
std::string RelayOfferReviewText(const RelayOfferTerms& terms);

/** The friends price an offer states: "Free for friends", "500 Credits a month". None: free too. */
std::string RelayOfferPriceText(const std::optional<RelayOffer>& offer);

/** The relay's answer to the owner's offer in words; empty when it was taken. */
std::string RelayOfferRefusalText(RelayOfferSetOutcome outcome);

/** What a friend's "What to pay" shows. */
struct RelayPayView {
  /** "500 Credits a month", "Free for friends". */
  std::string price;
  /** Where things stand: paid until, payment seen, what to pay, or why there is no quote. */
  std::string state;
  /** The payment request for the wallet (`pp-pay-v1:`), with Copy: empty when nothing is to be paid. */
  std::string request_text;
  /** "Pay before 2027-01-03": the quote's end, with a request only. */
  std::string pay_before;
};

/** `payment` (a quote or the status, checked by the hub) as shown at `now_ms`. */
RelayPayView RelayPayViewFor(const NodeRelayPayment& payment, int64_t now_ms);

/**
 * The status answers alone (no new quote is asked for): the relay is free, paid up, or a quote of the current offer is
 * still pending. Otherwise (none yet, ended, made under an earlier offer, paid time over) a quote is asked for.
 */
bool RelayPayStatusSuffices(const NodeRelayPayment& status, int64_t now_ms);

/** What a refused quote, status or offer call says (an unreachable relay, a quote that does not match): never a code. */
std::string RelayPaymentFailureText(const Error& error);

} // namespace pp::dude::present
