// The node screens' words and rules (projects/node-screens, ND008): the Nodes list and its badge, a node's row, its
// page by role, what a node keeps, the people on ours, and the Pay page, from facts alone.
#include "present/nodes/NodeFill.h"

#include "i18n/LocalizationService.h"
#include "core/error/AppError.h"
#include "present/RelayWords.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace {

using namespace pp::dude::present;
using pp::dude::view::NodeRole;
using pp::dude::view::StatusTone;

constexpr int64_t kMarch1st2027 = 1803859200000; // 2027-03-01T00:00:00Z
constexpr int64_t kDay = 24LL * 60 * 60 * 1000;

void LoadLocales() {
#ifdef PP_BROWSER_ASSETS_DIR
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
#endif
  LocalizationService::Instance().SetPreferredLanguage("en");
}

RelayId IdOf(const uint8_t fill) {
  return RelayId::FromRaw(std::vector<uint8_t>(pp::core::kRelayIdBytes, fill)).value();
}

RelayRegistrationRecord Registered() {
  return {.state = RelayRegistrationRecord::State::Registered, .expires_at = "2027-03-01T00:00:00.000Z"};
}

NodeRelayFacts Ours(const uint8_t fill) {
  return NodeRelayFacts{
      .relay_id = IdOf(fill),
      .ours = true,
      .registration = Registered(),
      .reach = NodeRelayFacts::Reach::Ok,
      .invitees = {{.account_id = "bobaccountid", .name = "Bob", .expires_at_ms = kMarch1st2027, .joined = true},
                   {.account_id = "carolaccountid", .expires_at_ms = kMarch1st2027}}};
}

NodeRelayFacts Anns(const uint8_t fill) {
  return NodeRelayFacts{.relay_id = IdOf(fill),
                        .owner_name = "Ann",
                        .owner_account_id = "account:ann",
                        .registration = Registered(),
                        .reach = NodeRelayFacts::Reach::Ok};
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

NodeRelayPayment PaidUntil(const RelayOffer& offer, const int64_t until) {
  NodeRelayPayment payment;
  payment.offer = offer;
  payment.matches = true;
  payment.quote = RelayPayQuote{.state = RelayPayState::kCredited, .paid_until = until};
  return payment;
}

} // namespace

TEST(NodeFillTest, NodesListsOursThenTheFriendsWithInvitesToAnswerFirst) {
  LoadLocales();
  const NodesFacts facts{.relays = {Anns(0x22), Ours(0x21)},
                         .pending = {{.relay_id = IdOf(0x23),
                                      .from_account_id = "account:tom",
                                      .from_name = "Tom",
                                      .expires_at_ms = kMarch1st2027}},
                         .editable = true};
  const pp::dude::view::NodesShown shown = NodesShownFor(facts, {}, kMarch1st2027 - 10 * kDay);

  ASSERT_EQ(shown.mine.size(), 1u);
  EXPECT_EQ(shown.mine[0].key, IdOf(0x21).ToString());
  EXPECT_EQ(std::string(shown.mine[0].title.c_str()), "Your node") << "one of ours: no id";
  EXPECT_EQ(std::string(shown.mine[0].line.c_str()), "Answering · 2 people");
  EXPECT_TRUE(shown.mine[0].face.node_glyph);
  ASSERT_EQ(shown.used.size(), 2u);
  EXPECT_EQ(std::string(shown.used[0].title.c_str()), "Tom's node") << "the invite to answer first";
  EXPECT_EQ(std::string(shown.used[0].chip.c_str()), "Answer");
  EXPECT_EQ(shown.used[0].tone, StatusTone::Attention);
  EXPECT_EQ(std::string(shown.used[1].title.c_str()), "Ann's node");
  EXPECT_TRUE(shown.used[1].face.mark);
  EXPECT_EQ(shown.badge, 1) << "the invite; nothing read is due";
  EXPECT_TRUE(shown.can_add);
}

