// Paying a node relay (first-loop FL003, FL011, FL012): the owner's price as typed and read, the offer it signs, the
// relay's refusal in words, and a friend's quote and status as the page shows them.
#include "present/settings/RelayPayment.h"

#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace {

using namespace pp::dude::present;

constexpr int64_t kMarch1st2027 = 1803859200000; // 2027-03-01T00:00:00Z
constexpr int64_t kDay = 24LL * 60 * 60 * 1000;

void LoadLocales() {
#ifdef PP_BROWSER_ASSETS_DIR
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
#endif
  LocalizationService::Instance().SetPreferredLanguage("en");
}

RelayOffer Priced(const uint64_t price) {
  RelayOffer offer;
  offer.who = RelayOfferWho::Friends;
  offer.retention_days = 30;
  offer.max_records = 5000;
  offer.max_bytes = 1 << 20;
  offer.price_minor = price;
  offer.ext = WithRelayPayTo({}, RelayPayTo{.network_id = "pp-devnet", .account = 4242}).value();
  return offer;
}

/** A pending quote for one month of `offer`, matching it, nothing paid. */
NodeRelayPayment Pending(const RelayOffer& offer) {
  NodeRelayPayment payment;
  payment.offer = offer;
  payment.matches = true;
  payment.quote = RelayPayQuote{.state = RelayPayState::kPending,
                                .network = "pp-devnet",
                                .pay_to = 4242,
                                .amount = offer.price_minor,
                                .periods = 1,
                                .reference = "ref",
                                .expires_at = kMarch1st2027};
  payment.request_text = "pp-pay-v1:request";
  return payment;
}

} // namespace

TEST(RelayPaymentTest, AnAccountNumberLosesAWalletsGroupingAndIsDigitsOnly) {
  LoadLocales();
  EXPECT_EQ(ReadLedgerAccountNumber("12 345,678").value(), 12345678u);
  EXPECT_EQ(ReadLedgerAccountNumber("\t42 ").value(), 42u);
  EXPECT_EQ(ReadLedgerAccountNumber("18446744073709551615").value(), UINT64_MAX);
  EXPECT_FALSE(ReadLedgerAccountNumber("18446744073709551616")); // above u64
  EXPECT_FALSE(ReadLedgerAccountNumber("account 42"));
  EXPECT_FALSE(ReadLedgerAccountNumber("4.2"));
  EXPECT_FALSE(ReadLedgerAccountNumber(""));
}

TEST(RelayPaymentTest, AnEmptyOrZeroPriceIsFreeAndNeedsNowhereToPay) {
  LoadLocales();
  for (const char* price : {"", "0", "  "}) {
    auto terms = ReadRelayOfferDraft({.price = price, .network = "", .account = ""});
    ASSERT_TRUE(terms) << price;
    EXPECT_EQ(terms->price, 0u);
    EXPECT_FALSE(terms->pay_to);
  }
  EXPECT_EQ(RelayOfferReviewText({}), "Friends use your relay for free.");
}

TEST(RelayPaymentTest, APriceNeedsTheNetworkAndTheAccountNumberAndIsShownBack) {
  LoadLocales();
  EXPECT_EQ(ReadRelayOfferDraft({.price = "five"}).error().message, "Type the price as a whole number of Credits.");
  EXPECT_EQ(ReadRelayOfferDraft({.price = "5", .account = "42"}).error().message,
            "Type the ledger network ID your wallet shows.");
  EXPECT_EQ(ReadRelayOfferDraft({.price = "5", .network = "pp-devnet", .account = "4x"}).error().message,
            "Type the ledger account number: digits only.");
  // Above what a year of it can be paid in.
  EXPECT_FALSE(ReadRelayOfferDraft(
      {.price = std::to_string(kMaxRelayOfferPriceMinor + 1), .network = "pp-devnet", .account = "42"}));

  auto terms = ReadRelayOfferDraft({.price = " 500 ", .network = " pp-devnet ", .account = "1,234"});
  ASSERT_TRUE(terms);
  EXPECT_EQ(terms->price, 500u);
  ASSERT_TRUE(terms->pay_to);
  EXPECT_EQ(terms->pay_to->network_id, "pp-devnet");
  EXPECT_EQ(terms->pay_to->account, 1234u);
  EXPECT_EQ(RelayOfferReviewText(*terms),
            "Friends pay 500 Credits a month to ledger account number 1234 on network "
            "pp-devnet. Check these against your wallet before you sign.");
}

