// Help → Open-source licences: a row opens its licence on a document page of its own (open_document), pushed like any
// page, so its back and its swipe are the stack's. The list stays the settings page it was; no local back of its own
// (the "settings_licence" step that swapped the text in over the list is gone).
#include "common/runtime/AppRuntime.h"
#include "config/Config.h"
#include "config/SessionStore.h"
#include "config/UserPreferences.h"
#include "i18n/LocalizationService.h"
#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsController.h"
#include "view/shell/DataModelHost.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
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

constexpr const char* kContext = "settings-licences-page-test";

std::string ReadAsset(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

class SettingsLicencesPageTest : public testing::Test {
protected:
  void SetUp() override {
    AppRuntime::Initialize();
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    ui::SetRenderInterface(&render_);
    ui::SetSystemInterface(&system_);
    initialized_ = ui::Initialise();
    ASSERT_TRUE(initialized_);
    context_ = ui::CreateContext(kContext, {400, 800});
    ASSERT_NE(context_, nullptr);

    root_ = std::filesystem::temp_directory_path() /
            ("pp_licences_page_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::remove_all(root_);
    std::filesystem::create_directories(root_ / "profile");
    BootstrapResult bootstrap{};
    bootstrap.config = Config::DefaultAppConfig();
    bootstrap.config_path = (root_ / "config.json").string();
    bootstrap.data_dir = root_.string();
    bootstrap.profile_data_dir = (root_ / "profile").string();
    bootstrap.profile_prefs = UserPreferences::DefaultProfile();
    bootstrap.profile_prefs.pin_is_default = false;
    store_.SetUiDemo(false);
    store_.Initialize(std::move(bootstrap));

    SettingsCommands commands;
    commands.session_store = [this]() -> SessionStore& { return store_; };
    commands.open_document = [this](Document document) { opened_.push_back(std::move(document)); };
    settings_.BindCommands(commands);
    ShellNavigationPorts nav;
    nav.snapshot = []() {
      ShellChromeSnapshot chrome;
      chrome.nav_tab = NavTab::Me;
      return chrome;
    };
    nav.push_local_back = [this](const std::string& id, std::function<void()>) { local_backs_.push_back(id); };
    settings_.BindShellNavigation(std::move(nav));
    SettingsHost& host = settings_;
    host.UiState().show_advanced_settings = "off";
    host.UiState().show_tester_options = "off";
    host.PushToView(false);
    ASSERT_TRUE(settings_.RegisterModel(context_));
    document_ = context_->LoadDocumentFromMemory(
        "<rml><body><div data-model=\"settings\">"
        "<button id=\"toggle_adv\" data-event-click=\"toggle_advanced_settings()\">x</button>"
        "<button id=\"help\" data-event-click=\"select_section('help')\">x</button>"
        "<button id=\"licences\" data-event-click=\"open_security_page('licences')\">x</button>"
        "<button id=\"first\" data-event-click=\"open_licence(0)\">x</button>"
        "<button id=\"none\" data-event-click=\"open_licence(100000)\">x</button>"
        "<button id=\"terms\" data-event-click=\"open_terms()\">x</button>"
        "<button id=\"privacy\" data-event-click=\"open_privacy_policy()\">x</button>"
        "<p id=\"page\">{{security_page}}</p>"
        "</div></body></rml>");
    ASSERT_NE(document_, nullptr);
    document_->Show();
    context_->Update();
    Click("toggle_adv"); // builds the section list (as the recovery phrase tests do)
    Click("help");       // Help, as a phone opens it
  }

  void TearDown() override {
    settings_.BindShellNavigation({});
    DataModelHost::Instance().Clear();
    if (context_) {
      ui::RemoveContext(kContext);
    }
    if (initialized_) {
      ui::Shutdown();
    }
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
    AppRuntime::Shutdown();
    std::filesystem::remove_all(root_);
  }

  void Settle() {
    AppRuntime::DrainWorkersThenUI();
    AppRuntime::RunUITasks();
    context_->Update();
    AppRuntime::RunUITasks();
    context_->Update();
  }

  void Click(const char* id) {
    document_->GetElementById(id)->DispatchEvent(ui::EventId::Click, {});
    context_->Update();
    Settle();
  }

  NullRender render_;
  QuietSystem system_;
  bool initialized_ = false;
  ui::Context* context_ = nullptr;
  ui::ElementDocument* document_ = nullptr;
  std::filesystem::path root_;
  SessionStore store_;
  SettingsController settings_;
  std::vector<Document> opened_;
  std::vector<std::string> local_backs_;
};

TEST_F(SettingsLicencesPageTest, ALicenceOpensOnADocumentPageOfItsOwn) {
  Click("licences");
  ASSERT_EQ(std::string(document_->GetElementById("page")->GetInnerRML().c_str()), "licences");
  Click("first");
  if (opened_.empty()) {
    GTEST_SKIP() << "this build has no licences file (cmake/ThirdPartyNotices.cmake)";
  }
  ASSERT_EQ(opened_.size(), 1u);
  EXPECT_FALSE(opened_[0].title.empty()) << "titled with the component's name";
  EXPECT_EQ(opened_[0].format, DocumentFormat::Markdown);
  EXPECT_FALSE(opened_[0].bytes.empty());
  EXPECT_EQ(std::count(local_backs_.begin(), local_backs_.end(), "settings_subpage"), 1) << "the list's own step";
  EXPECT_EQ(std::count(local_backs_.begin(), local_backs_.end(), "settings_licence"), 0) << "the licence is a page";
  EXPECT_EQ(settings_.SectionTitle("settings_subpage"), "Open-source licences") << "the list keeps its title";
  EXPECT_EQ(std::string(document_->GetElementById("page")->GetInnerRML().c_str()), "licences") << "the list stays";
  Click("none");
  EXPECT_EQ(opened_.size(), 1u) << "no such row: nothing opens";
}

TEST_F(SettingsLicencesPageTest, TheTermsAndThePrivacyPolicyOpenAsDocumentPagesToo) {
  Click("terms");
  Click("privacy");
  ASSERT_EQ(opened_.size(), 2u) << "no \"coming soon\" note: each opens a page";
  EXPECT_EQ(opened_[0].title, "Terms of Use");
  EXPECT_EQ(opened_[1].title, "Privacy Policy");
  for (const Document& text : opened_) {
    EXPECT_EQ(text.format, DocumentFormat::Markdown) << text.title;
    EXPECT_NE(text.bytes.find("# " + text.title), std::string::npos) << "the shipped file, " << text.title;
  }
}

TEST(SettingsLicencesMarkupTest, TheListNoLongerShowsATextInPlace) {
  const std::string rml = ReadAsset("views/settings_subpages.rml");
  const size_t page = rml.find("data-if=\"security_page == 'licences'\"");
  ASSERT_NE(page, std::string::npos);
  EXPECT_NE(rml.find("data-event-click=\"open_licence(row_index)\"", page), std::string::npos);
  for (const char* gone : {"licence_open", "licence_paragraphs", "licence-top", "licence-text"}) {
    EXPECT_EQ(rml.find(gone), std::string::npos) << gone;
  }
}

} // namespace
} // namespace pbr
