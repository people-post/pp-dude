// The node screens' controller (projects/node-screens nd1–nd3): Nodes read and shown with Me's badge, a node's page by
// key, the actions by key after the list is read again in another order, a page closing when its node goes, Pay from
// anywhere through one way in, the guided add, the price page's review and sign, a chat card's buttons, and the end
// date; a linked device changes nothing but Pay.
#include "present/nodes/NodesController.h"

#include "i18n/LocalizationService.h"
#include "common/runtime/AppRuntime.h"
#include "core/error/AppError.h"

#include <gtest/gtest.h>

#include <mutex>
#include "present/types/Names.h"

namespace {

using namespace pp::dude::present;
using pp::dude::view::NodeAddStage;
using pp::dude::view::NodeRole;
using pp::dude::view::StatusTone;

constexpr int64_t kMarch1st2027 = 1803859200000; // 2027-03-01T00:00:00Z
constexpr int64_t kDay = 24LL * 60 * 60 * 1000;
constexpr int64_t kNow = kMarch1st2027 - 10 * kDay;

RelayId IdOf(const uint8_t fill) {
  return RelayId::FromRaw(std::vector<uint8_t>(pp::core::kRelayIdBytes, fill)).value();
}

NodeRelayFacts Ours(const uint8_t fill) {
  return NodeRelayFacts{
      .relay_id = IdOf(fill),
      .ours = true,
      .owner_confirmed = true,
      .registration = {.state = RelayRegistrationRecord::State::Registered, .expires_at = "2027-03-01T00:00:00.000Z"},
      .reach = NodeRelayFacts::Reach::Ok,
      .invitees = {{.account_id = "account:bob", .name = "Bob", .expires_at_ms = kMarch1st2027, .joined = true},
                   {.account_id = "account:carol", .name = "Carol", .expires_at_ms = kMarch1st2027}}};
}

NodeRelayFacts Anns(const uint8_t fill) {
  return NodeRelayFacts{.relay_id = IdOf(fill),
                        .owner_name = "Ann",
                        .owner_account_id = "account:ann",
                        .registration = {.state = RelayRegistrationRecord::State::Registered},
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

class NodesControllerTest : public testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize();
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");

    facts.relays = {Ours(0x21), Anns(0x22)};
    facts.editable = true;
    commands.facts = [this]() -> Roe<NodesFacts> {
      std::lock_guard lock(mutex);
      ++reads;
      return facts;
    };
    commands.remove = [this](const std::string& key) -> Roe<void> {
      std::lock_guard lock(mutex);
      removed.push_back(key);
      return {};
    };
    commands.revoke = [this](const std::string& account, bool delete_mail) -> Roe<void> {
      std::lock_guard lock(mutex);
      revoked.push_back(account + (delete_mail ? "+mail" : ""));
      return {};
    };
    commands.invite = [this](const std::string& account, const std::string& key) -> Roe<void> {
      std::lock_guard lock(mutex);
      invited.push_back(account + "@" + key);
      return {};
    };
    commands.offers = [](const std::string&) -> Roe<RelayOffersAnswer> {
      RelayOffersAnswer answer;
      answer.offers = {Priced(500)};
      return answer;
    };
    commands.set_offer = [this](const std::string& key, const RelayOffer& offer,
                                const std::optional<RelayPayTo>&) -> Roe<RelayOfferSetResult> {
      std::lock_guard lock(mutex);
      offers_set.push_back(key + ":" + std::to_string(offer.price_minor));
      return RelayOfferSetResult{};
    };
    commands.pay = [this](const std::string& key, const uint64_t periods) -> Roe<NodeRelayPayment> {
      std::lock_guard lock(mutex);
      pay_calls.push_back(key + "/" + std::to_string(periods));
      return Pending(Priced(500));
    };
    commands.add_link = [this](const std::string& text, const bool mine) -> Roe<void> {
      std::lock_guard lock(mutex);
      adds.push_back(text + (mine ? " +mine" : ""));
      if (add_answer) {
        return *add_answer;
      }
      if (!mine && text == own_link) {
        return Error("relay_owner_word_needed");
      }
      return {};
    };
    commands.own_listed = [this](const std::string& text) -> std::optional<bool> {
      std::lock_guard lock(mutex);
      return text == own_link ? own_listed : std::nullopt;
    };
    commands.confirm_owner = [this](const std::string& key) -> Roe<void> {
      std::lock_guard lock(mutex);
      confirmed.push_back(key);
      return {};
    };
    commands.claim = [this](const std::string& text) -> Roe<std::string> {
      std::lock_guard lock(mutex);
      claims.push_back(text);
      return claim_answer;
    };

    app.push_page = [this](const char* key) {
      pushed.emplace_back(key);
      open_pages.push_back(static_cast<int>(pushed.size()));
      return static_cast<int>(pushed.size());
    };
    app.page_open = [this](const int id) {
      return std::find(open_pages.begin(), open_pages.end(), id) != open_pages.end();
    };
    app.close_page = [this](const int id) { std::erase(open_pages, id); };
    app.message = [this](const std::string& account) { messaged.push_back(account); };
    app.confirm = [this](const std::string&, const std::string& message, const std::string&,
                         std::function<void(bool)> on_result) {
      asked.push_back(message);
      on_result(true);
    };
    app.confirm_with_checkbox = [this](const std::string& title, const std::string&, const std::string&,
                                       const std::string&, std::function<void(bool, bool)> on_result) {
      asked.push_back(title);
      on_result(true, false);
    };
    app.choose_people = [](const std::string&, const std::string&, const std::string&, size_t,
                           std::function<void(std::vector<std::string>)> done) {
      done({"account:dave"});
      return true;
    };
    app.copy = [this](const std::string& text) {
      copied = text;
      return true;
    };
    app.ok = [](const std::string&) {};
    app.failed = [this](const std::string& message) { failures.push_back(message); };
    app.now_ms = []() { return kNow; };

    view.nodes = [this](const pp::dude::view::NodesShown& shown) { nodes = shown; };
    view.badge = [this](const int count) { badge = count; };
    view.page = [this](const pp::dude::view::NodePageShown& shown) { page = shown; };
    view.add = [this](const pp::dude::view::NodeAddShown& shown) { add = shown; };
    view.price = [this](const pp::dude::view::NodePriceShown& shown) { price = shown; };
    view.pay = [this](const pp::dude::view::PayRequestView& shown) { pay = shown; };
    view.end = [this](const pp::dude::view::NodeEndShown& shown) { end = shown; };
    view.share = [this](const pp::dude::view::NodeShareShown& shown) { share = shown; };
  }

  void TearDown() override {
    controller.reset();
    AppRuntime::DrainWorkersThenUI();
  }

  NodesController& Make() {
    controller = std::make_unique<NodesController>(commands, app, view);
    return *controller;
  }

  void Settle() { ASSERT_TRUE(AppRuntime::DrainWorkersThenUI()); }

  std::mutex mutex;
  NodesFacts facts;
  int reads = 0;
  std::vector<std::string> removed, revoked, invited, offers_set, pay_calls, claims, adds, confirmed;
  Roe<std::string> claim_answer = Error("node_claim_unreachable");
  /** A link to a node whose certificate names this account (the add asks for the person's word). */
  std::string own_link =
      pp::core::EncodeRelayLink({.peer_id = "12D3KooWOwn", .relay_id = IdOf(0x25), .addrs = {}}).value();
  /** `own_link`'s node listed as ours: whether the person said it is theirs; none: not listed. */
  std::optional<bool> own_listed;
  /** What every add answers, when set. */
  std::optional<Error> add_answer;
  NodesCommands commands;
  NodesAppPorts app;
  NodesViewPorts view;
  std::vector<std::string> pushed;
  std::vector<int> open_pages;
  std::vector<std::string> messaged, asked, failures;
  std::string copied;

  pp::dude::view::NodesShown nodes;
  int badge = -1;
  pp::dude::view::NodePageShown page;
  pp::dude::view::NodeAddShown add;
  pp::dude::view::NodePriceShown price;
  pp::dude::view::PayRequestView pay;
  pp::dude::view::NodeEndShown end;
  pp::dude::view::NodeShareShown share;
  std::unique_ptr<NodesController> controller;
};

} // namespace