TEST(RelayPaymentTest, TheOfferKeepsTheHeldLimitsElseTheNodesDefaults) {
  const RelayOfferTerms terms{.price = 500, .pay_to = RelayPayTo{.network_id = "pp-devnet", .account = 1}};
  const RelayOffer kept = RelayOfferFor(terms, Priced(9));
  EXPECT_EQ(kept.who, RelayOfferWho::Friends);
  EXPECT_EQ(kept.period, RelayOfferPeriod::Month);
  EXPECT_EQ(kept.retention_days, 30u);
  EXPECT_EQ(kept.max_records, 5000u);
  EXPECT_EQ(kept.max_bytes, 1u << 20);
  EXPECT_EQ(kept.price_minor, 500u);
  EXPECT_TRUE(kept.ext.empty()); // the hub sets pay_to and signs

  const RelayOffer first = RelayOfferFor(terms, std::nullopt);
  EXPECT_EQ(first.retention_days, kDefaultOfferRetentionDays);
  EXPECT_EQ(first.max_records, kDefaultOfferMaxRecords);
  EXPECT_EQ(first.max_bytes, kDefaultOfferMaxBytes);
}

TEST(RelayPaymentTest, TheFieldsStartFromTheFriendsOffer) {
  LoadLocales();
  RelayOffer anyone = Priced(7);
  anyone.who = RelayOfferWho::Anyone;
  EXPECT_FALSE(FriendsOffer({anyone}));
  EXPECT_EQ(FriendsOffer({anyone, Priced(500)})->price_minor, 500u);

  const RelayOfferDraft draft = RelayOfferDraftOf(Priced(500));
  EXPECT_EQ(draft.price, "500");
  EXPECT_EQ(draft.network, "pp-devnet");
  EXPECT_EQ(draft.account, "4242");
  EXPECT_EQ(RelayOfferDraftOf(std::nullopt).price, "");
  EXPECT_EQ(RelayOfferPriceText(Priced(500)), "500 Credits a month");
  EXPECT_EQ(RelayOfferPriceText(std::nullopt), "Free for friends");
}

TEST(RelayPaymentTest, ARefusedOfferIsWordedAndAnUnknownNetworkPointsAtTheNetworkId) {
  LoadLocales();
  EXPECT_EQ(RelayOfferRefusalText(RelayOfferSetOutcome::kTaken), "");
  EXPECT_NE(RelayOfferRefusalText(RelayOfferSetOutcome::kPaymentUnavailable).find("network ID is probably wrong"),
            std::string::npos);
  EXPECT_FALSE(RelayOfferRefusalText(RelayOfferSetOutcome::kRefused).empty());
}

TEST(RelayPaymentTest, APendingQuoteAsksForTheAmountWithTheRequestToCopy) {
  LoadLocales();
  const RelayPayView view = RelayPayViewFor(Pending(Priced(500)), kMarch1st2027 - kDay);
  EXPECT_EQ(view.price, "500 Credits a month");
  EXPECT_EQ(view.state, "Pay 500 Credits for 1 month.");
  EXPECT_EQ(view.request_text, "pp-pay-v1:request");
  EXPECT_EQ(view.pay_before, "Pay before 2027-03-01");
}

