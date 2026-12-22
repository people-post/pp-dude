// The node screens (projects/node-screens) drawn by their real views, partials and stylesheets with the real models:
// every view binds without a data error, each shows what its struct says (nothing for ""), and each button gives back
// the key, account or text its action takes.
#include "i18n/LocalizationService.h"
#include "view/ViewCatalog.h"
#include "view/nodes/NodeModels.h"
#include "view/nodes/NodeViewTypes.h"
#include "view/shell/DataModelHost.h"

#include <ui/core/Core.h>
#include <ui/base/SystemInterface.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/ElementText.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace pp::dude::view {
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

/** The library's errors and warnings: a data binding that fails says so here. */
class CapturingSystem : public ui::SystemInterface {
public:
  double GetElapsedTime() override { return 0.0; }
  bool LogMessage(ui::Log::Type type, const ui::String& message) override {
    if (type == ui::Log::LT_ERROR || type == ui::Log::LT_WARNING || type == ui::Log::LT_ASSERT) {
      messages.push_back(message);
    }
    return true;
  }
  std::vector<std::string> messages;
};

std::string Asset(const char* relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  std::erase(text, '\r'); // a Windows checkout has CRLF line ends
  return text;
}

NodeRow Row(const std::string& key, const std::string& title, const std::string& line, StatusTone tone,
            const std::string& chip = {}) {
  NodeRow row;
  row.key = key;
  row.title = title;
  row.line = line;
  row.tone = tone;
  row.chip = chip;
  row.face.letter = title.substr(0, 1);
  return row;
}

NodePerson Person(const std::string& account, const std::string& name, const std::string& line) {
  NodePerson person;
  person.account = account;
  person.name = name;
  person.line = line;
  person.face.letter = name.substr(0, 1);
  return person;
}

NodeTerms Terms() {
  NodeTerms terms;
  terms.price = "300 Credits a month";
  terms.mailbox = "Keeps messages for 7 days: up to 1000 messages, 16 MB.";
  terms.grace = "30 days' grace after paid time";
  return terms;
}

class NodePagesTest : public testing::Test {
protected:
  NodePagesTest()
      : models{
            NodesModel({.open = [this](const std::string& key) { opened.push_back(key); }, .add = [this] { ++adds; }}),
            NodePageModel({.message = [this](const std::string& a) { messaged.push_back(a); },
                           .remove_person = [this](const std::string& a) { removed_people.push_back(a); },
                           .invite = [this] { ++invites; },
                           .change_price = {},
                           .share = {},
                           .set_end = {},
                           .remove = [this] { ++removes; },
                           .answer = [this](bool join) { answers.push_back(join); },
                           .pay = [this] { ++pays; },
                           .leave = {}}),
            NodeAddModel({.submit = [this](const std::string& draft) { submitted.push_back(draft); },
                          .scan = [this] { ++scans; },
                          .price = {},
                          .invite = {}}),
            NodePriceModel({.review = [this](const NodePriceDraft& draft) { reviewed = draft; },
                            .sign = [this] { ++signs; },
                            .edit = {}}),
            PayPageModel({.copy = [this] { ++copies; }, .open_wallet = [this] { ++wallets; }}),
            NodeEndModel(
                {.choose = [this](int index) { chosen.push_back(index); }, .withdraw = [this] { ++withdraws; }}),
            NodeShareModel({.copy = [this] { ++link_copies; }})} {}

  void SetUp() override {
    ViewCatalog::ClearCache();
    ASSERT_TRUE(i18n::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    i18n::LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetSystemInterface(&system);
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext("node-pages-test", {390, 844});
    ASSERT_NE(context, nullptr);
    ASSERT_TRUE(DataModelHost::Instance().Register(
        context, kNodesDataModel, [this](ui::DataModelConstructor& ctor) { models.Bind(ctor, context); }));
  }
  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext("node-pages-test");
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
    ui::SetSystemInterface(nullptr);
    ViewCatalog::ClearCache();
  }