TEST_F(NodesControllerTest, NodesShowsTheListAndMesBadge) {
  facts.pending = {
      {.relay_id = IdOf(0x23), .from_account_id = "account:tom", .from_name = "Tom", .expires_at_ms = kMarch1st2027}};
  Make().Refresh();
  Settle();
  ASSERT_TRUE(nodes.shown);
  EXPECT_EQ(nodes.mine.size(), 1u);
  EXPECT_EQ(nodes.used.size(), 2u);
  EXPECT_EQ(badge, 1) << "Tom's invite to answer";
  EXPECT_TRUE(nodes.can_add);
}

// The app makes the controller before Me's models: views bound later show what was read, and an engine change reads
// the list again.
TEST_F(NodesControllerTest, ViewsBoundLaterShowWhatWasReadAndAChangeReadsAgain) {
  std::function<void()> changed;
  commands.watch = [&changed](std::function<void()> callback) { changed = std::move(callback); };
  const NodesViewPorts later = view;
  view = {};
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  EXPECT_FALSE(nodes.shown) << "no views yet";
  nodes_page.BindView(later);
  EXPECT_TRUE(nodes.shown);
  EXPECT_EQ(badge, 0);

  ASSERT_TRUE(changed);
  facts.pending = {
      {.relay_id = IdOf(0x23), .from_account_id = "account:tom", .from_name = "Tom", .expires_at_ms = kMarch1st2027}};
  changed();
  Settle();
  EXPECT_EQ(badge, 1) << "Tom's invite, read after the change";
  controller.reset();
  EXPECT_FALSE(changed) << "gone: it asks for no more calls";
}

