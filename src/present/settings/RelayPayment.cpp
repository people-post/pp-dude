#include "present/settings/RelayPayment.h"

#include "present/settings/NodeRelays.h"
#include "delivery/types/NodeRelayPayment.h"      // kRelayQuoteMismatch, kRelayOfferNotCurrent
#include "present/settings/StorageManagerModel.h" // FormatByteSize
#include "i18n/LocalizationService.h"

#include <algorithm>
#include <limits>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

std::string Trimmed(const std::string& text) {
  const size_t begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return {};
  }
  return text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

/** Digits only, at most `max`; none for anything else (empty included). */
std::optional<uint64_t> Digits(const std::string& text, const uint64_t max) {
  if (text.empty()) {
    return std::nullopt;
  }
  uint64_t value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return std::nullopt;
    }
    const auto digit = static_cast<uint64_t>(c - '0');
    if (value > (max - digit) / 10) {
      return std::nullopt;
    }
    value = value * 10 + digit;
  }
  return value;
}

std::string Credits(const uint64_t amount) {
  return RelayCreditsText(amount);
}

/** Whole days for `seconds`, a part day counted as one. */
uint64_t Days(const uint64_t seconds) {
  constexpr uint64_t kDay = 24ULL * 60 * 60;
  return seconds / kDay + (seconds % kDay != 0 ? 1 : 0);
}

std::string Joined(const std::vector<std::string>& parts) {
  std::string out;
  for (const std::string& part : parts) {
    out += out.empty() ? part : ", " + part;
  }
  return out;
}

/** `offer`'s three limits, each lowered to `relay`'s where that is lower. */
RelayMailboxLimits Lowered(RelayMailboxLimits limits, const RelayMailboxLimits& relay) {
  limits.retention_days = std::min(limits.retention_days, relay.retention_days);
  limits.max_records = std::min(limits.max_records, relay.max_records);
  limits.max_bytes = std::min(limits.max_bytes, relay.max_bytes);
  return limits;
}

RelayMailboxLimits LimitsOf(const RelayOffer& offer) {
  return {.retention_days = offer.retention_days, .max_records = offer.max_records, .max_bytes = offer.max_bytes};
}

} // namespace

RelayReadableNetworks ReadableNetworksOf(const RelayOffersAnswer& answer) {
  if (!answer.limits && answer.payment_networks.empty()) {
    return std::nullopt;
  }
  return answer.payment_networks;
}

Roe<uint64_t> ReadLedgerAccountNumber(const std::string& text) {
  std::string digits;
  for (const char c : text) {
    if (c != ' ' && c != '\t' && c != ',') {
      digits.push_back(c);
    }
  }
  if (const auto number = Digits(digits, std::numeric_limits<uint64_t>::max())) {
    return *number;
  }
  return Error(Tr("settings.relay_offer.error.account"));
}

Roe<RelayOfferTerms> ReadRelayOfferDraft(const RelayOfferDraft& draft, const RelayReadableNetworks& readable) {
  const std::string price = Trimmed(draft.price);
  RelayOfferTerms terms;
  if (!price.empty()) {
    const auto read = Digits(price, kMaxRelayOfferPriceMinor);
    if (!read) {
      return Error(Tr("settings.relay_offer.error.price"));
    }
    terms.price = *read;
  }
  if (terms.price == 0) {
    return terms; // free: nowhere to pay
  }
  if (readable && readable->empty()) {
    return Error(Tr("settings.relay_offer.error.no_network")); // the relay would refuse any price (no_network)
  }
  const std::string network = Trimmed(draft.network);
  const bool control =
      std::any_of(network.begin(), network.end(), [](const unsigned char c) { return c < 0x20 || c == 0x7f; });
  if (network.empty() || network.size() > 256 || control) {
    return Error(Tr("settings.relay_offer.error.network"));
  }
  if (readable && std::find(readable->begin(), readable->end(), network) == readable->end()) {
    return Error(Tr("settings.relay_offer.error.network_listed", {{"networks", Joined(*readable)}}));
  }
  auto account = ReadLedgerAccountNumber(draft.account);
  if (!account) {
    return account.error();
  }
  terms.pay_to = RelayPayTo{.network_id = network, .account = *account};
  return terms;
}

std::optional<RelayOffer> FriendsOffer(const std::vector<RelayOffer>& offers) {
  const auto friends = std::find_if(offers.begin(), offers.end(),
                                    [](const RelayOffer& offer) { return offer.who == RelayOfferWho::Friends; });
  return friends == offers.end() ? std::nullopt : std::optional<RelayOffer>(*friends);
}

bool FriendsOfferNotCurrent(const RelayOffersAnswer& answer) {
  return std::find(answer.older_than_seen.begin(), answer.older_than_seen.end(), RelayOfferWho::Friends) !=
         answer.older_than_seen.end();
}

