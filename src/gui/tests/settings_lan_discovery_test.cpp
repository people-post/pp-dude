// Me → Advanced → "Connect directly on the same Wi-Fi": the row is greyed and does nothing until there is an account
// (its system prompt must not come up during account setup), and a switch that could not be saved stays as it was.
#include "present/settings/SettingsCommands.h"
#include "config/SessionStore.h"
#include "i18n/LocalizationService.h"
#include "present/settings/SettingsController.h"
#include "present/settings/SettingsHost.h"
#include "view/shell/DataModelHost.h"

#include <ui/base/SystemInterface.h>
#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include <ui/paint/RenderInterface.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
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

constexpr const char* kContext = "settings-lan-discovery-test";

class SettingsLanDiscoveryTest : public testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en"); // another test may have left it in Chinese
    ui::SetRenderInterface(&render);
    ui::SetSystemInterface(&system);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    context = ui::CreateContext(kContext, {400, 800});
    ASSERT_NE(context, nullptr);
    commands.session_store = [this]() -> SessionStore& { return store; };
    commands.set_lan_discovery = [this](const bool enabled) {
      asked.push_back(enabled);
      return command_succeeds;
    };
    commands.probe_local_network = [this](std::function<void(LocalNetworkAccess)> done) {
      ++probes;
      probe_done = std::move(done);
    };
    commands.open_app_settings = [this]() {
      ++settings_opened;
      return true;
    };
    ShellFeedbackPorts feedback;
    feedback.show_confirm_labeled = [this](const std::string& title, const std::string& message,
                                           std::function<void(bool)> on_result, const std::string& ok_label,
                                           const std::string& cancel_label) {
      dialogs.push_back({title, message, ok_label, cancel_label});
      dialog_result = std::move(on_result);
    };
    settings.BindShellFeedback(feedback);
    settings.BindCommands(commands);
    ASSERT_TRUE(settings.RegisterModel(context));
    document = context->LoadDocumentFromMemory(
        "<rml><body><div data-model=\"settings\">"
        "<button id=\"lan\" data-event-click=\"toggle_lan_discovery()\">x</button></div></body></rml>");
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
  }
  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext(kContext);
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetSystemInterface(nullptr);
    ui::SetRenderInterface(nullptr);
  }

  SettingsHost& host() { return settings; }
  void Page(const std::string& registered, const std::string& lan) {
    host().UiState().profile_registered = registered;
    host().UiState().lan_discovery = lan;
    host().PushToView(false);
  }
  std::string Tap() {
    document->GetElementById("lan")->DispatchEvent(ui::EventId::Click, {});
    context->Update();
    host().PullFromView();
    return host().UiState().lan_discovery;
  }

  NullRender render;
  QuietSystem system;
  SessionStore store;
  SettingsCommands commands;
  SettingsController settings;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  bool initialized = false;
  bool command_succeeds = true;
  std::vector<bool> asked;
  int probes = 0;
  int settings_opened = 0;
  std::function<void(LocalNetworkAccess)> probe_done;
  struct Dialog {
    std::string title, message, ok_label, cancel_label;
  };
  std::vector<Dialog> dialogs;
  std::function<void(bool)> dialog_result;
  /** The system's answer to the probe the last tap (or foreground) started. */
  void Answer(const LocalNetworkAccess access) {
    ASSERT_TRUE(probe_done);
    auto done = std::move(probe_done);
    probe_done = nullptr;
    done(access);
    context->Update();
    host().PullFromView();
  }
};

TEST_F(SettingsLanDiscoveryTest, WhileUnregisteredTheRowDoesNothingAndAsksNothing) {
  Page("no", "off");
  EXPECT_EQ(Tap(), "off");
  EXPECT_TRUE(asked.empty()) << "no prompt, no save, no discovery";
}

TEST_F(SettingsLanDiscoveryTest, ARegisteredAccountTurnsItOnAndOff) {
  Page("yes", "off");
  EXPECT_EQ(Tap(), "on");
  EXPECT_EQ(Tap(), "off");
  EXPECT_EQ(asked, (std::vector<bool>{true, false}));
}

TEST_F(SettingsLanDiscoveryTest, ASwitchThatCouldNotBeSavedStaysAsItWas) {
  Page("yes", "off");
  command_succeeds = false;
  EXPECT_EQ(Tap(), "off");
  EXPECT_EQ(asked, (std::vector<bool>{true}));
}

TEST_F(SettingsLanDiscoveryTest, TurningItOnAsksTheSystemAndADeniedAnswerPutsItBackOffAndExplainsOnce) {
  Page("yes", "off");
  EXPECT_EQ(Tap(), "on");
  EXPECT_EQ(probes, 1);
  EXPECT_EQ(asked, (std::vector<bool>{true})) << "saved on and the gate opened as before";
  Answer(LocalNetworkAccess::Denied);
  EXPECT_EQ(host().UiState().lan_discovery, "off");
  EXPECT_EQ(asked, (std::vector<bool>{true, false})) << "saved off, the gate closed";
  ASSERT_EQ(dialogs.size(), 1u);
  EXPECT_EQ(dialogs[0].title, "Local network access is off");
  EXPECT_EQ(dialogs[0].message, "To connect directly on the same Wi-Fi, allow Local Network for PP in Settings.");
  EXPECT_EQ(dialogs[0].ok_label, "Open Settings");
  EXPECT_EQ(dialogs[0].cancel_label, "Not now");
  EXPECT_EQ(settings_opened, 0);
  dialog_result(true);
  EXPECT_EQ(settings_opened, 1) << "Open Settings calls the platform once";
}