  /** Draws the view `key` (its partials in place, the words in English) as the only document. */
  void Load(const char* key) {
    if (document) {
      document->Close();
      context->Update();
    }
    const std::string body = i18n::LocalizationService::Instance().LocalizeText(ViewCatalog::LoadBody(key));
    ASSERT_FALSE(body.empty()) << key;
    ASSERT_EQ(body.find("{{include:"), std::string::npos) << key;
    // A settings section is a fragment mounted into the settings page: give it the model the page has.
    const std::string rml = "<rml><head><style>" + Asset("themes/components.rcss") + Asset("themes/colors-light.rcss") +
                            "</style></head><body><div data-model=\"settings\">" + body + "</div></body></rml>";
    system.messages.clear();
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    Frames();
  }
  void Frames() {
    for (int i = 0; i < 3; ++i) {
      context->Update();
    }
  }
  /**
   * Data errors only: no font is loaded (text measuring warns), and a document from memory has no folder to find the
   * icons' SVG files from. Neither is this test's subject.
   */
  std::vector<std::string> DataErrors() const {
    std::vector<std::string> out;
    for (const std::string& message : system.messages) {
      if (message.find("font") == std::string::npos && message.find("Font") == std::string::npos &&
          message.find("Could not load SVG file") == std::string::npos) {
        out.push_back(message);
      }
    }
    return out;
  }
  /** The shown elements whose shown text (without markup) contains `text`. */
  std::vector<ui::Element*> ShownWithText(const std::string& text, const char* tag = nullptr) {
    std::vector<ui::Element*> out;
    Walk(document, [&](ui::Element* element) {
      if (tag && element->GetTagName() != tag) {
        return;
      }
      if (element->IsVisible(true) && Text(element).find(text) != std::string::npos) {
        out.push_back(element);
      }
    });
    return out;
  }
  /** The one shown button with `text`, or null. */
  ui::Element* Button(const std::string& text) {
    const std::vector<ui::Element*> found = ShownWithText(text, "button");
    return found.size() == 1 ? found[0] : nullptr;
  }
  bool Shows(const std::string& text) { return !ShownWithText(text).empty(); }
  void Click(const std::string& text) {
    ui::Element* button = Button(text);
    ASSERT_NE(button, nullptr) << "one shown button: " << text;
    button->Click();
    Frames();
  }
  std::vector<ui::Element*> ShownByClass(const char* cls) {
    ui::ElementList found;
    document->GetElementsByClassName(found, cls);
    std::vector<ui::Element*> out;
    for (ui::Element* element : found) {
      if (element->IsVisible(true)) {
        out.push_back(element);
      }
    }
    return out;
  }

  /** The shown state line (a row's, a person's or a Status line) that says `words` has its dot in `tone`. */
  bool LineInTone(const std::string& words, const char* tone) {
    for (ui::Element* line : ShownByClass("node-line")) {
      std::string said = Text(line);
      said.erase(said.find_last_not_of(" \r\n") + 1); // the markup's line break after the words (CRLF on Windows)
      if (said == words) {
        return line->GetNumChildren() > 0 && line->GetChild(0)->IsClassSet("node-dot") &&
               line->GetChild(0)->IsClassSet(tone);
      }
    }
    return false;
  }

  /** The words of the shown text under `element`. */
  static std::string Text(ui::Element* element) {
    std::string out;
    Walk(element, [&out](ui::Element* e) {
      if (const auto* text = dynamic_cast<ui::ElementText*>(e); text && e->IsVisible(true)) {
        out += text->GetText();
      }
    });
    return out;
  }
  template <typename F>
  static void Walk(ui::Element* element, const F& visit) {
    visit(element);
    for (int i = 0; i < element->GetNumChildren(); ++i) {
      Walk(element->GetChild(i), visit);
    }
  }

  CapturingSystem system;
  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;

  std::vector<std::string> opened;
  int adds = 0;
  std::vector<std::string> messaged;
  std::vector<std::string> removed_people;
  int invites = 0;
  int removes = 0;
  std::vector<bool> answers;
  int pays = 0;
  std::vector<std::string> submitted;
  int scans = 0;
  std::optional<NodePriceDraft> reviewed;
  int signs = 0;
  int copies = 0;
  int wallets = 0;
  std::vector<int> chosen;
  int withdraws = 0;
  int link_copies = 0;
  NodeModels models;
};

NodePageShown OwnerPage() {
  NodePageShown page;
  page.role = NodeRole::Owner;
  page.head = Row("relay-home", "Home node", "Answering · 2 people", StatusTone::Ok);
  page.head.face.node_glyph = true;
  page.terms = Terms();
  page.people = {Person("acct-ann", "Ann", "Joined · invite until 2027-03-20"),
                 Person("acct-leo", "Leo", "Invited · waiting for them to join")};
  page.people[0].can_message = true;
  page.people[0].can_remove = true;
  page.people[1].tone = StatusTone::Pending;
  page.people[1].can_remove = true;
  page.can_invite = true;
  page.can_price = true;
  page.can_remove = true;
  return page;
}

