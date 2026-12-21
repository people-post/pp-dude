// Me → My relays with Your nodes (own-node-screens on1): the one Add field sends a node's `pp-relay-v1:` link to the
// node add and anything else to the https add (ON003), from a paste and from its Scan; the field shows while either list
// has room; a node's card removes, revokes and changes the delivery through its commands, after asking; a node's link
// scanned beside Me opens the page with the link in the field. The real SettingsController and its events on a small
// document bound to the settings model (a phone), the commands faked.
#include "common/runtime/AppRuntime.h"
#include "present/settings/SettingsCommands.h"
#include "config/Config.h"
#include "config/SessionStore.h"
#include "config/UserPreferences.h"
#include "i18n/LocalizationService.h"
#include "present/settings/SettingsController.h"
#include "present/settings/SettingsHost.h"
#include "view/UserFeedback.h"
#include "view/shell/DataModelHost.h"
#include "view/UiEditSession.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>
#include <ui/paint/RenderInterface.h>
#include <ui/widgets/ElementFormControl.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <mutex>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace pbr {
namespace {

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

class QuietSystem : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return 0.0; }
};

constexpr const char* kContext = "settings-node-relays-test";
constexpr const char* kNodeLink = "pp-relay-v1:eyJwIjoiUW1Ob2RlIn0";
constexpr const char* kHttpsLink = "https://relay.example.org#relay:abc";
constexpr const char* kClaimCode = "pp-node-claim-v1:eyJwZWVyX2lkIjoiUW1Ob2RlIn0";

MyRelayRowView HttpsRow(const std::string& origin) {
  return MyRelayRowView{.origin = origin, .label = origin, .state = "Registered", .state_kind = "ok"};
}