TEST(NodeFillTest, APaymentDueOnAFriendsNodeShowsOnItsRowAndCountsOnTheBadge) {
  LoadLocales();
  const int64_t now = kMarch1st2027 - 10 * kDay;
  const NodesFacts facts{.relays = {Anns(0x22), Anns(0x24)}, .editable = false};
  const LastPayByNode last_pay = {{IdOf(0x22).ToString(), Pending(Priced(500))},
                                  {IdOf(0x24).ToString(), PaidUntil(Priced(500), kMarch1st2027)}};
  const pp::dude::view::NodesShown shown = NodesShownFor(facts, last_pay, now);

  ASSERT_EQ(shown.used.size(), 2u);
  EXPECT_EQ(std::string(shown.used[0].chip.c_str()), "Payment due");
  EXPECT_EQ(std::string(shown.used[0].line.c_str()), "Not paid yet, the node says");
  EXPECT_EQ(shown.used[0].tone, StatusTone::Attention);
  EXPECT_EQ(std::string(shown.used[1].line.c_str()), "Paid until 2027-03-01, the node says");
  EXPECT_EQ(std::string(shown.used[1].chip.c_str()), "");
  EXPECT_EQ(shown.badge, 1);
  EXPECT_FALSE(shown.can_add) << "a linked device adds nothing";

  EXPECT_TRUE(NodePaymentDue(PaidUntil(Priced(500), now - kDay), now)) << "paid time over on a priced node";
  EXPECT_FALSE(NodePaymentDue(PaidUntil(Priced(0), now - kDay), now)) << "a free node asks nothing";
}

TEST(NodeFillTest, ATimeTheNodeLetsAFriendInIsNotCalledPaid) {
  LoadLocales();
  const int64_t now = kMarch1st2027 - 10 * kDay;
  NodeRelayPayment seen = Pending(Priced(500));
  seen.quote.seen = 500;
  seen.quote.admitted_until = kMarch1st2027;
  seen.request_text.clear(); // all of it seen: nothing left to ask
  const NodesFacts facts{.relays = {Anns(0x22)}, .editable = false};
  const pp::dude::view::NodesShown shown = NodesShownFor(facts, {{IdOf(0x22).ToString(), seen}}, now);

  ASSERT_EQ(shown.used.size(), 1u);
  EXPECT_EQ(std::string(shown.used[0].line.c_str()), "Let in until 2027-03-01, the node says");
  EXPECT_EQ(std::string(shown.used[0].chip.c_str()), "");
}

TEST(NodeFillTest, WhatIsWrongWithAFriendsNodeComesBeforeWhatIsPaid) {
  LoadLocales();
  NodeRelayFacts down = Anns(0x22);
  down.reach = NodeRelayFacts::Reach::Failed;
  const NodeRelayPayment paid = PaidUntil(Priced(500), kMarch1st2027);
  const pp::dude::view::NodeRow row = NodeRowFor(down, 0, &paid, kMarch1st2027 - kDay);
  EXPECT_EQ(std::string(row.line.c_str()), "Not answering");
  EXPECT_EQ(row.tone, StatusTone::Problem);
}

