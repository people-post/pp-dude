// Me → Advanced → My relays: the Add field adds an https relay's link from a paste and from its Scan, and hands a node's
// link or claim code to Me → Nodes (node-screens ND002); the delivery choice changes on the main device only; a node's
// text scanned beside Me opens Nodes' add page, and Nodes' row on Me keeps its count. The real SettingsController and
// its events on a small document bound to the settings model (a phone), the commands faked.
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

constexpr const char* kContext = "settings-my-relays-test";
constexpr const char* kNodeLink = "pp-relay-v1:eyJwIjoiUW1Ob2RlIn0";
constexpr const char* kHttpsLink = "https://relay.example.org#relay:abc";
constexpr const char* kClaimCode = "pp-node-claim-v1:eyJwZWVyX2lkIjoiUW1Ob2RlIn0";

MyRelayRowView HttpsRow(const std::string& origin) {
  return MyRelayRowView{.origin = origin, .label = origin, .state = "Registered", .state_kind = "ok"};
}

class SettingsMyRelaysTest : public testing::Test {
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

    root =
        std::filesystem::temp_directory_path() / ("pp_my_relays_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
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
    commands.session_store = [this]() -> SessionStore& { return store; };
    commands.my_relays = [this]() -> Roe<MyRelaysView> {
      std::lock_guard lock(mutex);
      return https_view;
    };
    commands.add_my_relay = [this](const std::string& text) -> Roe<void> {
      std::lock_guard lock(mutex);
      https_adds.push_back(text);
      return https_add_result;
    };
    commands.set_relay_delivery_all = [this](const bool all) -> Roe<void> {
      std::lock_guard lock(mutex);
      deliveries.push_back(all);
      return Roe<void>();
    };
    commands.scan_relay_link = [this](std::function<void(std::string)> done) { scanned = std::move(done); };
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
        "<button id=\"all\" data-event-click=\"set_my_relays_delivery('all')\">x</button>"
        "<button id=\"first\" data-event-click=\"set_my_relays_delivery('first')\">x</button>"
        "<p data-for=\"row : sections\" class=\"section\">{{row.id}}:{{row.badge}}</p>"
        "<p id=\"sp\">{{security_page}}</p>"
        "<p id=\"can_add\">{{my_relays_can_add}}</p>"
        "<p id=\"adding\">{{my_relay_adding}}</p>"
        "<p id=\"draft\">{{my_relay_draft}}</p>"
        "<p id=\"error\">{{my_relay_add_error}}</p>"
        "<p id=\"delivery\">{{my_relays_delivery}}</p>"
        "<p id=\"can_deliver\">{{my_relays_can_change_delivery}}</p>"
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
  Roe<void> https_add_result;
  std::vector<std::string> https_adds;
  std::vector<bool> deliveries;
  std::function<void(std::string)> scanned;
  std::vector<std::string> toasts;
  std::vector<std::string> questions;
  std::function<void(bool)> answer;
  std::function<void(bool, bool)> answer_with_box;
  /** What Nodes was asked (BindNodes). */
  int node_refreshes = 0;
  std::vector<std::string> node_adds_opened;
};

void BindNodes(SettingsController& settings, int& refreshes, std::vector<std::string>& opened) {
  settings.BindNodes([&refreshes]() { ++refreshes; }, [&opened](const std::string& text) { opened.push_back(text); });
}

// An https relay's link from Add relay…'s Scan is added, and the field closes.
TEST_F(SettingsMyRelaysTest, AnHttpsLinkFromTheScanIsAdded) {
  OpenMyRelays();
  Click("start_add");
  ASSERT_EQ(Text("adding"), "1");
  Click("scan");
  ASSERT_TRUE(scanned);
  scanned(kHttpsLink);
  Settle();
  EXPECT_EQ(https_adds, std::vector<std::string>{kHttpsLink});
  EXPECT_EQ(toasts, std::vector<std::string>{"Relay added"});
  EXPECT_EQ(Text("adding"), "0");
}

// ND002: a node's link or claim code in My relays' field is added on Nodes: its add page opens with it, nothing is
// added here; with no node screens bound the field says where.
TEST_F(SettingsMyRelaysTest, ANodesTextInTheFieldGoesToNodesAddPage) {
  OpenMyRelays();
  Click("start_add");
  Click("scan");
  scanned(kNodeLink);
  Settle();
  EXPECT_TRUE(https_adds.empty());
  EXPECT_EQ(Text("error"), "That's a node. Add it in Me → Nodes.") << "no node screens bound";
  EXPECT_EQ(Text("adding"), "1");

  BindNodes(settings, node_refreshes, node_adds_opened);
  Click("scan");
  scanned(kClaimCode);
  Settle();
  EXPECT_EQ(node_adds_opened, std::vector<std::string>{kClaimCode});
  EXPECT_EQ(node_refreshes, 1) << "Nodes opened: its list is read";
  EXPECT_TRUE(https_adds.empty());
  EXPECT_EQ(Text("adding"), "0") << "My relays' field closes";
  settings.BindNodes({}, {});
}

// NR009: the delivery choice is My relays'; a tap on the other choice sets it, the one already chosen sends nothing,
// and a linked device (not the main one) shows it and changes nothing.
TEST_F(SettingsMyRelaysTest, TheDeliveryChoiceChangesOnlyOnTheMainDevice) {
  OpenMyRelays();
  EXPECT_EQ(Text("delivery"), "first");
  EXPECT_EQ(Text("can_deliver"), "1");
  Click("first");
  EXPECT_TRUE(deliveries.empty()) << "already so";
  Click("all");
  EXPECT_EQ(deliveries, std::vector<bool>{true});
  EXPECT_EQ(toasts.back(), "Delivery changed");

  {
    std::lock_guard lock(mutex);
    https_view.editable = false;
    https_view.delivery_all = true;
  }
  Click("open_relays");
  EXPECT_EQ(Text("delivery"), "all");
  EXPECT_EQ(Text("can_deliver"), "0");
  Click("first");
  EXPECT_EQ(deliveries.size(), 1u) << "a linked device shows the choice and changes nothing";
}

// Me → Nodes (node-screens ND001, ND002): with the node screens bound, a node's link or claim code scanned beside Me
// opens Nodes' add page with it (Advanced or not), and Nodes reads the list as it opens; the count on Nodes' row shows
// once the sections are listed and stays when they are listed again. Without them bound the text is not taken.
TEST_F(SettingsMyRelaysTest, AScannedNodesTextOpensNodesAddAndNodesRowKeepsItsCount) {
  const auto listed = [this](const std::string& row) {
    const std::vector<std::string> rows = All(".section");
    return std::ranges::find(rows, row) != rows.end();
  };
  EXPECT_FALSE(settings.OfferNodeRelayLink(kNodeLink)) << "no node screens bound: the contact scan goes on";
  BindNodes(settings, node_refreshes, node_adds_opened);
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
  EXPECT_EQ(node_adds_opened, std::vector<std::string>{kClaimCode});
  EXPECT_EQ(node_refreshes, 1) << "Nodes opened: the list is read";
  EXPECT_TRUE(toasts.empty()) << "no Advanced note";

  settings.SetSectionBadge("nodes", 0);
  Settle();
  EXPECT_TRUE(listed("nodes:0"));
  settings.BindNodes({}, {});
}

} // namespace
} // namespace pbr
