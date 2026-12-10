// Me → Advanced → "Connect directly on the same Wi-Fi": the row is greyed and does nothing until there is an account
// (its system prompt must not come up during account setup), and a switch that could not be saved stays as it was.
#include "feature/settings/SettingsCommands.h"
#include "foundation/data/SessionStore.h"
#include "foundation/i18n/LocalizationService.h"
#include "gui/SettingsController.h"
#include "gui/SettingsHost.h"
#include "gui/shell/DataModelHost.h"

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