RelayOfferDraft RelayOfferDraftOf(const std::optional<RelayOffer>& offer, const RelayReadableNetworks& readable) {
  RelayOfferDraft draft;
  if (offer && RelayOfferIsPriced(*offer)) {
    draft.price = std::to_string(offer->price_minor);
    if (const auto pay_to = RelayOfferPayTo(*offer)) {
      draft.network = pay_to->network_id;
      draft.account = std::to_string(pay_to->account);
    }
  }
  if (draft.network.empty() && readable && readable->size() == 1) {
    draft.network = readable->front();
  }
  return draft;
}

std::string RelayOfferNetworksText(const RelayReadableNetworks& readable) {
  if (!readable) {
    return {};
  }
  if (readable->empty()) {
    return Tr("settings.relay_offer.networks.none");
  }
  if (readable->size() == 1) {
    return Tr("settings.relay_offer.networks.one", {{"network", readable->front()}});
  }
  return Tr("settings.relay_offer.networks.several", {{"networks", Joined(*readable)}});
}

RelayOffer RelayOfferFor(const RelayOfferTerms& terms, const std::optional<RelayOffer>& held,
                         const std::optional<RelayMailboxLimits>& relay) {
  RelayMailboxLimits limits = held    ? LimitsOf(*held)
                              : relay ? *relay
                                      : RelayMailboxLimits{.retention_days = kDefaultOfferRetentionDays,
                                                           .max_records = kDefaultOfferMaxRecords,
                                                           .max_bytes = kDefaultOfferMaxBytes};
  if (relay) {
    limits = Lowered(limits, *relay);
  }
  RelayOffer offer;
  offer.who = RelayOfferWho::Friends;
  offer.retention_days = limits.retention_days;
  offer.max_records = limits.max_records;
  offer.max_bytes = limits.max_bytes;
  offer.price_minor = terms.price;
  offer.period = RelayOfferPeriod::Month;
  return offer;
}

std::string RelayOfferReviewText(const RelayOfferTerms& terms) {
  if (terms.price == 0 || !terms.pay_to) {
    return Tr("settings.relay_offer.review.free");
  }
  return Tr("settings.relay_offer.review.priced", {{"price", Credits(terms.price)},
                                                   {"account", std::to_string(terms.pay_to->account)},
                                                   {"network", terms.pay_to->network_id}});
}

std::string RelayOfferPriceText(const std::optional<RelayOffer>& offer, const bool not_current) {
  if (!offer && not_current) {
    return Tr("nodes.terms.not_current");
  }
  if (!offer || !RelayOfferIsPriced(*offer)) {
    return Tr("settings.relay_pay.free");
  }
  return Tr("settings.relay_pay.per_month", {{"price", Credits(offer->price_minor)}});
}

std::string RelayOfferRefusalText(const RelayOfferSetResult& result) {
  switch (result.outcome) {
    case RelayOfferSetOutcome::kTaken:
      return {};
    case RelayOfferSetOutcome::kPaymentUnavailable:
      switch (result.payment_reason) {
        case RelayPaymentUnavailableReason::kNoAccount:
          return Tr("settings.relay_offer.refused.account");
        case RelayPaymentUnavailableReason::kLedgerUnreachable:
          return Tr("settings.relay_offer.refused.ledger");
        default:
          // The relay cannot read that ledger network (a relay from before the reasons says none): almost always a
          // network id typed wrong.
          return Tr("settings.relay_offer.refused.network");
      }
    case RelayOfferSetOutcome::kRefused:
      if (result.limits) {
        return Tr("settings.relay_offer.refused.limits");
      }
      break;
  }
  return Tr("settings.relay_offer.refused.other");
}

RelayTermsView RelayTermsViewFor(const RelayOffersAnswer& answer, const std::optional<RelayOffer>& offer,
                                 const int64_t now_ms) {
  RelayTermsView view;
  std::optional<RelayMailboxLimits> mailbox;
  if (offer) {
    mailbox = answer.limits ? Lowered(LimitsOf(*offer), answer.limits->mailbox) : LimitsOf(*offer);
  } else if (answer.limits) {
    mailbox = answer.limits->mailbox;
  }
  if (mailbox) {
    view.mailbox = Tr("settings.relay_terms.mailbox", {{"days", std::to_string(mailbox->retention_days)},
                                                       {"records", std::to_string(mailbox->max_records)},
                                                       {"size", FormatByteSize(mailbox->max_bytes)}});
  }
  if (answer.limits && answer.limits->store) {
    const RelayStoreLimits& store = *answer.limits->store;
    view.store = Tr("settings.relay_terms.store",
                    {{"quota", FormatByteSize(store.quota_bytes)}, {"size", FormatByteSize(store.max_blob_bytes)}});
  }
  if (answer.limits && answer.limits->grace_s > 0) {
    view.grace = Tr("settings.relay_terms.grace", {{"days", std::to_string(Days(answer.limits->grace_s))}});
  }
  if (answer.end && answer.end->ends_at > 0) {
    view.end = answer.end->ends_at > now_ms
                   ? Tr("settings.relay_terms.end", {{"date", NodeRelayDay(answer.end->ends_at)}})
                   : Tr("settings.relay_terms.ended");
  }
  return view;
}