TEST(NodeFillTest, OurPageListsThePeopleAndOffersTheOwnersButtonsOnTheMainDeviceOnly) {
  LoadLocales();
  NodesFacts facts{.relays = {Ours(0x21)}, .editable = true};
  const std::string key = IdOf(0x21).ToString();
  std::optional<pp::dude::view::NodePageShown> page = NodePageFor(facts, key, {}, kMarch1st2027 - kDay);
  ASSERT_TRUE(page);
  EXPECT_EQ(page->role, NodeRole::Owner);
  EXPECT_EQ(page->head.key, key);
  ASSERT_EQ(page->people.size(), 2u);
  EXPECT_EQ(std::string(page->people[0].name.c_str()), "Bob");
  EXPECT_EQ(std::string(page->people[0].line.c_str()), "Joined · invite until 2027-03-01");
  EXPECT_EQ(page->people[0].account, "bobaccountid");
  EXPECT_EQ(std::string(page->people[1].name.c_str()), "carolacc") << "no name: the id short";
  EXPECT_EQ(page->people[1].tone, StatusTone::Pending);
  EXPECT_TRUE(page->people[1].can_remove);
  EXPECT_TRUE(page->can_invite && page->can_price && page->can_remove);
  EXPECT_FALSE(page->can_share) << "no link call in this build: nothing to share";
  EXPECT_TRUE(page->can_end) << "the owner's, on the main device (ND007); the controller drops it without the call";
  EXPECT_TRUE(page->status.empty()) << "not read yet: no Status block";
  EXPECT_FALSE(page->read_only);

  facts.editable = false;
  page = NodePageFor(facts, key, {}, kMarch1st2027 - kDay);
  ASSERT_TRUE(page);
  EXPECT_TRUE(page->read_only);
  // The view gates each button on these flags alone (read_only adds only its note): a linked device changes nothing
  // but may still message the people and pay (ND005).
  EXPECT_FALSE(page->can_invite || page->can_price || page->can_end || page->can_remove || page->people[0].can_remove);
  EXPECT_TRUE(page->people[0].can_message);

  page = NodePageFor(facts, key, {.can_share_link = true}, kMarch1st2027 - kDay);
  ASSERT_TRUE(page);
  EXPECT_TRUE(page->can_share) << "its link may be shared from any device";
}

TEST(NodeFillTest, AFriendsPageShowsTheOwnerWhatIsPaidAndPayOnEveryDevice) {
  LoadLocales();
  const NodesFacts facts{.relays = {Anns(0x22)}, .editable = false};
  const NodeRelayPayment paid = PaidUntil(Priced(500), kMarch1st2027);
  RelayOffersAnswer offers;
  offers.offers = {Priced(500)};
  const std::optional<pp::dude::view::NodePageShown> page =
      NodePageFor(facts, IdOf(0x22).ToString(), {.last_pay = &paid, .offers = &offers}, kMarch1st2027 - kDay);
  ASSERT_TRUE(page);
  EXPECT_EQ(page->role, NodeRole::Friend);
  EXPECT_EQ(std::string(page->owner.name.c_str()), "Ann");
  EXPECT_EQ(page->owner.account, "account:ann");
  EXPECT_TRUE(page->owner.can_message);
  EXPECT_EQ(std::string(page->you_line.c_str()), "Paid until 2027-03-01, the node says");
  EXPECT_EQ(std::string(page->terms.price.c_str()), "500 Credits a month");
  EXPECT_FALSE(std::string(page->terms.mailbox.c_str()).empty());
  EXPECT_TRUE(page->can_pay) << "Pay changes no record of the account (ND005)";
  EXPECT_FALSE(page->can_leave) << "only the main device leaves";
  EXPECT_TRUE(page->people.empty());
}

TEST(NodeFillTest, AnInviteOpensAsAFriendsPageWithJoinOnTheMainDevice) {
  LoadLocales();
  const NodesFacts facts{.pending = {{.relay_id = IdOf(0x23),
                                      .from_account_id = "account:tom",
                                      .from_name = "Tom",
                                      .expires_at_ms = kMarch1st2027}},
                         .editable = true};
  const std::optional<pp::dude::view::NodePageShown> page =
      NodePageFor(facts, IdOf(0x23).ToString(), {}, kMarch1st2027 - kDay);
  ASSERT_TRUE(page);
  EXPECT_EQ(page->role, NodeRole::Friend);
  EXPECT_TRUE(page->can_answer);
  EXPECT_TRUE(page->can_pay) << "the price before Join";
  EXPECT_FALSE(page->can_leave);
  EXPECT_EQ(std::string(page->owner.name.c_str()), "Tom");

  EXPECT_FALSE(NodePageFor(facts, IdOf(0x99).ToString(), {}, kMarch1st2027)) << "gone from the list: no page";
}