TEST_F(NodePagesTest, EveryNodeViewBindsWithoutADataError) {
  NodesShown nodes;
  nodes.shown = true;
  nodes.mine = {Row("relay-home", "Home node", "Answering · 3 people", StatusTone::Ok)};
  nodes.used = {Row("relay-ann", "Ann's node", "Paid until 2027-01-18", StatusTone::Ok)};
  nodes.can_add = true;
  models.nodes.Show(nodes);
  NodePageShown friend_page;
  friend_page.role = NodeRole::Friend;
  friend_page.owner = Person("acct-ann", "Ann", "Owner");
  models.page.Show(friend_page);
  NodeAddShown add;
  add.stage = NodeAddStage::Done;
  add.added = Row("relay-home", "Home node", "Answering", StatusTone::Ok);
  models.add.Show(add);
  NodePriceShown price;
  price.terms = Terms();
  models.price.Show(price);
  PayRequestView pay;
  pay.amount = "500 Credits";
  pay.request = "pp-pay-v1:eyJ…";
  models.pay.Show(pay);
  NodeEndShown end;
  end.now = "Now: no end date";
  end.choices = {"In 30 days · 2027-01-20"};
  models.end.Show(end);
  NodeShareShown share;
  share.link = "pp-relay-v1:eyJ";
  models.share.Show(share);
  for (const char* key :
       {"settings_section_nodes", kNodePageKey, kNodeAddKey, kNodePriceKey, kNodePayKey, kNodeEndKey, kNodeShareKey}) {
    SCOPED_TRACE(key);
    Load(key);
    EXPECT_EQ(DataErrors(), std::vector<std::string>{});
  }
  models.page.Show(OwnerPage());
  Load(kNodePageKey);
  EXPECT_EQ(DataErrors(), std::vector<std::string>{}) << "the owner's sections too";
}

TEST_F(NodePagesTest, NodesListsOursAndTheFriendsAndARowOpensItsNodeByKey) {
  NodesShown nodes;
  nodes.shown = true;
  nodes.mine = {Row("relay-home", "Home node", "Answering · 3 people", StatusTone::Ok)};
  nodes.used = {Row("relay-ann", "Ann's node", "Paid until 2027-01-18", StatusTone::Ok),
                Row("relay-tom", "Tom's node", "Invited you · until 2027-01-03", StatusTone::Attention, "Answer")};
  nodes.can_add = true;
  models.nodes.Show(nodes);
  Load("settings_section_nodes");
  EXPECT_TRUE(Shows("My nodes"));
  EXPECT_TRUE(Shows("Nodes I use"));
  EXPECT_FALSE(Shows("Reading your nodes"));

  // The chip in its tone; the line's dot in the row's tone.
  const std::vector<ui::Element*> chips = ShownByClass("node-chip");
  ASSERT_EQ(chips.size(), 1u);
  EXPECT_EQ(Text(chips[0]), "Answer");
  EXPECT_TRUE(chips[0]->IsClassSet("tone-attention"));
  const std::vector<ui::Element*> dots = ShownByClass("node-dot");
  ASSERT_EQ(dots.size(), 3u);
  EXPECT_TRUE(dots[0]->IsClassSet("tone-ok"));
  EXPECT_TRUE(dots[2]->IsClassSet("tone-attention"));

  Click("Tom's node");
  Click("Home node");
  EXPECT_EQ(opened, (std::vector<std::string>{"relay-tom", "relay-home"}));
  Click("Add a node…");
  EXPECT_EQ(adds, 1);

  nodes.can_add = false; // a linked device
  models.nodes.Show(nodes);
  Frames();
  EXPECT_EQ(Button("Add a node…"), nullptr);
}

TEST_F(NodePagesTest, NodesSaysItIsReadingAndThatThereAreNoneYet) {
  models.nodes.Show(NodesShown{});
  Load("settings_section_nodes");
  EXPECT_TRUE(Shows("Reading your nodes"));
  EXPECT_FALSE(Shows("You don't use a node yet"));

  NodesShown none;
  none.shown = true;
  none.note = "Your node's key has no backup.";
  models.nodes.Show(none);
  Frames();
  EXPECT_FALSE(Shows("Reading your nodes"));
  EXPECT_TRUE(Shows("You don't use a node yet"));
  EXPECT_TRUE(Shows("Your node's key has no backup."));
  EXPECT_TRUE(ShownByClass("node-chip").empty()) << "no chip with no words";
}