TEST(RelayPaymentTest, APaymentSeenAdmitsAndIsNotAskedAgain) {
  LoadLocales();
  NodeRelayPayment seen = Pending(Priced(500));
  seen.quote.seen = 500;
  seen.quote.admitted_until = kMarch1st2027;
  seen.request_text.clear(); // the hub makes none once it is all seen
  const RelayPayView admitted = RelayPayViewFor(seen, kMarch1st2027 - kDay);
  EXPECT_EQ(admitted.state, "Payment seen, waiting to settle. You can use the relay until 2027-03-01.");
  EXPECT_EQ(admitted.request_text, "");

  seen.quote.admitted_until = 0;
  EXPECT_EQ(RelayPayViewFor(seen, kMarch1st2027 - kDay).state, "Paid, waiting to settle.");
}

TEST(RelayPaymentTest, APartPaymentAsksForTheRest) {
  LoadLocales();
  NodeRelayPayment part = Pending(Priced(500));
  part.quote.received = 200;
  const RelayPayView view = RelayPayViewFor(part, kMarch1st2027 - kDay);
  EXPECT_EQ(view.state, "200 Credits of 500 Credits paid. Pay the rest with the request below.");
  EXPECT_EQ(view.request_text, "pp-pay-v1:request");
}

TEST(RelayPaymentTest, CreditedShowsThePaidTimeAndAnOldQuoteIsNeverOfferedForPayment) {
  LoadLocales();
  NodeRelayPayment credited = Pending(Priced(500));
  credited.quote.state = RelayPayState::kCredited;
  credited.quote.paid_until = kMarch1st2027;
  credited.request_text.clear();
  EXPECT_EQ(RelayPayViewFor(credited, kMarch1st2027 - kDay).state, "Paid until 2027-03-01.");

  NodeRelayPayment old = Pending(Priced(500));
  old.matches = false;
  const RelayPayView view = RelayPayViewFor(old, kMarch1st2027 - kDay);
  EXPECT_EQ(view.request_text, "");
  EXPECT_NE(view.state.find("price has changed"), std::string::npos);
}

TEST(RelayPaymentTest, ARefusalIsWordedWithNoRequest) {
  LoadLocales();
  NodeRelayPayment refused;
  refused.outcome = RelayPayQuoteOutcome::kInviteRequired;
  refused.request_text = "pp-pay-v1:never";
  const RelayPayView view = RelayPayViewFor(refused, kMarch1st2027);
  EXPECT_EQ(view.state, "This relay needs an invite before you can pay for it.");
  EXPECT_EQ(view.request_text, "");
}

TEST(RelayPaymentTest, TheStatusAnswersUnlessANewQuoteIsNeeded) {
  const int64_t now = kMarch1st2027 - kDay;
  NodeRelayPayment free;
  free.quote.state = RelayPayState::kFree;
  EXPECT_TRUE(RelayPayStatusSuffices(free, now));

  NodeRelayPayment none;
  none.offer = Priced(500);
  EXPECT_FALSE(RelayPayStatusSuffices(none, now)); // no quote yet: ask for one

  EXPECT_TRUE(RelayPayStatusSuffices(Pending(Priced(500)), now)); // keeps its reference

  NodeRelayPayment old = Pending(Priced(500));
  old.matches = false;
  EXPECT_FALSE(RelayPayStatusSuffices(old, now)); // made under an earlier price

  NodeRelayPayment credited = Pending(Priced(500));
  credited.quote.state = RelayPayState::kCredited;
  credited.quote.paid_until = kMarch1st2027;
  EXPECT_TRUE(RelayPayStatusSuffices(credited, now));
  EXPECT_FALSE(RelayPayStatusSuffices(credited, kMarch1st2027 + kDay)); // paid time over

  NodeRelayPayment expired = Pending(Priced(500));
  expired.quote.state = RelayPayState::kExpired;
  EXPECT_FALSE(RelayPayStatusSuffices(expired, now));
  expired.quote.seen = 500; // a late payment on it still counts: shown
  EXPECT_TRUE(RelayPayStatusSuffices(expired, now));
}
