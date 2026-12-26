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
  EXPECT_EQ(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kTaken}), "");
  EXPECT_NE(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kPaymentUnavailable})
                .find("network ID is probably wrong"),
            std::string::npos)
      << "a relay from before the reasons";
  EXPECT_NE(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kPaymentUnavailable,
                                   .payment_reason = RelayPaymentUnavailableReason::kNoNetwork})
                .find("network ID is probably wrong"),
            std::string::npos);
  EXPECT_EQ(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kPaymentUnavailable,
                                   .payment_reason = RelayPaymentUnavailableReason::kNoAccount}),
            "The ledger has no account with that number on this network. Check it against your wallet.");
  EXPECT_EQ(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kPaymentUnavailable,
                                   .payment_reason = RelayPaymentUnavailableReason::kLedgerUnreachable}),
            "Your relay couldn't reach the ledger to check the account. Try again in a while.");
  EXPECT_FALSE(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kRefused}).empty());
  EXPECT_NE(RelayOfferRefusalText({.outcome = RelayOfferSetOutcome::kRefused, .limits = RelayLimits{}})
                .find("keeps less than this offer promised"),
            std::string::npos);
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
  EXPECT_EQ(admitted.state,
            "The node says it has seen your payment, and lets you in until 2027-03-01 while it settles.");
  EXPECT_EQ(admitted.request_text, "");

  seen.quote.admitted_until = 0;
  EXPECT_EQ(RelayPayViewFor(seen, kMarch1st2027 - kDay).state,
            "The node says your payment is in and waiting to settle.");
}

TEST(RelayPaymentTest, APartPaymentAsksForTheRest) {
  LoadLocales();
  NodeRelayPayment part = Pending(Priced(500));
  part.quote.received = 200;
  const RelayPayView view = RelayPayViewFor(part, kMarch1st2027 - kDay);
  EXPECT_EQ(view.state, "The node says 200 Credits of 500 Credits is paid. Pay the rest with the request below.");
  EXPECT_EQ(view.request_text, "pp-pay-v1:request");
}