class SettingsNodeRelaysTest : public testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize();
    while (UiEditSession::Instance().RemountBlocking()) {
      UiEditSession::Instance().EndRemount();
    }
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetRenderInterface(&render);
    ui::SetSystemInterface(&system);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {400, 800});
    ASSERT_NE(context, nullptr);

    root = std::filesystem::temp_directory_path() /
           ("pp_node_relays_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "profile");
    BootstrapResult bootstrap{};
    bootstrap.config = Config::DefaultAppConfig();
    bootstrap.config_path = (root / "config.json").string();
    bootstrap.data_dir = root.string();
    bootstrap.profile_data_dir = (root / "profile").string();
    bootstrap.profile_prefs = UserPreferences::DefaultProfile();
    store.SetUiDemo(false);
    store.Initialize(std::move(bootstrap));

    https_view.editable = true;
    https_view.can_add = true;
    https_view.relays = {HttpsRow("https://a.example.org")};
    node_view.editable = true;
    node_view.can_add = true;
    node_view.can_change_delivery = true;
    commands.session_store = [this]() -> SessionStore& { return store; };
    commands.my_relays = [this]() -> Roe<MyRelaysView> {
      std::lock_guard lock(mutex);
      return https_view;
    };
    commands.node_relays = [this]() -> Roe<NodeRelaysView> {
      std::lock_guard lock(mutex);
      return node_view;
    };
    commands.add_my_relay = [this](const std::string& text) -> Roe<void> {
      std::lock_guard lock(mutex);
      https_adds.push_back(text);
      return https_add_result;
    };
    commands.add_node_relay = [this](const std::string& text) -> Roe<void> {
      std::lock_guard lock(mutex);
      node_adds.push_back(text);
      return node_add_result;
    };
    commands.claim_node = [this](const std::string& text) -> Roe<void> {
      std::lock_guard lock(mutex);
      claims.push_back(text);
      return claim_result;
    };
    commands.remove_node_relay = [this](const std::string& relay_id) -> Roe<void> {
      std::lock_guard lock(mutex);
      removed.push_back(relay_id);
      return Roe<void>();
    };
    commands.set_relay_delivery_all = [this](const bool all) -> Roe<void> {
      std::lock_guard lock(mutex);
      deliveries.push_back(all);
      return Roe<void>();
    };
    commands.revoke_relay_invites = [this](const std::string& account_id, const bool delete_mail) -> Roe<void> {
      std::lock_guard lock(mutex);
      revoked.push_back({account_id, delete_mail});
      return Roe<void>();
    };
    commands.scan_relay_link = [this](std::function<void(std::string)> done) { scanned = std::move(done); };
    commands.choose_relay_invitees = [this](const std::string& title, const std::string& button, const std::string&,
                                            const size_t max, std::function<void(std::vector<std::string>)> done) {
      picker_words.push_back(title + " | " + button + " | " + std::to_string(max));
      if (!anyone_to_invite) {
        return false;
      }
      chosen = std::move(done);
      return true;
    };
    commands.invite_to_node_relay = [this](const std::string& account_id, const std::string& relay_id) -> Roe<void> {
      std::lock_guard lock(mutex);
      invited.push_back(account_id + "@" + relay_id);
      return invite_result;
    };
    commands.accept_relay_invite = [this](const std::string& relay_id) -> Roe<void> {
      std::lock_guard lock(mutex);
      accepted.push_back(relay_id);
      return Roe<void>();
    };
    commands.decline_relay_invite = [this](const std::string& relay_id) -> Roe<void> {
      std::lock_guard lock(mutex);
      declined.push_back(relay_id);
      return Roe<void>();
    };
    commands.node_relay_offers = [this](const std::string& relay_id) -> Roe<RelayOffersAnswer> {
      std::lock_guard lock(mutex);
      offer_reads.push_back(relay_id);
      return offers_answer;
    };
    commands.set_node_relay_offer = [this](const std::string& relay_id, const RelayOffer& terms,
                                           const std::optional<RelayPayTo>& pay_to) -> Roe<RelayOfferSetResult> {
      std::lock_guard lock(mutex);
      offers_set.push_back({relay_id, terms, pay_to});
      return offer_result;
    };
    commands.node_relay_pay = [this](const std::string& relay_id, const uint64_t periods) -> Roe<NodeRelayPayment> {
      std::lock_guard lock(mutex);
      pay_calls.push_back(relay_id + "/" + std::to_string(periods));
      return periods == 0 ? pay_status : pay_quote;
    };
    settings.BindCommands(commands);

    ports.show_toast = [this](const std::string& message, ToastDuration) { toasts.push_back(message); };
    ports.show_confirm = [this](const std::string& title, const std::string& message,
                                std::function<void(bool)> on_result, const std::string&) {
      questions.push_back(title + " | " + message);
      answer = std::move(on_result);
    };
    ports.show_confirm_with_checkbox = [this](const std::string& title, const std::string& message,
                                              const std::string& checkbox, bool,
                                              std::function<void(bool, bool)> on_result, const std::string&) {
      questions.push_back(title + " | " + message + " | " + checkbox);
      answer_with_box = std::move(on_result);
    };
    settings.BindShellFeedback(ports);
    UserFeedback::BindPorts(ports);
    ShellNavigationPorts nav;
    nav.snapshot = [this]() {
      ShellChromeSnapshot chrome;
      chrome.touch_platform = true; // a phone
      chrome.nav_tab = nav_tab;
      return chrome;
    };
    nav.select_nav_tab = [this](const NavTab tab) { nav_tab = tab; };
    settings.BindShellNavigation(std::move(nav));

    SettingsHost& host = settings;
    host.UiState().show_advanced_settings = "off";
    host.UiState().show_tester_options = "off";
    host.UiState().backend_env = "prod";
    host.PushToView(false);
    ASSERT_TRUE(settings.RegisterModel(context));
    document = context->LoadDocumentFromMemory(
        "<rml><body><div data-model=\"settings\">"
        "<button id=\"toggle_adv\" data-event-click=\"toggle_advanced_settings()\">x</button>"
        "<button id=\"sel_adv\" data-event-click=\"select_section('advanced')\">x</button>"
        "<button id=\"open_relays\" data-event-click=\"open_security_page('relays')\">x</button>"
        "<button id=\"start_add\" data-event-click=\"start_add_my_relay()\">x</button>"
        "<button id=\"add\" data-event-click=\"add_my_relay()\">x</button>"
        "<button id=\"scan\" data-event-click=\"scan_my_relay_link()\">x</button>"
        "<button id=\"remove_node\" data-event-click=\"remove_node_relay(0)\">x</button>"
        "<button id=\"revoke\" data-event-click=\"revoke_node_relay_invite(0, 0)\">x</button>"
        "<button id=\"invite\" data-event-click=\"invite_to_node_relay(0)\">x</button>"
        "<button id=\"accept\" data-event-click=\"accept_relay_invite(0)\">x</button>"
        "<button id=\"decline\" data-event-click=\"decline_relay_invite(0)\">x</button>"
        "<button id=\"price\" data-event-click=\"price_node_relay(0)\">x</button>"
        "<button id=\"pay\" data-event-click=\"pay_node_relay(0)\">x</button>"
        "<button id=\"pay_invite\" data-event-click=\"pay_relay_invite(0)\">x</button>"
        "<button id=\"review\" data-event-click=\"review_relay_offer()\">x</button>"
        "<button id=\"back\" data-event-click=\"back_relay_offer()\">x</button>"
        "<button id=\"sign\" data-event-click=\"set_relay_offer()\">x</button>"
        "<button id=\"copy\" data-event-click=\"copy_relay_pay_request()\">x</button>"
        "<input id=\"offer_price\" type=\"text\" data-value=\"relay_offer_price\"/>"
        "<input id=\"offer_network\" type=\"text\" data-value=\"relay_offer_network\"/>"
        "<input id=\"offer_account\" type=\"text\" data-value=\"relay_offer_account\"/>"
        "<p id=\"offer_open\">{{relay_offer_open}}</p>"
        "<p id=\"offer_now\">{{relay_offer_now}}</p>"
        "<p id=\"offer_reviewing\">{{relay_offer_reviewing}}</p>"
        "<p id=\"offer_review\">{{relay_offer_review}}</p>"
        "<p id=\"offer_error\">{{relay_offer_error}}</p>"
        "<p id=\"pay_open\">{{relay_pay_open}}</p>"
        "<p id=\"pay_title\">{{relay_pay_title}}</p>"
        "<p id=\"pay_price\">{{relay_pay_price}}</p>"
        "<p id=\"pay_state\">{{relay_pay_state}}</p>"
        "<p id=\"pay_request\">{{relay_pay_request}}</p>"
        "<p id=\"can_answer\">{{node_relay_invites_can_answer}}</p>"
        "<p data-for=\"invite : node_relay_invites\" class=\"pending\">{{invite.text}} · {{invite.until}}</p>"
        "<button id=\"all\" data-event-click=\"set_relay_delivery('all')\">x</button>"
        "<button id=\"first\" data-event-click=\"set_relay_delivery('first')\">x</button>"
        "<p data-for=\"row : sections\" class=\"section\">{{row.id}}:{{row.badge}}</p>"
        "<p id=\"sp\">{{security_page}}</p>"
        "<p id=\"can_add\">{{my_relays_can_add}}</p>"
        "<p id=\"adding\">{{my_relay_adding}}</p>"
        "<p id=\"draft\">{{my_relay_draft}}</p>"
        "<p id=\"error\">{{my_relay_add_error}}</p>"
        "<p id=\"nodes_shown\">{{node_relays_shown}}</p>"
        "<p id=\"delivery\">{{node_relays_delivery}}</p>"
        "<div data-for=\"node : node_relay_rows\"><p class=\"node\">{{node.label}}</p>"
        "<p data-for=\"invitee : node.invitees\" class=\"invitee\">{{invitee.text}}</p></div>"
        "</div></body></rml>");
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
  }
  void TearDown() override {
    settings.BindShellNavigation({});
    UserFeedback::BindPorts({});
    settings.BindShellFeedback({});
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
    AppRuntime::Shutdown();
    std::filesystem::remove_all(root);
  }

  void Settle() {
    for (int i = 0; i < 3; ++i) {
      AppRuntime::DrainWorkersThenUI();
      AppRuntime::RunUITasks();
      context->Update();
    }
  }
  void Click(const char* id) {
    document->GetElementById(id)->DispatchEvent(ui::EventId::Click, {});
    context->Update();
    Settle();
  }
  std::string Text(const char* id) { return document->GetElementById(id)->GetInnerRML().c_str(); }
  std::vector<std::string> All(const char* selector) {
    context->Update();
    ui::ElementList found;
    document->QuerySelectorAll(found, selector);
    std::vector<std::string> texts;
    for (ui::Element* element : found) {
      if (element->GetNumChildren() > 0 || !element->GetInnerRML().empty()) {
        texts.emplace_back(element->GetInnerRML().c_str());
      }
    }
    return texts;
  }
  /** Types into a field, as the keyboard does (its binding fills the model). */
  void Type(const char* id, const std::string& text) {
    auto* input = ui_dynamic_cast<ui::ElementFormControl*>(document->GetElementById(id));
    ASSERT_NE(input, nullptr);
    input->SetValue(text.c_str());
    input->DispatchEvent(ui::EventId::Change, {{"value", ui::Variant(ui::String(text.c_str()))}});
    context->Update();
  }
  std::string Value(const char* id) {
    return ui_dynamic_cast<ui::ElementFormControl*>(document->GetElementById(id))->GetValue().c_str();
  }
  /** Me → Advanced → My relays, as the rows open it. */
  void OpenMyRelays() {
    Click("toggle_adv"); // Advanced listed (the Help switch)
    Click("sel_adv");
    Click("open_relays");
    ASSERT_EQ(Text("sp"), "relays");
  }
  /** One of ours with one invitee, as the view model words it. */
  static NodeRelayRowView OurNode() {
    return NodeRelayRowView{.relay_id = "relay:ours",
                            .label = "Your node (abcdefgh)",
                            .state = "Registered until 2027-03-01",
                            .state_kind = "ok",
                            .reach = "Reachable",
                            .ours = true,
                            .can_remove = true,
                            .can_invite = true,
                            .can_price = true,
                            .invitees = {{.account_id = "bobaccountid",
                                          .revoke_question = "Bob can no longer get mail through your relays.",
                                          .text = "Bob · invited until 2027-03-01",
                                          .can_revoke = true}}};
  }

  NullRender render;
  QuietSystem system;
  SessionStore store;
  SettingsCommands commands;
  ShellFeedbackPorts ports;
  SettingsController settings;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  bool initialized = false;
  std::filesystem::path root;
  NavTab nav_tab = NavTab::Me;

  std::mutex mutex; // the commands run on a worker
  MyRelaysView https_view;
  NodeRelaysView node_view;
  Roe<void> https_add_result;
  Roe<void> node_add_result;
  Roe<void> claim_result;
  std::vector<std::string> claims;
  std::vector<std::string> https_adds;
  std::vector<std::string> node_adds;
  std::vector<std::string> removed;
  std::vector<bool> deliveries;
  std::vector<std::pair<std::string, bool>> revoked;
  std::function<void(std::string)> scanned;
  std::vector<std::string> toasts;
  std::vector<std::string> questions;
  std::function<void(bool)> answer;
  std::function<void(bool, bool)> answer_with_box;
  bool anyone_to_invite = true;
  std::vector<std::string> picker_words;
  std::function<void(std::vector<std::string>)> chosen;
  Roe<void> invite_result;
  std::vector<std::string> invited;
  std::vector<std::string> accepted;
  std::vector<std::string> declined;
  struct OfferSet {
    std::string relay_id;
    RelayOffer terms;
    std::optional<RelayPayTo> pay_to;
  };
  /** What `offers` answers: no offer and nothing of the relay's own (a relay from before the store) by default. */
  Roe<RelayOffersAnswer> offers_answer = RelayOffersAnswer{};
  std::vector<std::string> offer_reads;
  Roe<RelayOfferSetResult> offer_result = RelayOfferSetResult{};
  std::vector<OfferSet> offers_set;
  Roe<NodeRelayPayment> pay_status = NodeRelayPayment{};
  Roe<NodeRelayPayment> pay_quote = NodeRelayPayment{};
  std::vector<std::string> pay_calls;
};