TEST_F(NodesControllerTest, AnActionNamesItsPersonByKeyAfterTheListIsReadAgainInAnotherOrder) {
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x21).ToString());
  Settle();
  ASSERT_EQ(pushed, std::vector<std::string>{"node_page"});
  EXPECT_EQ(page.role, NodeRole::Owner);
  ASSERT_EQ(page.people.size(), 2u);

  {
    std::lock_guard lock(mutex);
    std::swap(facts.relays[0].invitees[0], facts.relays[0].invitees[1]); // Carol first now
    facts.relays = {facts.relays[1], facts.relays[0]};
  }
  nodes_page.Refresh();
  Settle();
  nodes_page.RemovePerson("account:bob");
  Settle();
  EXPECT_EQ(revoked, std::vector<std::string>{"account:bob"});
  ASSERT_FALSE(asked.empty());
  EXPECT_EQ(asked.back(), "Remove Bob from your nodes?");

  nodes_page.Invite();
  Settle();
  EXPECT_EQ(invited, std::vector<std::string>{"account:dave@" + IdOf(0x21).ToString()});
}

TEST_F(NodesControllerTest, APageClosesWhenItsNodeLeavesTheList) {
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x22).ToString());
  Settle();
  ASSERT_EQ(open_pages.size(), 1u);
  {
    std::lock_guard lock(mutex);
    facts.relays = {Ours(0x21)};
  }
  nodes_page.Refresh();
  Settle();
  EXPECT_TRUE(open_pages.empty());
}

TEST_F(NodesControllerTest, PayIsOneWayInFromTheListAndFromAPageAndFeedsTheRowAndBadge) {
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  const std::string anns = IdOf(0x22).ToString();
  nodes_page.OpenPay(anns);
  Settle();
  ASSERT_EQ(pushed, std::vector<std::string>{"node_pay"});
  EXPECT_EQ(std::string(pay.request.c_str()), "pp-pay-v1:request");
  EXPECT_EQ(std::string(pay.for_line.c_str()), "Ann's node · 1 month · plus the network fee");
  EXPECT_EQ(badge, 1) << "the status read: a payment due";
  ASSERT_EQ(nodes.used.size(), 1u);
  EXPECT_EQ(std::string(nodes.used[0].chip.c_str()), "Payment due");

  nodes_page.pay().Copy();
  EXPECT_EQ(copied, "pp-pay-v1:request");

  nodes_page.Open(anns);
  Settle();
  nodes_page.Pay();
  Settle();
  EXPECT_EQ(std::count(pushed.begin(), pushed.end(), "node_pay"), 1) << "the open Pay page is used again";
}