TEST_F(SettingsLanDiscoveryTest, NotNowOpensNothingAndTheNextAttemptExplainsAgain) {
  Page("yes", "off");
  Tap();
  Answer(LocalNetworkAccess::Denied);
  dialog_result(false);
  EXPECT_EQ(settings_opened, 0);
  EXPECT_EQ(Tap(), "on") << "the person tries again (iOS answers Denied at once, with no system alert)";
  Answer(LocalNetworkAccess::Denied);
  EXPECT_EQ(dialogs.size(), 2u);
  EXPECT_EQ(host().UiState().lan_discovery, "off");
}

TEST_F(SettingsLanDiscoveryTest, AGrantedAnswerKeepsItOnWithNoDialog) {
  Page("yes", "off");
  Tap();
  Answer(LocalNetworkAccess::Granted);
  EXPECT_EQ(host().UiState().lan_discovery, "on");
  EXPECT_TRUE(dialogs.empty());
  EXPECT_EQ(asked, (std::vector<bool>{true}));
}

TEST_F(SettingsLanDiscoveryTest, AnUnknownAnswerKeepsItOnWithNoDialog) {
  Page("yes", "off");
  Tap();
  Answer(LocalNetworkAccess::Unknown);
  EXPECT_EQ(host().UiState().lan_discovery, "on");
  EXPECT_TRUE(dialogs.empty());
  EXPECT_EQ(asked, (std::vector<bool>{true}));
}

TEST_F(SettingsLanDiscoveryTest, ADeniedAnswerAfterTheSwitchWasTurnedOffMeanwhileDoesNothing) {
  Page("yes", "off");
  Tap(); // on, the probe is out
  auto late = std::move(probe_done);
  probe_done = nullptr;
  Tap(); // off again before the system answered
  late(LocalNetworkAccess::Denied);
  EXPECT_TRUE(dialogs.empty());
  EXPECT_EQ(asked, (std::vector<bool>{true, false}));
}

TEST_F(SettingsLanDiscoveryTest, BackInTheForegroundWithItOnADeniedAnswerTurnsItOffSilently) {
  Page("yes", "on");
  settings.OnForegrounded();
  EXPECT_EQ(probes, 1);
  Answer(LocalNetworkAccess::Denied);
  EXPECT_EQ(host().UiState().lan_discovery, "off");
  EXPECT_EQ(asked, (std::vector<bool>{false}));
  EXPECT_TRUE(dialogs.empty()) << "silent: no dialog on a return to the app";
}

TEST_F(SettingsLanDiscoveryTest, BackInTheForegroundWithItOnAGrantedAnswerChangesNothingAndOffAsksNothing) {
  Page("yes", "on");
  settings.OnForegrounded();
  Answer(LocalNetworkAccess::Granted);
  EXPECT_EQ(host().UiState().lan_discovery, "on");
  EXPECT_TRUE(asked.empty());
  Page("yes", "off");
  settings.OnForegrounded();
  EXPECT_EQ(probes, 1) << "the switch is off: nothing is asked of the system (no alert out of nowhere)";
}

TEST_F(SettingsLanDiscoveryTest, WhileUnregisteredNoProbeRuns) {
  Page("no", "off");
  Tap();
  EXPECT_EQ(probes, 0);
}

TEST(SettingsLanDiscoveryLocaleTest, TheDialogStringsAreInBothLanguages) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  EXPECT_EQ(Tr("settings.network.lan_denied.title"), "本地网络权限没有打开");
  EXPECT_EQ(Tr("settings.network.lan_denied.body"), "要在同一 Wi-Fi 下直接连接，请在系统设置里允许 PP 使用本地网络。");
  EXPECT_EQ(Tr("settings.network.lan_denied.open"), "去设置");
  EXPECT_EQ(Tr("settings.network.lan_denied.later"), "以后再说");
  LocalizationService::Instance().SetPreferredLanguage("en");
}

TEST(SettingsLanDiscoveryViewTest, TheRowIsGreyedUntilThereIsAnAccount) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views/settings_section_advanced.rml");
  std::stringstream buffer;
  buffer << in.rdbuf();
  const std::string view = buffer.str();
  const size_t label = view.find("{{i18n:settings.network.lan_discovery}}");
  ASSERT_NE(label, std::string::npos);
  const size_t row = view.rfind("<div class=\"settings-toggle-row", label);
  ASSERT_NE(row, std::string::npos);
  EXPECT_LT(label - row, 400u);
  EXPECT_NE(view.substr(row, label - row).find("data-class-settings-registering=\"profile_registered != 'yes'\""),
            std::string::npos);
}

} // namespace
} // namespace pbr