TEST(NodeFillTest, PayShowsWhatIsLeftToWhomAndBeforeWhen) {
  LoadLocales();
  NodeRelayPayment part = Pending(Priced(500));
  part.quote.received = 200;
  const pp::dude::view::PayRequestView pay = PayRequestFor(part, "Ann's node", kMarch1st2027 - kDay, true);
  EXPECT_EQ(std::string(pay.amount.c_str()), "300 Credits");
  EXPECT_EQ(std::string(pay.for_line.c_str()), "Ann's node · 1 month · plus the network fee");
  EXPECT_EQ(std::string(pay.account.c_str()), "To account 4242");
  EXPECT_EQ(std::string(pay.network.c_str()), "Network pp-devnet");
  EXPECT_EQ(std::string(pay.before.c_str()), "Pay before 2027-03-01");
  EXPECT_EQ(std::string(pay.request.c_str()), "pp-pay-v1:request");
  EXPECT_EQ(pay.tone, StatusTone::Attention);
  EXPECT_TRUE(pay.can_open_wallet);

  const pp::dude::view::PayRequestView done =
      PayRequestFor(PaidUntil(Priced(500), kMarch1st2027), "Ann's node", kMarch1st2027 - kDay, true);
  EXPECT_EQ(std::string(done.request.c_str()), "");
  EXPECT_EQ(std::string(done.amount.c_str()), "") << "nothing to pay: no amount, no account";
  EXPECT_FALSE(done.can_open_wallet);
  EXPECT_EQ(done.tone, StatusTone::Ok);
  EXPECT_EQ(std::string(done.state.c_str()), "The node says you're paid until 2027-03-01.");
}

TEST(NodeFillTest, TheTermsPriceIsWhatFriendsPay) {
  LoadLocales();
  RelayOffersAnswer answer;
  const pp::dude::view::NodeTerms terms = NodeTermsFor(answer, Priced(300), kMarch1st2027);
  EXPECT_EQ(std::string(terms.price.c_str()), "300 Credits a month");
  EXPECT_EQ(std::string(NodeTermsFor(answer, std::nullopt, kMarch1st2027).price.c_str()), "Free for friends");
}

// A friend's node that shows older terms than ones seen, the older ones free: its row and Pay page say so, never "free"
// or paid, and nothing is due.
TEST(NodeFillTest, AFriendsNodeOnOlderTermsIsNeitherFreeNorDue) {
  LoadLocales();
  const int64_t now = kMarch1st2027 - 10 * kDay;
  NodeRelayPayment older;
  older.offer_not_current = true;
  older.quote.state = RelayPayState::kFree;
  EXPECT_FALSE(NodePaymentDue(older, now));
  const NodesFacts facts{.relays = {Anns(0x22)}, .editable = false};
  const pp::dude::view::NodesShown shown = NodesShownFor(facts, {{IdOf(0x22).ToString(), older}}, now);
  ASSERT_EQ(shown.used.size(), 1u);
  EXPECT_EQ(std::string(shown.used[0].line.c_str()), "Not the owner's present terms");
  EXPECT_EQ(shown.used[0].tone, StatusTone::Attention);
  EXPECT_EQ(std::string(shown.used[0].chip.c_str()), "");
  EXPECT_EQ(shown.badge, 0);

  const pp::dude::view::PayRequestView pay = PayRequestFor(older, "Ann's node", now, true);
  EXPECT_NE(std::string(pay.state.c_str()).find("older terms"), std::string::npos);
  EXPECT_EQ(pay.tone, StatusTone::Attention);
  EXPECT_EQ(std::string(pay.request.c_str()), "");

  NodeRelayPayment paid = older; // a paid time still counts, whatever the terms shown
  paid.quote = RelayPayQuote{.state = RelayPayState::kCredited, .paid_until = kMarch1st2027};
  EXPECT_EQ(PayRequestFor(paid, "Ann's node", now, true).tone, StatusTone::Ok);
}