TEST_F(NodePagesTest, OurNodesPageGivesBackThePersonsAccountAndHidesItsButtonsOnALinkedDevice) {
  models.page.Show(OwnerPage());
  Load(kNodePageKey);
  EXPECT_TRUE(Shows("People"));
  EXPECT_TRUE(Shows("300 Credits a month"));
  EXPECT_FALSE(Shows("Status")) << "no status lines before the node's status call";
  EXPECT_EQ(Button("Not now"), nullptr) << "the friend's part";

  Click("Message"); // only Ann's can be messaged
  EXPECT_EQ(messaged, std::vector<std::string>{"acct-ann"});
  std::vector<ui::Element*> remove = ShownWithText("Remove access", "button");
  ASSERT_EQ(remove.size(), 2u);
  remove[1]->Click();
  Frames();
  EXPECT_EQ(removed_people, std::vector<std::string>{"acct-leo"});
  Click("Invite a contact…");
  Click("Remove this node");
  EXPECT_EQ(invites, 1);
  EXPECT_EQ(removes, 1);
  EXPECT_EQ(Button("Share node link"), nullptr) << "not offered";

  // A linked device: present clears what changes the node (NodePageFor); Message stays, and the note shows.
  NodePageShown page = OwnerPage();
  page.status = {{.line = "Version 11.4.0 · update due", .tone = StatusTone::Attention},
                 {.line = "Up 12 days", .tone = StatusTone::Quiet},
                 {.line = "Storage: 10 GB of 10 GB · full", .tone = StatusTone::Problem}};
  page.read_only = true;
  page.can_invite = page.can_price = page.can_remove = false;
  for (NodePerson& person : page.people) {
    person.can_remove = false;
  }
  models.page.Show(page);
  Frames();
  EXPECT_TRUE(Shows("Status"));
  EXPECT_TRUE(Shows("Up 12 days"));
  // Each line in its tone: the dot before its words.
  EXPECT_TRUE(LineInTone("Version 11.4.0 · update due", "tone-attention"));
  EXPECT_TRUE(LineInTone("Up 12 days", "tone-quiet"));
  EXPECT_TRUE(LineInTone("Storage: 10 GB of 10 GB · full", "tone-problem"));
  EXPECT_EQ(Button("Invite a contact…"), nullptr);
  EXPECT_EQ(Button("Remove this node"), nullptr);
  EXPECT_EQ(Button("Change the price…"), nullptr);
  EXPECT_TRUE(ShownWithText("Remove access", "button").empty());
  EXPECT_TRUE(Shows("Change this on your main device."));
  Click("Message");
  EXPECT_EQ(messaged, (std::vector<std::string>{"acct-ann", "acct-ann"})) << "messaging changes nothing";

  models.page.Show(OwnerPage());
  models.page.SetBusy(true);
  Frames();
  EXPECT_EQ(Button("Invite a contact…"), nullptr) << "the buttons wait";
  EXPECT_TRUE(Shows("Asking the node…"));
}

TEST_F(NodePagesTest, AFriendsNodeAnswersTheInviteAndPays) {
  NodePageShown page;
  page.role = NodeRole::Friend;
  page.head = Row("relay-tom", "Tom's node", "Invited you · until 2027-01-03", StatusTone::Attention, "Answer");
  page.terms = Terms();
  page.owner = Person("acct-tom", "Tom", "Owner");
  page.owner.can_message = true;
  page.you_line = "Invited you. Not joined yet.";
  page.you_tone = StatusTone::Attention;
  page.can_answer = true;
  page.can_pay = true;
  models.page.Show(page);
  Load(kNodePageKey);
  EXPECT_TRUE(Shows("Invited you. Not joined yet."));
  EXPECT_FALSE(Shows("People")) << "the owner's part";
  Click("Not now");
  Click("Join");
  EXPECT_EQ(answers, (std::vector<bool>{false, true}));
  Click("Pay…");
  EXPECT_EQ(pays, 1);
  Click("Message");
  EXPECT_EQ(messaged, std::vector<std::string>{"acct-tom"});
  EXPECT_EQ(Button("Leave this node"), nullptr) << "not offered";
}