// ND006: Open wallet copies the request first, every time, then hands the link on; where no wallet took it, it says
// to paste. Where the app opens no links (a phone), the page offers no Open wallet.
TEST_F(NodesControllerTest, OpenWalletCopiesFirstThenHandsTheLinkOn) {
  std::vector<std::string> oks, links;
  bool wallet = true;
  app.ok = [&oks](const std::string& message) { oks.push_back(message); };
  app.open_link = [&links, &wallet](const std::string& link) {
    links.push_back(link);
    return wallet;
  };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.OpenPay(IdOf(0x22).ToString());
  Settle();
  EXPECT_TRUE(pay.can_open_wallet);

  nodes_page.pay().OpenWallet();
  EXPECT_EQ(copied, "pp-pay-v1:request");
  EXPECT_EQ(links, std::vector<std::string>{"pp-pay-v1:request"});
  ASSERT_EQ(oks.size(), 1u);
  EXPECT_EQ(oks[0],
            "Opening your wallet. The payment request is copied too: if nothing opens, paste it into your "
            "wallet.");

  wallet = false;
  copied.clear();
  nodes_page.pay().OpenWallet();
  EXPECT_EQ(copied, "pp-pay-v1:request");
  ASSERT_EQ(oks.size(), 2u);
  EXPECT_EQ(oks[1], "No wallet opened it. The payment request is copied: paste it into your wallet.");
}

TEST_F(NodesControllerTest, APhoneOffersNoOpenWallet) {
  NodesController& nodes_page = Make(); // the fixture binds no open_link
  nodes_page.Refresh();
  Settle();
  nodes_page.OpenPay(IdOf(0x22).ToString());
  Settle();
  EXPECT_FALSE(pay.can_open_wallet);
  nodes_page.pay().OpenWallet();
  EXPECT_TRUE(copied.empty()) << "no Open wallet here: nothing happens";
}

TEST_F(NodesControllerTest, ALinkedDeviceShowsAndPaysButChangesNothing) {
  facts.editable = false;
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  EXPECT_FALSE(nodes.can_add);
  nodes_page.Open(IdOf(0x21).ToString());
  Settle();
  EXPECT_TRUE(page.read_only);
  nodes_page.Remove();
  nodes_page.RemovePerson("account:bob");
  nodes_page.Invite();
  Settle();
  EXPECT_TRUE(removed.empty());
  EXPECT_TRUE(revoked.empty());
  EXPECT_TRUE(invited.empty());

  nodes_page.Open(IdOf(0x22).ToString());
  Settle();
  EXPECT_TRUE(page.can_pay);
  nodes_page.Pay();
  Settle();
  EXPECT_EQ(std::string(pay.request.c_str()), "pp-pay-v1:request");
}