RelayPayView RelayPayViewFor(const NodeRelayPayment& payment, const int64_t now_ms) {
  RelayPayView view;
  view.price = RelayOfferPriceText(payment.offer, payment.offer_not_current);
  switch (payment.outcome) {
    case RelayPayQuoteOutcome::kInviteRequired:
      view.state = Tr("settings.relay_pay.state.invite_required");
      return view;
    case RelayPayQuoteOutcome::kPaymentUnavailable:
      view.state = Tr("settings.relay_pay.state.unavailable");
      return view;
    case RelayPayQuoteOutcome::kBusy:
      view.state = Tr("settings.relay_pay.state.busy");
      return view;
    case RelayPayQuoteOutcome::kAnswered:
      break;
  }
  const RelayPayQuote& quote = payment.quote;
  const bool paid_now = quote.paid_until > now_ms;
  if (payment.offer_not_current && !paid_now && quote.admitted_until <= now_ms) {
    // Older terms than ones seen, and nothing paid or let in on them: whatever the node answers (free, ended, a quote),
    // there is nothing to pay now and no quote to ask for.
    view.state = Tr("settings.relay_pay.state.older_terms");
    return view;
  }
  switch (quote.state) {
    case RelayPayState::kFree:
      view.state = Tr("settings.relay_pay.state.free");
      return view;
    case RelayPayState::kNone:
      view.state = paid_now ? Tr("settings.relay_pay.state.paid_until", {{"date", NodeRelayDay(quote.paid_until)}})
                            : Tr("settings.relay_pay.state.none");
      return view;
    case RelayPayState::kCredited:
      view.state = paid_now ? Tr("settings.relay_pay.state.paid_until", {{"date", NodeRelayDay(quote.paid_until)}})
                            : Tr("settings.relay_pay.state.ended");
      return view;
    case RelayPayState::kPending:
    case RelayPayState::kExpired:
      break;
  }
  if (!payment.matches) {
    // A quote under an earlier offer, or the relay serves an older offer than one seen: shown, never offered for payment.
    view.state =
        Tr(payment.offer_not_current ? "settings.relay_pay.state.older_terms" : "settings.relay_pay.state.old_price");
    return view;
  }
  if (quote.admitted_until > now_ms) {
    // Admitted on a payment in a block that is not final yet (PAYMENT.md § Admitted before it is final).
    view.state = Tr("settings.relay_pay.state.seen", {{"date", NodeRelayDay(quote.admitted_until)}});
  } else if (quote.received + quote.seen >= quote.amount) {
    view.state = Tr("settings.relay_pay.state.settling");
  } else if (quote.state == RelayPayState::kExpired) {
    view.state = Tr("settings.relay_pay.state.expired");
    return view;
  } else if (quote.received + quote.seen > 0) {
    view.state = Tr("settings.relay_pay.state.part_paid",
                    {{"paid", Credits(quote.received + quote.seen)}, {"amount", Credits(quote.amount)}});
  } else {
    view.state = Tr(quote.periods == 1 ? "settings.relay_pay.state.to_pay.one" : "settings.relay_pay.state.to_pay",
                    {{"amount", Credits(quote.amount)}, {"periods", std::to_string(quote.periods)}});
  }
  view.request_text = payment.request_text;
  if (!view.request_text.empty()) {
    view.pay_before = Tr("settings.relay_pay.pay_before", {{"date", NodeRelayDay(quote.expires_at)}});
  }
  return view;
}

bool RelayPayStatusSuffices(const NodeRelayPayment& status, const int64_t now_ms) {
  if (status.outcome != RelayPayQuoteOutcome::kAnswered) {
    return true; // a refusal: a quote would be refused the same way
  }
  if (status.offer_not_current) {
    return true; // an older offer than one seen: no quote is given on it, the status is what there is
  }
  if (!status.offer || !RelayOfferIsPriced(*status.offer)) {
    return true;
  }
  const RelayPayQuote& quote = status.quote;
  switch (quote.state) {
    case RelayPayState::kFree:
      return true;
    case RelayPayState::kCredited:
    case RelayPayState::kNone:
      return quote.paid_until > now_ms;
    case RelayPayState::kPending:
      return status.matches && quote.expires_at > now_ms;
    case RelayPayState::kExpired:
      // A late payment seen on it still counts: shown, not replaced.
      return status.matches && (quote.seen > 0 || quote.admitted_until > now_ms);
  }
  return false;
}

std::string RelayPaymentFailureText(const Error& error) {
  if (error.message == kRelayQuoteMismatch) {
    return Tr("settings.relay_pay.error.mismatch");
  }
  if (error.message == kRelayOfferNotCurrent) {
    return Tr("settings.relay_pay.error.not_current");
  }
  return NodeRelayFailureText(error);
}

} // namespace pp::dude::present
