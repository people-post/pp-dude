#include "present/settings/RelayPayment.h"

#include "present/settings/NodeRelays.h"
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
  return Tr("settings.relay_pay.credits", {{"amount", std::to_string(amount)}});
}

} // namespace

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

Roe<RelayOfferTerms> ReadRelayOfferDraft(const RelayOfferDraft& draft) {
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
  const std::string network = Trimmed(draft.network);
  const bool control =
      std::any_of(network.begin(), network.end(), [](const unsigned char c) { return c < 0x20 || c == 0x7f; });
  if (network.empty() || network.size() > 256 || control) {
    return Error(Tr("settings.relay_offer.error.network"));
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

RelayOfferDraft RelayOfferDraftOf(const std::optional<RelayOffer>& offer) {
  RelayOfferDraft draft;
  if (!offer || !RelayOfferIsPriced(*offer)) {
    return draft;
  }
  draft.price = std::to_string(offer->price_minor);
  if (const auto pay_to = RelayOfferPayTo(*offer)) {
    draft.network = pay_to->network_id;
    draft.account = std::to_string(pay_to->account);
  }
  return draft;
}

RelayOffer RelayOfferFor(const RelayOfferTerms& terms, const std::optional<RelayOffer>& held) {
  RelayOffer offer;
  offer.who = RelayOfferWho::Friends;
  if (held) {
    offer.retention_days = held->retention_days;
    offer.max_records = held->max_records;
    offer.max_bytes = held->max_bytes;
  } else {
    offer.retention_days = kDefaultOfferRetentionDays;
    offer.max_records = kDefaultOfferMaxRecords;
    offer.max_bytes = kDefaultOfferMaxBytes;
  }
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

std::string RelayOfferPriceText(const std::optional<RelayOffer>& offer) {
  if (!offer || !RelayOfferIsPriced(*offer)) {
    return Tr("settings.relay_pay.free");
  }
  return Tr("settings.relay_pay.per_month", {{"price", Credits(offer->price_minor)}});
}

std::string RelayOfferRefusalText(const RelayOfferSetOutcome outcome) {
  switch (outcome) {
    case RelayOfferSetOutcome::kTaken:
      return {};
    case RelayOfferSetOutcome::kPaymentUnavailable:
      // The relay cannot read that ledger network: almost always a network id typed wrong.
      return Tr("settings.relay_offer.refused.network");
    case RelayOfferSetOutcome::kRefused:
      break;
  }
  return Tr("settings.relay_offer.refused.other");
}

RelayPayView RelayPayViewFor(const NodeRelayPayment& payment, const int64_t now_ms) {
  RelayPayView view;
  view.price = RelayOfferPriceText(payment.offer);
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
    // A quote under an earlier offer: shown, never offered for payment.
    view.state = Tr("settings.relay_pay.state.old_price");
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
  if (error.message == NodeRelayPayments::kQuoteMismatch) {
    return Tr("settings.relay_pay.error.mismatch");
  }
  return NodeRelayFailureText(error);
}

} // namespace pp::dude::present