TEST_F(NodesControllerTest, AddingAClaimCodeClaimsThenOffersThePriceAndAnInvite) {
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.OpenAdd();
  ASSERT_EQ(pushed, std::vector<std::string>{"node_add"});
  EXPECT_EQ(add.stage, NodeAddStage::Enter);

  nodes_page.add().Submit("https://relay.example.org");
  EXPECT_FALSE(std::string(add.error.c_str()).empty()) << "an https relay is My relays', not a node";

  nodes_page.add().Submit("pp-node-claim-v1:code");
  EXPECT_EQ(add.stage, NodeAddStage::AskOwner) << "asked before the claim";
  nodes_page.add().Mine(true);
  EXPECT_EQ(add.stage, NodeAddStage::Claiming);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Enter);
  EXPECT_FALSE(std::string(add.error.c_str()).empty()) << "the refusal in words";

  // The node answers with its link; it is ours, so Done offers its price and the first invite.
  pp::core::NodeRelayLink link{.peer_id = "12D3KooWNode", .relay_id = IdOf(0x24), .addrs = {}};
  claim_answer = pp::core::EncodeRelayLink(link).value();
  {
    std::lock_guard lock(mutex);
    facts.relays.push_back(Ours(0x24));
  }
  nodes_page.add().Submit("pp-node-claim-v1:code");
  nodes_page.add().Mine(true);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Done);
  EXPECT_EQ(add.added.key, IdOf(0x24).ToString());
  EXPECT_TRUE(add.can_price);
  EXPECT_TRUE(add.can_invite);

  nodes_page.add().Price();
  Settle();
  EXPECT_EQ(pushed.back(), "node_price");
  EXPECT_EQ(std::string(price.price.c_str()), "500");
  nodes_page.price().Review({.price = "300", .network = "pp-devnet", .account = "4242"});
  EXPECT_TRUE(price.reviewing);
  nodes_page.price().Sign();
  Settle();
  EXPECT_EQ(offers_set, std::vector<std::string>{IdOf(0x24).ToString() + ":300"});
}

// A claim code makes the node the person's own on the node itself: they are asked first, and "No" claims nothing.
TEST_F(NodesControllerTest, AClaimCodeIsAskedAboutBeforeAnythingIsClaimed) {
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.OpenAdd();
  nodes_page.add().Submit("pp-node-claim-v1:code");
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::AskOwner);
  EXPECT_TRUE(claims.empty()) << "nothing goes to the node before the answer";
  nodes_page.add().Mine(false);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Enter);
  EXPECT_TRUE(std::string(add.error.c_str()).empty());
  EXPECT_TRUE(claims.empty()) << "No adds nothing";

  nodes_page.add().Submit("pp-node-claim-v1:code");
  nodes_page.add().Mine(true);
  Settle();
  EXPECT_EQ(claims, std::vector<std::string>{"pp-node-claim-v1:code"});
}

// A link to a node whose certificate names this account comes back from the add unwritten: asked, "No" adds nothing,
// and "Yes, it's mine" adds it with the word. A friend's link is added at once and never asked.
TEST_F(NodesControllerTest, ALinkToTheirOwnNodeIsAskedAndAddedWithTheirWord) {
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.OpenAdd();
  nodes_page.add().Submit(own_link);
  EXPECT_EQ(add.stage, NodeAddStage::Checking);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::AskOwner);
  nodes_page.add().Mine(false);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Enter);
  EXPECT_EQ(adds, std::vector<std::string>{own_link}) << "No: no add with the word";

  nodes_page.add().Submit(own_link);
  Settle();
  {
    std::lock_guard lock(mutex);
    facts.relays.push_back(Ours(0x25)); // in the list once added
  }
  nodes_page.add().Mine(true);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Done);
  EXPECT_EQ(add.added.key, IdOf(0x25).ToString());
  EXPECT_EQ(adds, (std::vector<std::string>{own_link, own_link, own_link + " +mine"}));
  EXPECT_TRUE(confirmed.empty());

  const std::string friends =
      pp::core::EncodeRelayLink({.peer_id = "12D3KooWFriend", .relay_id = IdOf(0x26), .addrs = {}}).value();
  nodes_page.OpenAdd();
  nodes_page.add().Submit(friends);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Done) << "a friend's node is never asked";
  EXPECT_EQ(adds.back(), friends);
}

// A link to a node of ours listed before the person was asked: the add leaves a listed node as it is, so the page asks,
// and the yes goes to the node listed. One they answered already is "listed already", as before.
TEST_F(NodesControllerTest, ALinkToAListedNodeNeverAnsweredForIsAskedAndTheYesIsKept) {
  add_answer = Error("relay_already_listed");
  own_listed = false;
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.OpenAdd();
  nodes_page.add().Submit(own_link);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::AskOwner);
  nodes_page.add().Mine(true);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Done);
  EXPECT_EQ(confirmed, std::vector<std::string>{IdOf(0x25).ToString()});

  own_listed = true;
  nodes_page.OpenAdd();
  nodes_page.add().Submit(own_link);
  Settle();
  EXPECT_EQ(add.stage, NodeAddStage::Enter);
  EXPECT_FALSE(std::string(add.error.c_str()).empty()) << "listed already, in words";
  EXPECT_EQ(confirmed.size(), 1u);
}