// An offer to friends older than one this device saw is not among the offers: the price says so, never "free".
TEST(NodeFillTest, OlderTermsThanOnesSeenAreNotCalledFree) {
  LoadLocales();
  RelayOffersAnswer answer;
  answer.older_than_seen = {RelayOfferWho::Friends};
  EXPECT_TRUE(FriendsOfferNotCurrent(answer));
  EXPECT_EQ(std::string(NodeTermsFor(answer, std::nullopt, kMarch1st2027).price.c_str()),
            "Not the owner's present terms");
  answer.older_than_seen.clear();
  EXPECT_FALSE(FriendsOfferNotCurrent(answer));
  EXPECT_EQ(std::string(NodeTermsFor(answer, std::nullopt, kMarch1st2027).price.c_str()), "Free for friends");
}

namespace {

/** Our node's answer: 11.4.0, up 3 days, reached directly, 2 accounts, 1.5 GB of 10 GB stored. */
RelayOwnerStatus AStatus() {
  RelayOwnerStatus status;
  status.checked_at = kMarch1st2027;
  status.version = "11.4.0";
  status.update_due = false;
  status.started_at = kMarch1st2027 - 3 * kDay - 1000;
  status.reach = RelayOwnerReach{.answer = RelayReachAnswer::kDirect, .path = RelayReachPath::kDirect};
  status.in_use = RelayOwnerInUse{.accounts = 2};
  status.store = RelayOwnerStore{.on = true, .bytes = 1'500'000'000, .budget_bytes = 10'000'000'000};
  return status;
}

std::vector<std::string> Texts(const std::vector<pp::dude::view::NodeStatusLine>& lines) {
  std::vector<std::string> texts;
  for (const auto& line : lines) {
    texts.emplace_back(line.line.c_str());
  }
  return texts;
}

std::vector<StatusTone> Tones(const std::vector<pp::dude::view::NodeStatusLine>& lines) {
  std::vector<StatusTone> tones;
  for (const auto& line : lines) {
    tones.push_back(line.tone);
  }
  return tones;
}

} // namespace

TEST(NodeFillTest, OurNodesStatusSaysItsVersionUptimeReachPeopleAndStorage) {
  LoadLocales();
  NodeOwnerFacts owner{.status = AStatus()};
  EXPECT_EQ(Texts(NodeStatusLines(owner)),
            (std::vector<std::string>{"Version 11.4.0", "Up for 3 days", "Reached directly from the internet",
                                      "2 accounts registered", "Storage: 1.5 GB of 10 GB"}));
  EXPECT_EQ(Tones(NodeStatusLines(owner)), (std::vector<StatusTone>{StatusTone::Ok, StatusTone::Quiet, StatusTone::Ok,
                                                                    StatusTone::Quiet, StatusTone::Ok}));
  owner.status->store->bytes = 9'500'000'000;
  EXPECT_EQ(NodeStatusLines(owner).back().tone, StatusTone::Attention) << "storage at 95% of what it may hold";
  owner.status->store->bytes = 9'000'000'000;
  EXPECT_EQ(NodeStatusLines(owner).back().tone, StatusTone::Attention) << "90% exactly";
  owner.status->store->bytes = 8'999'999'999;
  EXPECT_EQ(NodeStatusLines(owner).back().tone, StatusTone::Ok);
  owner.status->store->bytes = 1'500'000'000;

  owner.status->update_due = true;
  owner.status->started_at = kMarch1st2027 - 90 * 60 * 1000;
  owner.status->reach = RelayOwnerReach{.answer = RelayReachAnswer::kNotReachable,
                                        .path = RelayReachPath::kRelayed,
                                        .reason = RelayReachReason::kCarrierNat};
  owner.status->ends_at = kMarch1st2027 + 30 * kDay;
  owner.status->store->full = true;
  EXPECT_EQ(Texts(NodeStatusLines(owner)),
            (std::vector<std::string>{
                "Version 11.4.0 · update due", "Up for 1 hour",
                "Not reachable from the internet: the internet provider shares one address among many homes",
                "Stops on 2027-03-31", "2 accounts registered", "Storage: 1.5 GB of 10 GB · full"}));
  EXPECT_EQ(Tones(NodeStatusLines(owner)),
            (std::vector<StatusTone>{StatusTone::Attention, StatusTone::Quiet, StatusTone::Attention,
                                     StatusTone::Pending, StatusTone::Quiet, StatusTone::Problem}))
      << "what needs the owner stands out";

  owner.members_error = AppError::Internal("no answer");
  EXPECT_EQ(Texts(NodeStatusLines(owner)).back().rfind("Members not read: ", 0), 0u) << "not dropped silently";
  EXPECT_EQ(NodeStatusLines(owner).back().tone, StatusTone::Problem);
  owner.members_error.reset();

  owner.status = RelayOwnerStatus{.checked_at = kMarch1st2027};
  EXPECT_TRUE(NodeStatusLines(owner).empty()) << "a node that says nothing of itself has no lines";
}