// ND005: a linked device keeps Pay on a friend's node; only what changes the node goes (Join, Leave).
TEST_F(NodePagesTest, ALinkedDeviceStillPaysForAFriendsNode) {
  NodePageShown page;
  page.role = NodeRole::Friend;
  page.head = Row("relay-ann", "Ann's node", "Paid time has ended", StatusTone::Attention, "Payment due");
  page.owner = Person("acct-ann", "Ann", "Owner");
  page.you_line = "Paid time has ended";
  page.read_only = true;
  page.can_pay = true;
  models.page.Show(page);
  Load(kNodePageKey);
  EXPECT_TRUE(Shows("Change this on your main device."));
  EXPECT_EQ(Button("Leave this node"), nullptr);
  EXPECT_EQ(Button("Join"), nullptr);
  Click("Pay…");
  EXPECT_EQ(pays, 1);
}

TEST_F(NodePagesTest, AddGivesBackWhatTheFieldHoldsAndShowsTheAddedNode) {
  NodeAddShown add;
  add.can_scan = true;
  models.add.Show(add);
  Load(kNodeAddKey);
  Click("Add");
  EXPECT_TRUE(submitted.empty()) << "nothing typed";
  add.draft = "pp-relay-v1:eyJ";
  models.add.Show(add);
  Frames();
  Click("Add");
  EXPECT_EQ(submitted, std::vector<std::string>{"pp-relay-v1:eyJ"});
  Click("Scan QR code");
  EXPECT_EQ(scans, 1);

  add.stage = NodeAddStage::Claiming;
  models.add.Show(add);
  Frames();
  EXPECT_TRUE(Shows("Claiming the node…"));
  EXPECT_EQ(Button("Add"), nullptr);

  add.stage = NodeAddStage::Done;
  add.added = Row("relay-home", "Home node", "Answering", StatusTone::Ok);
  add.can_price = true;
  models.add.Show(add);
  Frames();
  EXPECT_TRUE(Shows("Home node"));
  EXPECT_NE(Button("Price for friends…"), nullptr);
  EXPECT_EQ(Button("Invite a contact…"), nullptr);
}

TEST_F(NodePagesTest, PriceReviewsTheThreeFieldsThenSigns) {
  NodePriceShown price;
  price.now = "Now: Free for friends";
  price.price = "300";
  price.network = "pp-test-3";
  price.account = "1204553";
  price.terms = Terms();
  models.price.Show(price);
  Load(kNodePriceKey);
  EXPECT_TRUE(Shows("Now: Free for friends"));
  EXPECT_EQ(Button("Sign and set"), nullptr);
  Click("Review");
  ASSERT_TRUE(reviewed.has_value());
  EXPECT_EQ(reviewed->price, "300");
  EXPECT_EQ(reviewed->network, "pp-test-3");
  EXPECT_EQ(reviewed->account, "1204553");

  price.reviewing = true;
  price.review = "Friends pay 300 Credits a month to account 1204553 on pp-test-3.";
  models.price.Show(price);
  Frames();
  EXPECT_TRUE(Shows("Friends pay 300 Credits"));
  Click("Sign and set");
  EXPECT_EQ(signs, 1);

  price.busy = true;
  models.price.Show(price);
  Frames();
  EXPECT_EQ(Button("Sign and set"), nullptr) << "the buttons wait";
}

TEST_F(NodePagesTest, PayCopiesTheRequestAndOpensTheWalletOnlyWhereOneTakesIt) {
  PayRequestView pay;
  pay.amount = "500 Credits";
  pay.for_line = "Tom's node · 1 month · plus the network fee";
  pay.account = "To account 1204553";
  pay.network = "Network pp-test-3";
  pay.before = "Pay before 2027-01-03";
  pay.request = "pp-pay-v1:eyJuZXR3b3JrIjoicHAtdGVzdC0zIn0";
  pay.state = "Waiting for payment";
  models.pay.Show(pay);
  Load(kNodePayKey);
  EXPECT_TRUE(Shows("500 Credits"));
  EXPECT_TRUE(Shows("pp-pay-v1:eyJuZXR3b3JrIjoicHAtdGVzdC0zIn0"));
  const std::vector<ui::Element*> dots = ShownByClass("node-dot");
  ASSERT_EQ(dots.size(), 1u);
  EXPECT_TRUE(dots[0]->IsClassSet("tone-pending"));
  Click("Copy payment request");
  EXPECT_EQ(copies, 1);
  EXPECT_EQ(Button("Open wallet"), nullptr);

  pay.can_open_wallet = true;
  models.pay.Show(pay);
  Frames();
  Click("Open wallet");
  EXPECT_EQ(wallets, 1);

  pay.request = "";
  pay.state = "Payment seen · yours until 2027-01-21";
  pay.tone = StatusTone::Ok;
  models.pay.Show(pay);
  Frames();
  EXPECT_EQ(Button("Copy payment request"), nullptr) << "nothing owed";
  EXPECT_TRUE(Shows("Payment seen"));
}