/** A friends offer of `price` Credits a month, paid to account 4242 on pp-devnet. */
RelayOffer FriendsOffer(const uint64_t price) {
  RelayOffer offer;
  offer.retention_days = 30;
  offer.max_records = 5000;
  offer.max_bytes = 1 << 20;
  offer.price_minor = price;
  offer.ext = WithRelayPayTo({}, RelayPayTo{.network_id = "pp-devnet", .account = 4242}).value();
  return offer;
}

/** A pending quote for a month of `offer`, nothing paid, with its request. */
NodeRelayPayment PendingQuote(const RelayOffer& offer) {
  NodeRelayPayment payment;
  payment.offer = offer;
  payment.matches = true;
  payment.quote = RelayPayQuote{.state = RelayPayState::kPending,
                                .network = "pp-devnet",
                                .pay_to = 4242,
                                .amount = offer.price_minor,
                                .periods = 1,
                                .reference = "ref",
                                .expires_at = INT64_MAX};
  payment.request_text = "pp-pay-v1:the-request";
  return payment;
}

// ON003: the link's kind picks the add. A scanned node link goes to the node add, an https one to the https add; each
// says so in its own words.
TEST_F(SettingsNodeRelaysTest, TheAddFieldsScanSendsANodesLinkToTheNodeAddAndAnHttpsLinkToTheHttpsAdd) {
  OpenMyRelays();
  Click("start_add");
  ASSERT_EQ(Text("adding"), "1");
  Click("scan");
  ASSERT_TRUE(scanned);
  scanned(kNodeLink);
  Settle();
  EXPECT_EQ(node_adds, std::vector<std::string>{kNodeLink});
  EXPECT_TRUE(https_adds.empty()) << "a node's link never reaches the https add";
  EXPECT_EQ(toasts, std::vector<std::string>{"Node relay added"});
  EXPECT_EQ(Text("adding"), "0") << "added: the field closes";

  Click("start_add");
  Click("scan");
  scanned(kHttpsLink);
  Settle();
  EXPECT_EQ(https_adds, std::vector<std::string>{kHttpsLink});
  EXPECT_EQ(node_adds.size(), 1u) << "an https link never reaches the node add";
  EXPECT_EQ(toasts.back(), "Relay added");
}