TEST(NodeFillTest, AnOlderNodeAsksToBeUpdatedInPlaceOfItsStatus) {
  LoadLocales();
  NodeOwnerFacts owner{.error = AppError::Auth(Err::Auth::RelayUpgradeRequired, "relay_upgrade_required")};
  EXPECT_EQ(Texts(NodeStatusLines(owner)), (std::vector<std::string>{"Update your node to see its status."}));
  EXPECT_EQ(NodeStatusLines(owner)[0].tone, StatusTone::Attention) << "the owner's to do";
  owner.error = AppError::Auth(Err::Auth::OwnerOnly, "owner_only");
  EXPECT_EQ(Texts(NodeStatusLines(owner)), (std::vector<std::string>{"This node doesn't name you as its owner."}));
  EXPECT_EQ(NodeStatusLines(owner)[0].tone, StatusTone::Problem);
  EXPECT_TRUE(NodeStatusLines(NodeOwnerFacts{}).empty()) << "not read yet";
}

TEST(NodeFillTest, OurPagePeopleShowUntilWhenTheyAreInAndWhoJoinedByTheLink) {
  LoadLocales();
  NodesFacts facts{.relays = {Ours(0x22)}, .editable = true};
  const std::string key = IdOf(0x22).ToString();
  RelayOwnerMember bob{
      .account_id = "bobaccountid",
      .standing = RelayMemberStanding::kMember,
      .expires_at = kMarch1st2027 + 60 * kDay,
      .payment = RelayPayQuote{.state = RelayPayState::kCredited, .paid_until = kMarch1st2027 + 30 * kDay}};
  RelayOwnerMember dave{
      .account_id = "daveaccountid", .standing = RelayMemberStanding::kMember, .expires_at = kMarch1st2027 + 10 * kDay};
  RelayOwnerMember erin{.account_id = "erinaccountid", .standing = RelayMemberStanding::kRevoked};
  RelayOwnerMember me{.account_id = "meaccountid", .standing = RelayMemberStanding::kOwner};
  NodeOwnerFacts owner{.status = AStatus(),
                       .members = std::vector<RelayOwnerMember>{bob, dave, erin, me},
                       .names = {{"daveaccountid", "Dave"}}};
  std::optional<pp::dude::view::NodePageShown> page = NodePageFor(facts, key, {.owner = &owner}, kMarch1st2027);
  ASSERT_TRUE(page);
  EXPECT_EQ(page->status.size(), 5u);
  ASSERT_EQ(page->people.size(), 3u) << "Bob and Carol invited, Dave by the link; the revoked and the owner not added";
  EXPECT_EQ(std::string(page->people[0].line.c_str()), "Paid until 2027-03-31, the node says")
      << "a priced node: paid time";
  EXPECT_EQ(page->people[0].tone, StatusTone::Ok);
  EXPECT_EQ(std::string(page->people[1].line.c_str()), "Invited · waiting for them to join") << "no registration yet";
  EXPECT_EQ(std::string(page->people[2].name.c_str()), "Dave");
  EXPECT_EQ(std::string(page->people[2].line.c_str()), "Joined · until 2027-03-11");
  EXPECT_TRUE(page->people[2].can_message);
  EXPECT_FALSE(page->people[2].can_remove) << "Remove access revokes invites; Dave had none";

  facts.relays[0].invitees.push_back({.account_id = "erinaccountid", .name = "Erin", .joined = true});
  page = NodePageFor(facts, key, {.owner = &owner}, kMarch1st2027);
  ASSERT_TRUE(page);
  ASSERT_EQ(page->people.size(), 4u);
  EXPECT_EQ(std::string(page->people[2].line.c_str()), "Access removed");
  EXPECT_EQ(page->people[2].tone, StatusTone::Quiet);
}