// ND007: a date is picked by its place in the list; "Keep it running" only while a date is set; busy hides both.
TEST_F(NodePagesTest, EndDateGivesBackThePickedDatesPlaceAndWithdrawsOnlyASetDate) {
  NodeEndShown end;
  end.now = "Now: no end date";
  end.choices = {"In 30 days · 2027-01-20", "In 60 days · 2027-02-19", "In 90 days · 2027-03-21"};
  end.note = "The people who use your node see the date in their app.";
  models.end.Show(end);
  Load(kNodeEndKey);
  EXPECT_TRUE(Shows("Now: no end date"));
  EXPECT_TRUE(Shows("Pick a date"));
  EXPECT_TRUE(Shows("see the date in their app"));
  EXPECT_EQ(Button("Keep it running"), nullptr) << "no date set";
  Click("In 60 days");
  Click("In 30 days");
  EXPECT_EQ(chosen, (std::vector<int>{1, 0}));

  end.now = "Now: stops on 2027-01-20";
  end.can_withdraw = true;
  models.end.Show(end);
  Frames();
  Click("Keep it running");
  EXPECT_EQ(withdraws, 1);

  end.busy = true;
  models.end.Show(end);
  Frames();
  EXPECT_EQ(Button("Keep it running"), nullptr) << "the buttons wait";
  EXPECT_EQ(Button("In 30 days"), nullptr);
  EXPECT_TRUE(Shows("Asking the node…"));

  end = NodeEndShown{};
  end.error = "Your node refused this date.";
  models.end.Show(end);
  Frames();
  EXPECT_FALSE(Shows("Pick a date")) << "no dates, no head";
  EXPECT_TRUE(Shows("Your node refused this date."));
}

// Share node link: the link as a code and as text, Copy only with a link; while it is read, or when that failed, neither.
TEST_F(NodePagesTest, ShareShowsTheLinkAsCodeAndTextAndCopiesOnlyALink) {
  NodeShareShown share;
  share.busy = true;
  models.share.Show(share);
  Load(kNodeShareKey);
  EXPECT_TRUE(Shows("Getting the link…"));
  EXPECT_EQ(Button("Copy link"), nullptr);

  share.busy = false;
  share.link = "pp-relay-v1:eyJub2RlIjoiaG9tZSJ9";
  share.qr_svg_rml = "<rect x=\"0\" y=\"0\" width=\"100\" height=\"100\"/>";
  share.qr_size = "240dp";
  models.share.Show(share);
  Frames();
  EXPECT_FALSE(Shows("Getting the link…"));
  EXPECT_TRUE(Shows("pp-relay-v1:eyJub2RlIjoiaG9tZSJ9"));
  EXPECT_TRUE(Shows("Your node's link"));
  EXPECT_TRUE(Shows("scan it on another device"));
  const std::vector<ui::Element*> codes = ShownByClass("qr-code");
  ASSERT_EQ(codes.size(), 1u);
  EXPECT_NE(codes[0]->GetInnerRML().find("<rect"), std::string::npos) << "the code's markup is drawn in";
  Click("Copy link");
  EXPECT_EQ(link_copies, 1);

  // The size present asks for: the window's, page-wide on a phone.
  EXPECT_EQ(models.share.QrSide(false).css, "200dp");
  EXPECT_GT(models.share.QrSide(true).side_dp, 200);

  share = NodeShareShown{};
  share.error = "The node can't be reached.";
  models.share.Show(share);
  Frames();
  EXPECT_TRUE(Shows("The node can't be reached."));
  EXPECT_EQ(Button("Copy link"), nullptr);
  EXPECT_TRUE(ShownByClass("qr-code").empty());
}

} // namespace
} // namespace pp::dude::view