TEST(RelayPaymentTest, CreditedShowsThePaidTimeAndAnOldQuoteIsNeverOfferedForPayment) {
  LoadLocales();
  NodeRelayPayment credited = Pending(Priced(500));
  credited.quote.state = RelayPayState::kCredited;
  credited.quote.paid_until = kMarch1st2027;
  credited.request_text.clear();
  EXPECT_EQ(RelayPayViewFor(credited, kMarch1st2027 - kDay).state, "The node says you're paid until 2027-03-01.");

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

// A node serving its owner's older terms than ones this device saw (RelayOffersAnswer::older_than_seen): neither a
// price nor free, nothing to pay, and no quote is asked for.
TEST(RelayPaymentTest, OlderTermsThanOnesSeenAreNeitherAPriceNorFreeAndAskNothing) {
  LoadLocales();
  const int64_t now = kMarch1st2027 - kDay;
  NodeRelayPayment older;
  older.offer_not_current = true;
  RelayPayView view = RelayPayViewFor(older, now);
  EXPECT_EQ(view.price, "Not the owner's present terms");
  EXPECT_NE(view.state.find("older terms"), std::string::npos) << view.state;
  EXPECT_EQ(view.request_text, "");
  EXPECT_TRUE(RelayPayStatusSuffices(older, now)) << "no quote is given on them";

  NodeRelayPayment quoted = Pending(Priced(500)); // a quote kept from before, under terms no longer shown
  quoted.offer.reset();
  quoted.matches = false;
  quoted.offer_not_current = true;
  view = RelayPayViewFor(quoted, now);
  EXPECT_NE(view.state.find("older terms"), std::string::npos) << view.state;
  EXPECT_EQ(view.request_text, "");

  NodeRelayPayment free_before = older; // the owner's older offer was free: the node answers free
  free_before.quote.state = RelayPayState::kFree;
  EXPECT_NE(RelayPayViewFor(free_before, now).state.find("older terms"), std::string::npos);

  NodeRelayPayment ended = older; // a paid time over: checking again would give no quote either
  ended.quote = RelayPayQuote{.state = RelayPayState::kCredited, .paid_until = now - kDay};
  EXPECT_NE(RelayPayViewFor(ended, now).state.find("older terms"), std::string::npos);

  NodeRelayPayment paid = older; // paid time still counts
  paid.quote = RelayPayQuote{.state = RelayPayState::kCredited, .paid_until = kMarch1st2027};
  EXPECT_NE(RelayPayViewFor(paid, now).state.find("2027-03-01"), std::string::npos);

  NodeRelayPayment free; // none, and not older terms: free
  EXPECT_EQ(RelayPayViewFor(free, now).price, "Free for friends");

  EXPECT_NE(RelayPaymentFailureText(pp::Error(NodeRelayPayments::kOfferNotCurrent)).find("older terms"),
            std::string::npos);
  EXPECT_NE(RelayPaymentFailureText(pp::Error(NodeRelayPayments::kQuoteMismatch)).find("doesn't match"),
            std::string::npos);
}

// NODE_RELAY_RECORDS.md § What the relay says of itself: the networks it reads bound the price form (none said: a
// relay from before them, typed freely; said and empty: free only).
TEST(RelayPaymentTest, TheNetworksTheRelayReadsFillAndBoundTheNetworkField) {
  LoadLocales();
  EXPECT_FALSE(ReadableNetworksOf({}));
  EXPECT_EQ(ReadableNetworksOf({.limits = RelayLimits{}}), std::vector<std::string>{}) << "said: reads none";
  EXPECT_EQ(ReadableNetworksOf({.payment_networks = {"a"}}), std::vector<std::string>{"a"});

  EXPECT_EQ(RelayOfferNetworksText(std::nullopt), "");
  EXPECT_EQ(RelayOfferNetworksText(std::vector<std::string>{"pp-testnet"}), "Your relay takes payments on pp-testnet.");
  EXPECT_EQ(RelayOfferNetworksText(std::vector<std::string>{"a", "b"}),
            "Your relay takes payments on these networks: a, b.");
  EXPECT_FALSE(RelayOfferNetworksText(std::vector<std::string>{}).empty());

  EXPECT_EQ(RelayOfferDraftOf(std::nullopt, std::vector<std::string>{"pp-testnet"}).network, "pp-testnet");
  EXPECT_EQ(RelayOfferDraftOf(std::nullopt, std::vector<std::string>{"a", "b"}).network, "") << "a choice to make";
  EXPECT_EQ(RelayOfferDraftOf(Priced(5), std::vector<std::string>{"pp-testnet"}).network, "pp-devnet")
      << "the offer's own network stays (the relay refuses it at Sign if it reads it no more)";

  const RelayOfferDraft priced{.price = "5", .network = "pp-devnet", .account = "42"};
  EXPECT_TRUE(ReadRelayOfferDraft(priced, std::vector<std::string>{"pp-testnet", "pp-devnet"}));
  EXPECT_EQ(ReadRelayOfferDraft(priced, std::vector<std::string>{"pp-testnet"}).error().message,
            "Type one of the networks your relay takes payments on: pp-testnet.");
  EXPECT_FALSE(ReadRelayOfferDraft(priced, std::vector<std::string>{})) << "a price where no network is read";
  EXPECT_TRUE(ReadRelayOfferDraft({.price = "0"}, std::vector<std::string>{})) << "free needs no network";
}

TEST(RelayPaymentTest, TheOfferKeepsWithinTheRelaysOwnLimits) {
  const RelayOfferTerms terms{.price = 0};
  const RelayMailboxLimits relay{.retention_days = 14, .max_records = 8000, .max_bytes = 1 << 19};
  const RelayOffer held = RelayOfferFor(terms, Priced(9), relay);
  EXPECT_EQ(held.retention_days, 14u) << "30 lowered";
  EXPECT_EQ(held.max_records, 5000u);
  EXPECT_EQ(held.max_bytes, 1u << 19) << "1 MiB lowered";

  const RelayOffer first = RelayOfferFor(terms, std::nullopt, relay);
  EXPECT_EQ(first.retention_days, 14u) << "no offer held: the relay's own";
  EXPECT_EQ(first.max_records, 8000u);
}

// What a relay keeps, in lines: a friend sees the offer's mailbox lowered to the relay's own, the store while it is on,
// the grace period and the end notice.
TEST(RelayPaymentTest, TheRelaysTermsAreLinesAndAFriendSeesTheLowerOfOfferAndRelay) {
  LoadLocales();
  EXPECT_EQ(RelayTermsViewFor({}, std::nullopt, kMarch1st2027).mailbox, "") << "nothing said";

  RelayOffersAnswer answer{
      .limits = RelayLimits{
          .grace_s = 30 * 86400,
          .mailbox = {.retention_days = 3, .max_records = 1000, .max_bytes = 16 * 1024 * 1024},
          .store = RelayStoreLimits{.quota_bytes = 256ULL * 1024 * 1024, .max_blob_bytes = 64ULL * 1024 * 1024}}};
  answer.end = RelayEndNotice{.ends_at = kMarch1st2027 + 10 * kDay};
  const RelayTermsView friend_view = RelayTermsViewFor(answer, Priced(5), kMarch1st2027);
  EXPECT_EQ(friend_view.mailbox, "The node says it keeps messages for 3 days: up to 1000 messages, 1.0 MB.")
      << "the offer's 30 days lowered to the relay's 3; its 5000 records to 1000";
  EXPECT_EQ(friend_view.store, "The node says each person gets 256 MB of storage, with files up to 64 MB.");
  EXPECT_EQ(friend_view.grace, "The node says that if you stop using it, you have 30 days to take your things out.");
  EXPECT_EQ(friend_view.end, "This node stops on 2027-03-11.");

  EXPECT_EQ(RelayTermsViewFor(answer, std::nullopt, kMarch1st2027 + 11 * kDay).end, "This node has stopped.");
  answer.end->ends_at = 0;
  EXPECT_EQ(RelayTermsViewFor(answer, std::nullopt, kMarch1st2027).end, "") << "a notice withdrawn";
  answer.limits->store.reset();
  answer.limits->grace_s = 0;
  const RelayTermsView own = RelayTermsViewFor(answer, std::nullopt, kMarch1st2027);
  EXPECT_EQ(own.mailbox, "The node says it keeps messages for 3 days: up to 1000 messages, 16 MB.");
  EXPECT_EQ(own.store, "") << "the store off";
  EXPECT_EQ(own.grace, "");
}