TEST(NodeFillTest, OurPagePeopleOnAPricedNodeShowWhatTheyPaidAndWhatEnded) {
  LoadLocales();
  NodesFacts facts{.relays = {Ours(0x22)}, .editable = true};
  facts.relays[0].invitees.clear();
  const std::string key = IdOf(0x22).ToString();
  const auto member = [](const char* id, std::optional<int64_t> expires_at, std::optional<RelayPayQuote> payment) {
    return RelayOwnerMember{.account_id = id,
                            .standing = RelayMemberStanding::kMember,
                            .expires_at = expires_at,
                            .payment = std::move(payment)};
  };
  const int64_t ahead = kMarch1st2027 + 10 * kDay;
  const int64_t past = kMarch1st2027 - 10 * kDay;
  NodeOwnerFacts owner{
      .status = AStatus(),
      .members = std::vector<RelayOwnerMember>{
          member("a-never-paid", ahead, RelayPayQuote{.state = RelayPayState::kNone}),
          member("b-paying", ahead, RelayPayQuote{.state = RelayPayState::kPending, .admitted_until = ahead}),
          member("c-paid-ended", ahead, RelayPayQuote{.state = RelayPayState::kCredited, .paid_until = past}),
          member("d-free", ahead, RelayPayQuote{.state = RelayPayState::kFree}),
          member("e-registration-ended", past, std::nullopt),
      }};
  std::optional<pp::dude::view::NodePageShown> page = NodePageFor(facts, key, {.owner = &owner}, kMarch1st2027);
  ASSERT_TRUE(page);
  std::vector<std::string> lines;
  std::vector<StatusTone> tones;
  for (const auto& person : page->people) {
    lines.emplace_back(person.line.c_str());
    tones.push_back(person.tone);
  }
  EXPECT_EQ(lines, (std::vector<std::string>{"Not paid yet, the node says", "Payment on its way, the node says",
                                             "Paid time ended 2027-02-19, the node says", "Joined · until 2027-03-11",
                                             "Joined · ended 2027-02-19"}))
      << "a payment is never read as paid; a date gone by never as still in";
  EXPECT_EQ(tones, (std::vector<StatusTone>{StatusTone::Pending, StatusTone::Pending, StatusTone::Attention,
                                            StatusTone::Ok, StatusTone::Attention}));
}

TEST(NodeFillTest, ASizeIsWordedInItsLargestUnit) {
  EXPECT_EQ(ByteSizeText(512), "512 B");
  EXPECT_EQ(ByteSizeText(12'000), "12 KB");
  EXPECT_EQ(ByteSizeText(1'500'000), "1.5 MB");
  EXPECT_EQ(ByteSizeText(340'000'000), "340 MB");
  EXPECT_EQ(ByteSizeText(10'000'000'000), "10 GB");
}