// A node add's refusal is worded under the field (MyRelaysFailureText), and the field stays open to fix it.
TEST_F(SettingsNodeRelaysTest, ARefusedNodeAddIsWordedUnderTheField) {
  node_add_result = Error("relay_not_ours");
  OpenMyRelays();
  Click("start_add");
  Click("scan");
  scanned(std::string("Use my node: ") + kNodeLink); // a link inside other text is still a node's link
  Settle();
  ASSERT_EQ(node_adds.size(), 1u);
  EXPECT_EQ(Text("error"), "This relay belongs to someone else. Ask its owner to invite you.");
  EXPECT_EQ(Text("adding"), "1");
  EXPECT_TRUE(toasts.empty());
}

// An engine message that is no code (a node add that failed for another reason) shows as the general line, never raw.
TEST_F(SettingsNodeRelaysTest, ANodeAddsUnwordedFailureShowsTheGeneralLine) {
  node_add_result = Error("amp: dial timed out");
  OpenMyRelays();
  Click("start_add");
  Click("scan");
  scanned(kNodeLink);
  Settle();
  EXPECT_EQ(Text("error"), "That didn't work. Check that the node is on and reachable, then try again.");
}

// One field takes both kinds of link: it is offered while either list has room, and not when both are full.
TEST_F(SettingsNodeRelaysTest, AddRelayShowsWhileEitherListHasRoom) {
  https_view.can_add = false; // four https relays
  OpenMyRelays();
  EXPECT_EQ(Text("can_add"), "1") << "the node list has room";
  {
    std::lock_guard lock(mutex);
    node_view.can_add = false;
  }
  Click("open_relays"); // read again
  EXPECT_EQ(Text("can_add"), "0");
}

// Your nodes: a card per node; Remove asks first, naming the node, then removes it by its id.
TEST_F(SettingsNodeRelaysTest, YourNodesListsEachNodeAndRemoveAsksFirst) {
  node_view.relays = {OurNode()};
  OpenMyRelays();
  EXPECT_EQ(Text("nodes_shown"), "1");
  EXPECT_EQ(All(".node"), std::vector<std::string>{"Your node (abcdefgh)"});
  EXPECT_EQ(All(".invitee"), std::vector<std::string>{"Bob · invited until 2027-03-01"});

  Click("remove_node");
  ASSERT_EQ(questions.size(), 1u);
  EXPECT_EQ(questions[0],
            "Remove this relay? | Mail will no longer reach you through Your node (abcdefgh). Your "
            "contacts learn your new list.");
  EXPECT_TRUE(removed.empty()) << "nothing before the answer";
  answer(true);
  Settle();
  EXPECT_EQ(removed, std::vector<std::string>{"relay:ours"});
  EXPECT_EQ(toasts.back(), "Node relay removed");
}

TEST_F(SettingsNodeRelaysTest, RevokeAsksWhetherTheirWaitingMailGoesToo) {
  node_view.relays = {OurNode()};
  OpenMyRelays();
  Click("revoke");
  ASSERT_EQ(questions.size(), 1u);
  EXPECT_EQ(questions[0],
            "Revoke this invite? | Bob can no longer get mail through your relays. | Also delete their "
            "mail waiting there");
  answer_with_box(true, true);
  Settle();
  ASSERT_EQ(revoked.size(), 1u);
  EXPECT_EQ(revoked[0], std::make_pair(std::string("bobaccountid"), true));
  EXPECT_EQ(toasts.back(), "Invite revoked");
}