// A node of ours kept before the person was asked: its page asks above the owner's tools until they answer. Yes keeps
// their word; No removes the node after its own confirm. A linked device does not ask.
TEST_F(NodesControllerTest, AnEarlierNodesPageAsksUntilAnswered) {
  facts.relays[0].owner_confirmed = false;
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  const std::string key = IdOf(0x21).ToString();
  nodes_page.Open(key);
  Settle();
  EXPECT_TRUE(page.ask_owner);
  EXPECT_TRUE(page.can_invite) << "the owner's tools stay";
  nodes_page.OwnerAnswer(true);
  Settle();
  EXPECT_EQ(confirmed, std::vector<std::string>{key});
  EXPECT_TRUE(removed.empty());

  nodes_page.OwnerAnswer(false);
  Settle();
  ASSERT_EQ(asked.size(), 1u) << "No asks first";
  EXPECT_EQ(removed, std::vector<std::string>{key});

  {
    std::lock_guard lock(mutex);
    facts.relays[0].owner_confirmed = true;
  }
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(key);
  Settle();
  EXPECT_FALSE(page.ask_owner) << "answered";

  {
    std::lock_guard lock(mutex);
    facts.relays[0].owner_confirmed = false;
    facts.editable = false;
  }
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(key);
  Settle();
  EXPECT_FALSE(page.ask_owner) << "a linked device does not ask";
}

// A chat card's Join, Not now and Pay… (ND004) name their node by the action's relay_id: the same key as the pages.
TEST_F(NodesControllerTest, AChatCardsButtonsReachTheirNodeByKey) {
  std::vector<std::string> answers;
  commands.accept = [&](const std::string& key) -> Roe<void> {
    std::lock_guard lock(mutex);
    answers.push_back("join " + key);
    return {};
  };
  commands.decline = [&](const std::string& key) -> Roe<void> {
    std::lock_guard lock(mutex);
    answers.push_back("not now " + key);
    return {};
  };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  const std::string toms = IdOf(0x23).ToString();
  EXPECT_TRUE(nodes_page.OnChatAction("accept_node_invite", toms));
  Settle();
  EXPECT_TRUE(nodes_page.OnChatAction("decline_node_invite", toms));
  Settle();
  EXPECT_EQ(answers, (std::vector<std::string>{"join " + toms, "not now " + toms}));
  EXPECT_TRUE(asked.empty()) << "the card is the question: no dialog after it";

  EXPECT_TRUE(nodes_page.OnChatAction("pay_node_relay", IdOf(0x22).ToString()));
  Settle();
  ASSERT_FALSE(pushed.empty());
  EXPECT_EQ(pushed.back(), "node_pay");
  EXPECT_EQ(std::string(pay.request.c_str()), "pp-pay-v1:request");

  EXPECT_FALSE(nodes_page.OnChatAction("accept_group_invite", toms)) << "not a node's: the chat's own";
}

TEST_F(NodesControllerTest, ALinkedDeviceJoinsNothingFromAChatCard) {
  bool joined = false;
  commands.accept = [&](const std::string&) -> Roe<void> {
    joined = true;
    return {};
  };
  facts.editable = false;
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  EXPECT_TRUE(nodes_page.OnChatAction("accept_node_invite", IdOf(0x23).ToString()));
  Settle();
  EXPECT_FALSE(joined);
  EXPECT_EQ(failures, std::vector<std::string>{"Answer this invite on your main device."});
}