// The delivery choice: a tap on the other choice sets it; the one already chosen sends nothing; a linked device
// (not the main one) changes nothing.
TEST_F(SettingsNodeRelaysTest, TheDeliveryChoiceChangesOnlyOnTheMainDevice) {
  OpenMyRelays();
  EXPECT_EQ(Text("delivery"), "first");
  Click("first");
  EXPECT_TRUE(deliveries.empty()) << "already so";
  Click("all");
  EXPECT_EQ(deliveries, std::vector<bool>{true});
  EXPECT_EQ(toasts.back(), "Delivery changed");

  {
    std::lock_guard lock(mutex);
    node_view.can_change_delivery = false;
    node_view.delivery_all = true;
  }
  Click("open_relays");
  EXPECT_EQ(Text("delivery"), "all");
  Click("first");
  EXPECT_EQ(deliveries.size(), 1u) << "a linked device shows the choice and changes nothing";
}

// The Scan beside Me (ON003): a node's link opens My relays with the link in Add relay…'s field, not yet added; any
// other text is not taken; with Advanced not listed a note says where to turn it on.
TEST_F(SettingsNodeRelaysTest, ANodesLinkScannedBesideMeOpensMyRelaysWithTheLinkFilledIn) {
  EXPECT_FALSE(settings.OfferNodeRelayLink(kHttpsLink)) << "not a node's link: the contact scan goes on";
  EXPECT_TRUE(settings.OfferNodeRelayLink(kNodeLink)) << "Advanced is not listed yet";
  Settle();
  EXPECT_EQ(toasts, std::vector<std::string>{"That's a node's link. Turn on Show advanced settings in Me → Help, then "
                                             "scan it again to add it to My relays."});
  EXPECT_EQ(Text("sp"), "");

  Click("toggle_adv");
  nav_tab = NavTab::Sessions; // scanned from Chats
  EXPECT_TRUE(settings.OfferNodeRelayLink(kNodeLink));
  Settle();
  EXPECT_EQ(nav_tab, NavTab::Me);
  EXPECT_EQ(Text("sp"), "relays");
  EXPECT_EQ(Text("adding"), "1");
  EXPECT_EQ(Text("draft"), kNodeLink);
  EXPECT_TRUE(node_adds.empty()) << "the person adds it";
  Click("add");
  EXPECT_EQ(node_adds, std::vector<std::string>{kNodeLink});
}

// ON007: a new node's claim code in the same field goes to the claim, never to either add; its refusals are the claim's
// words under the field, and a claim that took says the node is set up.
TEST_F(SettingsNodeRelaysTest, AClaimCodeInTheAddFieldIsClaimedAndItsRefusalWorded) {
  claim_result = Error("node_claim_invalid_secret");
  OpenMyRelays();
  Click("start_add");
  Click("scan");
  ASSERT_TRUE(scanned);
  scanned(std::string("My node shows ") + kClaimCode);
  Settle();
  EXPECT_EQ(claims, std::vector<std::string>{std::string("My node shows ") + kClaimCode});
  EXPECT_TRUE(node_adds.empty());
  EXPECT_TRUE(https_adds.empty());
  EXPECT_EQ(Text("error"), "That claim code is old or wrong. Read the code your node shows now and try again.");
  EXPECT_EQ(Text("adding"), "1") << "the field stays open to read the code again";

  claim_result = Roe<void>();
  Click("scan");
  scanned(kClaimCode);
  Settle();
  EXPECT_EQ(claims.size(), 2u);
  EXPECT_EQ(toasts, std::vector<std::string>{"Your node is set up and added"});
  EXPECT_EQ(Text("adding"), "0");
}

// The Scan beside Me takes a claim code as it takes a node's link (ON007): My relays opens with it in the field.
TEST_F(SettingsNodeRelaysTest, AClaimCodeScannedBesideMeOpensMyRelaysWithItFilledIn) {
  EXPECT_TRUE(settings.OfferNodeRelayLink(kClaimCode));
  Settle();
  EXPECT_EQ(toasts, std::vector<std::string>{"That's a new node's claim code. Turn on Show advanced settings in Me → "
                                             "Help, then scan it again to set the node up in My relays."});
  Click("toggle_adv");
  EXPECT_TRUE(settings.OfferNodeRelayLink(kClaimCode));
  Settle();
  EXPECT_EQ(Text("sp"), "relays");
  EXPECT_EQ(Text("draft"), kClaimCode);
  EXPECT_TRUE(claims.empty()) << "the person sets it up";
  Click("add");
  EXPECT_EQ(claims, std::vector<std::string>{kClaimCode});
}

// Me → Nodes (node-screens ND001, ND002): with the node screens bound, a node's link or claim code scanned beside Me
// opens Nodes' add page with it (Advanced or not), and Nodes reads the list as it opens; the count on Nodes' row stays
// when the list of sections is made again.
TEST_F(SettingsNodeRelaysTest, WithNodesBoundAScannedNodesTextOpensNodesAddAndTheRowKeepsItsCount) {
  int refreshes = 0;
  std::vector<std::string> opened;
  settings.BindNodes([&refreshes]() { ++refreshes; }, [&opened](const std::string& text) { opened.push_back(text); });
  const auto listed = [this](const std::string& row) {
    const std::vector<std::string> rows = All(".section");
    return std::ranges::find(rows, row) != rows.end();
  };
  settings.SetSectionBadge("nodes", 2); // before the list is made: it shows when it is
  Settle();
  Click("toggle_adv"); // the sections are listed (again)
  EXPECT_TRUE(listed("nodes:2")) << testing::PrintToString(All(".section"));
  EXPECT_TRUE(listed("advanced:0"));
  settings.SetSectionBadge("nodes", 3);
  Settle();
  EXPECT_TRUE(listed("nodes:3")) << "the shown row follows";
  Click("toggle_adv"); // listed again, without Advanced
  EXPECT_TRUE(listed("nodes:3")) << "the count stays";
  EXPECT_FALSE(listed("advanced:0"));

  EXPECT_FALSE(settings.OfferNodeRelayLink(kHttpsLink)) << "not a node's text: the contact scan goes on";
  nav_tab = NavTab::Sessions; // scanned from Chats
  EXPECT_TRUE(settings.OfferNodeRelayLink(kClaimCode));
  Settle();
  EXPECT_EQ(nav_tab, NavTab::Me);
  EXPECT_EQ(opened, std::vector<std::string>{kClaimCode});
  EXPECT_EQ(refreshes, 1) << "Nodes opened: the list is read";
  EXPECT_TRUE(claims.empty()) << "the person sets it up";
  EXPECT_TRUE(toasts.empty()) << "no Advanced note";

  settings.SetSectionBadge("nodes", 0);
  Settle();
  EXPECT_TRUE(listed("nodes:0"));
  settings.BindNodes({}, {});
}

// on4 (plain): Invite… on ours opens the people picker in the page's words; each ticked person is invited to that
// relay, and the page says how many invites went.
TEST_F(SettingsNodeRelaysTest, InviteOpensThePickerAndInvitesEachChosenPersonToThatNode) {
  node_view.relays = {OurNode()};
  OpenMyRelays();
  Click("invite");
  ASSERT_EQ(picker_words.size(), 1u);
  EXPECT_EQ(picker_words[0], "Who may use your relay? | Invite | 10");
  ASSERT_TRUE(chosen);
  EXPECT_TRUE(invited.empty()) << "nothing before the picker answers";
  chosen({"annaccountid", "carlaccountid"});
  Settle();
  EXPECT_EQ(invited, (std::vector<std::string>{"annaccountid@relay:ours", "carlaccountid@relay:ours"}));
  EXPECT_EQ(toasts.back(), "2 invites sent");
}

// Nobody to invite: no empty picker, a line says so. A picker closed with nobody ticked invites nobody.
TEST_F(SettingsNodeRelaysTest, InviteWithNobodyToInviteSaysSoAndAnEmptyChoiceInvitesNobody) {
  node_view.relays = {OurNode()};
  OpenMyRelays();
  anyone_to_invite = false;
  Click("invite");
  EXPECT_FALSE(chosen);
  EXPECT_EQ(toasts.back(), "No contacts to invite yet");

  anyone_to_invite = true;
  Click("invite");
  ASSERT_TRUE(chosen);
  chosen({});
  Settle();
  EXPECT_TRUE(invited.empty());
}

// A refused invite is worded, never a raw code.
TEST_F(SettingsNodeRelaysTest, ARefusedInviteIsWorded) {
  node_view.relays = {OurNode()};
  OpenMyRelays();
  invite_result = Error("relay_list_closed");
  Click("invite");
  ASSERT_TRUE(chosen);
  chosen({"annaccountid"});
  Settle();
  EXPECT_EQ(invited.size(), 1u);
  EXPECT_EQ(std::find(toasts.begin(), toasts.end(), "Invite sent"), toasts.end()) << "no success line";
  EXPECT_EQ(std::find(toasts.begin(), toasts.end(), "relay_list_closed"), toasts.end()) << "never the raw code";
}

// A friend's relay that is not ours offers no Invite….
TEST_F(SettingsNodeRelaysTest, AFriendsRelayOffersNoInvite) {
  NodeRelayRowView friends = OurNode();
  friends.ours = false;
  friends.can_invite = false;
  node_view.relays = {friends};
  OpenMyRelays();
  Click("invite");
  EXPECT_TRUE(picker_words.empty());
}

// A waiting invite to a friend's relay: shown with whose it is and until when; Accept takes it at once (the relay is
// checked and added), Decline asks first.
TEST_F(SettingsNodeRelaysTest, AWaitingInviteIsAcceptedAtOnceAndDeclinedAfterAsking) {
  node_view.pending = {{.relay_id = "relay:anns",
                        .from_account_id = "annaccountid",
                        .text = "Ann invited you to their relay",
                        .until = "Valid until 2027-03-01"}};
  OpenMyRelays();
  EXPECT_EQ(All(".pending"), std::vector<std::string>{"Ann invited you to their relay · Valid until 2027-03-01"});
  EXPECT_EQ(Text("can_answer"), "1");

  Click("accept");
  EXPECT_EQ(accepted, std::vector<std::string>{"relay:anns"});
  EXPECT_EQ(toasts.back(), "Relay added");

  Click("decline");
  ASSERT_EQ(questions.size(), 1u);
  EXPECT_EQ(questions[0], "Decline this invite? | Ann invited you to their relay");
  EXPECT_TRUE(declined.empty()) << "nothing before the answer";
  answer(true);
  Settle();
  EXPECT_EQ(declined, std::vector<std::string>{"relay:anns"});
  EXPECT_EQ(toasts.back(), "Invite declined");
}

// A linked device shows the waiting invite and answers nothing (the main device changes the list).
TEST_F(SettingsNodeRelaysTest, ALinkedDeviceShowsAWaitingInviteAndAnswersNothing) {
  node_view.editable = false;
  node_view.pending = {{.relay_id = "relay:anns", .text = "Ann invited you to their relay", .until = "Valid"}};
  OpenMyRelays();
  EXPECT_EQ(Text("can_answer"), "0");
  Click("accept");
  Click("decline");
  EXPECT_TRUE(accepted.empty());
  EXPECT_TRUE(questions.empty());
}