// ND007: Stop the service on a date… on our node: a date picked, asked once more, given to the node; a refusal stays
// on the page in words.
TEST_F(NodesControllerTest, TheEndDateIsPickedAskedAndGivenToTheNode) {
  std::vector<std::string> ends;
  RelayEndSetOutcome outcome = RelayEndSetOutcome::kRefused;
  commands.set_end = [&](const std::string& key, const int64_t ends_at_ms) -> Roe<RelayEndSetOutcome> {
    std::lock_guard lock(mutex);
    ends.push_back(key + "@" + std::to_string(ends_at_ms));
    return outcome;
  };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  const std::string ours = IdOf(0x21).ToString();
  nodes_page.Open(ours);
  Settle();
  EXPECT_TRUE(page.can_end);
  nodes_page.SetEnd();
  Settle();
  ASSERT_FALSE(pushed.empty());
  EXPECT_EQ(pushed.back(), "node_end");
  const int end_page = static_cast<int>(pushed.size());
  EXPECT_EQ(std::string(end.now.c_str()), "Now: no end date");
  ASSERT_EQ(end.choices.size(), 3u);
  EXPECT_EQ(std::string(end.choices[0].c_str()), "In 30 days · " + NodeRelayDay(kNow + 30 * kDay));
  EXPECT_FALSE(end.can_withdraw);

  nodes_page.end().Choose(0);
  Settle();
  EXPECT_EQ(ends, std::vector<std::string>{ours + "@" + std::to_string(kNow + 30 * kDay)});
  EXPECT_FALSE(std::string(end.error.c_str()).empty()) << "refused: why, in words";
  EXPECT_NE(std::find(open_pages.begin(), open_pages.end(), end_page), open_pages.end()) << "the page stays";

  outcome = RelayEndSetOutcome::kTaken;
  nodes_page.end().Choose(2);
  Settle();
  ASSERT_EQ(ends.size(), 2u);
  EXPECT_EQ(ends[1], ours + "@" + std::to_string(kNow + 90 * kDay));
  EXPECT_EQ(std::find(open_pages.begin(), open_pages.end(), end_page), open_pages.end()) << "taken: the page closes";
}

TEST_F(NodesControllerTest, AnEndDateSetIsShownAndCanBeWithdrawn) {
  std::vector<int64_t> ends;
  commands.set_end = [&](const std::string&, const int64_t ends_at_ms) -> Roe<RelayEndSetOutcome> {
    std::lock_guard lock(mutex);
    ends.push_back(ends_at_ms);
    return RelayEndSetOutcome::kTaken;
  };
  commands.offers = [](const std::string&) -> Roe<RelayOffersAnswer> {
    RelayOffersAnswer answer;
    answer.end = RelayEndNotice{.ends_at = kMarch1st2027};
    return answer;
  };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x21).ToString());
  Settle();
  nodes_page.SetEnd();
  Settle();
  EXPECT_EQ(std::string(end.now.c_str()), "Now: stops on 2027-03-01");
  ASSERT_TRUE(end.can_withdraw);
  nodes_page.end().Withdraw();
  Settle();
  EXPECT_EQ(ends, std::vector<int64_t>{0}) << "0 withdraws the notice";
}

TEST_F(NodesControllerTest, AFriendsNodeAndALinkedDeviceOfferNoEndDate) {
  commands.set_end = [](const std::string&, int64_t) -> Roe<RelayEndSetOutcome> { return RelayEndSetOutcome::kTaken; };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x22).ToString());
  Settle();
  EXPECT_FALSE(page.can_end) << "Ann's node: hers to end";
  facts.editable = false;
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x21).ToString());
  Settle();
  EXPECT_FALSE(page.can_end);
  nodes_page.SetEnd();
  Settle();
  EXPECT_TRUE(std::find(pushed.begin(), pushed.end(), "node_end") == pushed.end());
}