// first-loop FL011: Price for friends… on ours reads its offer into the fields, shows the typed price back, and only then
// signs it: the held limits kept, pay_to beside it. Back returns to the fields with nothing sent.
TEST_F(SettingsNodeRelaysTest, PriceForFriendsShowsThePriceBackBeforeItIsSigned) {
  node_view.relays = {OurNode()};
  offers_answer = RelayOffersAnswer{.offers = {FriendsOffer(300)}};
  OpenMyRelays();
  Click("price");
  EXPECT_EQ(offer_reads, std::vector<std::string>{"relay:ours"});
  EXPECT_EQ(Text("offer_open"), "1");
  EXPECT_EQ(Text("offer_now"), "Now: 300 Credits a month");
  EXPECT_EQ(Value("offer_price"), "300");
  EXPECT_EQ(Value("offer_network"), "pp-devnet");
  EXPECT_EQ(Value("offer_account"), "4242");

  Type("offer_price", "500");
  Type("offer_account", "12 345");
  Click("review");
  EXPECT_EQ(Text("offer_reviewing"), "1");
  EXPECT_EQ(Text("offer_review"),
            "Friends pay 500 Credits a month to ledger account number 12345 on network "
            "pp-devnet. Check these against your wallet before you sign.");
  Click("back");
  EXPECT_EQ(Text("offer_reviewing"), "0");
  EXPECT_TRUE(offers_set.empty()) << "nothing signed before Sign and set";

  Click("review");
  Click("sign");
  ASSERT_EQ(offers_set.size(), 1u);
  EXPECT_EQ(offers_set[0].relay_id, "relay:ours");
  EXPECT_EQ(offers_set[0].terms.price_minor, 500u);
  EXPECT_EQ(offers_set[0].terms.retention_days, 30u) << "the held limits kept";
  ASSERT_TRUE(offers_set[0].pay_to);
  EXPECT_EQ(offers_set[0].pay_to->network_id, "pp-devnet");
  EXPECT_EQ(offers_set[0].pay_to->account, 12345u);
  EXPECT_EQ(toasts.back(), "Price set");
  EXPECT_EQ(Text("offer_open"), "0");
}

// A field typed wrong is worded before anything is signed; the relay's payment_unavailable points at the network id.
TEST_F(SettingsNodeRelaysTest, AWrongFieldAndARefusedPriceAreWorded) {
  node_view.relays = {OurNode()};
  OpenMyRelays();
  Click("price");
  EXPECT_EQ(Value("offer_price"), "") << "no offer yet: free";
  Type("offer_price", "5");
  Type("offer_network", "pp-devnet");
  Type("offer_account", "acct 42");
  Click("review");
  EXPECT_EQ(Text("offer_reviewing"), "0");
  EXPECT_EQ(Text("offer_error"), "Type the ledger account number: digits only.");

  Type("offer_account", "42");
  Click("review");
  offer_result = RelayOfferSetResult{.outcome = RelayOfferSetOutcome::kPaymentUnavailable};
  Click("sign");
  ASSERT_EQ(offers_set.size(), 1u);
  EXPECT_EQ(offers_set[0].terms.retention_days, 7u) << "a first offer states the node's defaults";
  EXPECT_NE(Text("offer_error").find("network ID is probably wrong"), std::string::npos);
  EXPECT_EQ(Text("offer_open"), "1") << "the form stays to correct it";
}

// NODE_RELAY_RECORDS.md § What the relay says of itself: the network the relay takes payments on fills the field, one
// it doesn't take is worded before anything is signed, and the offer keeps to the relay's limits.
TEST_F(SettingsNodeRelaysTest, ThePriceFormKeepsToTheNetworksAndLimitsTheRelaySays) {
  node_view.relays = {OurNode()};
  RelayOffer held = FriendsOffer(0);
  held.retention_days = 30;
  held.max_records = 5000;
  offers_answer = RelayOffersAnswer{
      .offers = {held},
      .payment_networks = {"pp-testnet"},
      .limits = RelayLimits{.grace_s = 30 * 86400,
                            .mailbox = {.retention_days = 14, .max_records = 8000, .max_bytes = 1 << 20}}};
  OpenMyRelays();
  Click("price");
  EXPECT_EQ(Value("offer_network"), "pp-testnet") << "the one network the relay reads";

  Type("offer_price", "5");
  Type("offer_network", "pp-devnet");
  Type("offer_account", "42");
  Click("review");
  EXPECT_EQ(Text("offer_error"), "Type one of the networks your relay takes payments on: pp-testnet.");

  Type("offer_network", "pp-testnet");
  Click("review");
  Click("sign");
  ASSERT_EQ(offers_set.size(), 1u);
  EXPECT_EQ(offers_set[0].terms.retention_days, 14u) << "the held 30 days lowered to the relay's 14";
  EXPECT_EQ(offers_set[0].terms.max_records, 5000u) << "the held 5000, under the relay's 8000";
}

// A refusal for limits above the relay's brings its limits: the next Sign keeps to them.
TEST_F(SettingsNodeRelaysTest, AnOfferAboveTheRelaysLimitsIsSignedAgainWithinThem) {
  node_view.relays = {OurNode()};
  offer_result = RelayOfferSetResult{
      .outcome = RelayOfferSetOutcome::kRefused,
      .limits = RelayLimits{.mailbox = {.retention_days = 3, .max_records = 100, .max_bytes = 4096}}};
  OpenMyRelays();
  Click("price");
  Click("review");
  Click("sign");
  EXPECT_NE(Text("offer_error").find("keeps less than this offer promised"), std::string::npos);
  EXPECT_EQ(Text("offer_open"), "1");

  offer_result = RelayOfferSetResult{};
  Click("review");
  Click("sign");
  ASSERT_EQ(offers_set.size(), 2u);
  EXPECT_EQ(offers_set[0].terms.retention_days, 7u) << "the node's defaults first: the relay said no limits";
  EXPECT_EQ(offers_set[1].terms.retention_days, 3u);
  EXPECT_EQ(offers_set[1].terms.max_records, 100u);
  EXPECT_EQ(offers_set[1].terms.max_bytes, 4096u);
}