// Share node link: our node's link as text and a QR code on a page of its own, with Copy.
TEST_F(NodesControllerTest, ShareShowsOurNodesLinkAndItsCodeAndCopiesIt) {
  Roe<std::string> link = std::string("pp-relay-v1:eyJsaW5rIjoxfQ");
  commands.link_text = [&](const std::string&) -> Roe<std::string> { return link; };
  view.qr_display = [](const bool compact) { return pp::dude::view::QrDisplay{.css = compact ? "300dp" : "200dp"}; };
  app.compact = []() { return true; };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x21).ToString());
  Settle();
  ASSERT_TRUE(page.can_share);
  nodes_page.Share();
  Settle();
  ASSERT_FALSE(pushed.empty());
  EXPECT_EQ(pushed.back(), "node_share");
  EXPECT_EQ(std::string(share.link.c_str()), "pp-relay-v1:eyJsaW5rIjoxfQ");
  EXPECT_FALSE(std::string(share.qr_svg_rml.c_str()).empty());
  EXPECT_EQ(std::string(share.qr_size.c_str()), "300dp") << "the phone layout: page-wide";
  nodes_page.share().Copy();
  EXPECT_EQ(copied, "pp-relay-v1:eyJsaW5rIjoxfQ");

  link = Error("relay_not_listed");
  nodes_page.Share();
  Settle();
  EXPECT_TRUE(std::string(share.link.c_str()).empty());
  EXPECT_FALSE(std::string(share.error.c_str()).empty()) << "why, in words";
  copied.clear();
  nodes_page.share().Copy();
  EXPECT_TRUE(copied.empty()) << "no link: nothing to copy";

  nodes_page.Open(IdOf(0x22).ToString());
  Settle();
  EXPECT_FALSE(page.can_share) << "Ann's node: hers to share";
}

// ND003: our node's page reads its status and members each time it opens; a friend's node is never asked.
TEST_F(NodesControllerTest, OurNodesPageReadsItsStatusEachTimeItOpens) {
  std::vector<std::string> owner_reads;
  commands.owner_read = [&](const std::string& key) {
    std::lock_guard lock(mutex);
    owner_reads.push_back(key);
    RelayOwnerStatus status;
    status.checked_at = kNow;
    status.version = "11.4.0";
    return NodeOwnerFacts{.status = status,
                          .members = std::vector<RelayOwnerMember>{{.account_id = "account:dave",
                                                                    .standing = RelayMemberStanding::kMember}},
                          .names = {{"account:dave", "Dave"}}};
  };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  const std::string ours = IdOf(0x21).ToString();
  nodes_page.Open(ours);
  Settle();
  EXPECT_EQ(owner_reads, std::vector<std::string>{ours});
  ASSERT_EQ(page.status.size(), 1u);
  EXPECT_EQ(std::string(page.status[0].line.c_str()), "Version 11.4.0");
  EXPECT_TRUE(std::any_of(page.people.begin(), page.people.end(), [](const auto& person) {
    return std::string(person.name.c_str()) == "Dave";
  })) << "who joined by the link shows among the people";

  nodes_page.Open(IdOf(0x22).ToString());
  Settle();
  EXPECT_EQ(owner_reads.size(), 1u) << "Ann's node: not ours to ask";
  EXPECT_TRUE(page.status.empty());

  nodes_page.Open(ours);
  Settle();
  EXPECT_EQ(owner_reads.size(), 2u) << "pull-only: read again on each open";
}

// An older node answers relay_upgrade_required: the Status block asks the owner to update it (ND003, CS026).
TEST_F(NodesControllerTest, AnOlderNodesPageAsksToUpdateIt) {
  commands.owner_read = [](const std::string&) {
    return NodeOwnerFacts{.error = AppError::Auth(Err::Auth::RelayUpgradeRequired, "relay_upgrade_required")};
  };
  NodesController& nodes_page = Make();
  nodes_page.Refresh();
  Settle();
  nodes_page.Open(IdOf(0x21).ToString());
  Settle();
  ASSERT_EQ(page.status.size(), 1u);
  EXPECT_EQ(std::string(page.status[0].line.c_str()), "Update your node to see its status.");
  EXPECT_EQ(page.status[0].tone, StatusTone::Attention) << "the owner's to do";
  EXPECT_EQ(page.people.size(), Ours(0x21).invitees.size()) << "the people as the app knows them";
}