// A linked device, or a friend's relay, offers no price form.
TEST_F(SettingsNodeRelaysTest, OnlyOursOnTheMainDeviceIsPriced) {
  NodeRelayRowView friends = OurNode();
  friends.ours = false;
  friends.can_price = false;
  node_view.relays = {friends};
  OpenMyRelays();
  Click("price");
  EXPECT_TRUE(offer_reads.empty());
  EXPECT_EQ(Text("offer_open"), "0");
}

// FL003: What to pay… on a friend's relay asks the status first and, with no quote yet, a quote for a month; the
// request shows as text and Copy copies it.
TEST_F(SettingsNodeRelaysTest, WhatToPayAsksForAQuoteAndShowsTheRequestAsText) {
  NodeRelayRowView friends = OurNode();
  friends.relay_id = "relay:anns";
  friends.label = "Ann's relay";
  friends.ours = false;
  friends.can_pay = true;
  node_view.relays = {friends};
  NodeRelayPayment none;
  none.offer = FriendsOffer(500);
  pay_status = none;
  pay_quote = PendingQuote(FriendsOffer(500));
  OpenMyRelays();
  Click("pay");
  EXPECT_EQ(pay_calls, (std::vector<std::string>{"relay:anns/0", "relay:anns/1"}));
  EXPECT_EQ(offer_reads, std::vector<std::string>{"relay:anns"}) << "what the relay keeps, read beside the quote";
  EXPECT_EQ(Text("pay_open"), "1");
  EXPECT_EQ(Text("pay_title"), "Ann's relay");
  EXPECT_EQ(Text("pay_price"), "500 Credits a month");
  EXPECT_EQ(Text("pay_state"), "Pay 500 Credits for 1 month.");
  EXPECT_EQ(Text("pay_request"), "pp-pay-v1:the-request");
}

// A pending quote of the current offer is shown as it is (its reference kept: no new quote); a payment seen is not
// asked again. On a waiting invite, the price shows before Accept.
TEST_F(SettingsNodeRelaysTest, APendingQuoteIsKeptAndAnInviteShowsItsPriceBeforeAccept) {
  node_view.pending = {{.relay_id = "relay:anns", .text = "Ann invited you to their relay", .until = "Valid"}};
  NodeRelayPayment seen = PendingQuote(FriendsOffer(500));
  seen.quote.seen = 500;
  seen.request_text.clear();
  pay_status = seen;
  OpenMyRelays();
  Click("pay_invite");
  EXPECT_EQ(pay_calls, std::vector<std::string>{"relay:anns/0"});
  EXPECT_EQ(Text("pay_title"), "Ann invited you to their relay");
  EXPECT_EQ(Text("pay_state"), "Paid, waiting to settle.");
  EXPECT_EQ(Text("pay_request"), "");
}

// A relay that cannot be reached, or a quote that does not match the offer, is worded: never a code, no request.
TEST_F(SettingsNodeRelaysTest, AFailedPaymentCallIsWorded) {
  NodeRelayRowView friends = OurNode();
  friends.ours = false;
  friends.can_pay = true;
  node_view.relays = {friends};
  pay_status = Error("relay_quote_mismatch");
  OpenMyRelays();
  Click("pay");
  EXPECT_EQ(Text("pay_state"),
            "The relay's quote doesn't match its owner's price, so it isn't shown. Try again later.");
  EXPECT_EQ(Text("pay_request"), "");
}

// The panels place the lines the relay says of itself (RelayPaymentModel): the price panel's networks under the network
// field while it is typed, and in both panels what the relay keeps and its end notice, a wrapping line each, each shown
// only when it says something ("" is not shown) and the card only when one does.
TEST(SettingsNodeRelaysMarkupTest, ThePanelsShowWhatTheRelaySaysALineEachAndNothingEmpty) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/views/settings_section_advanced_relays.rml");
  ASSERT_TRUE(in.good());
  std::stringstream read;
  read << in.rdbuf();
  const std::string rml = read.str();
  const auto has = [&rml](const std::string& part) { return rml.find(part) != std::string::npos; };
  EXPECT_TRUE(has("data-if=\"!relay_offer_reviewing && relay_offer_networks != ''\">{{relay_offer_networks}}</p>"));
  for (const char* panel : {"relay_offer", "relay_pay"}) {
    const std::string p = panel;
    EXPECT_TRUE(has("<div class=\"group-card\" data-if=\"" + p + "_mailbox != '' || " + p + "_store != '' || " + p +
                    "_grace != '' || " + p + "_end != ''\">"))
        << p;
    for (const char* line : {"mailbox", "store", "grace", "end"}) {
      const std::string field = p + "_" + line;
      EXPECT_TRUE(has("<div class=\"group-row group-row--static\" data-if=\"" + field + " != ''\">")) << field;
      EXPECT_TRUE(has("<span class=\"group-row-text settings-row-sentence\">{{" + field + "}}</span>")) << field;
    }
  }
}

} // namespace
} // namespace pbr
