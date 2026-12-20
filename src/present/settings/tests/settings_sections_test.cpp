#include "present/settings/AboutSettingsSection.h"
#include "present/settings/AppearanceSettingsSection.h"
#include "present/settings/IntegrationsSettingsSection.h"
#include "present/settings/LlmSettingsSection.h"
#include "present/settings/NetworkSettingsSection.h"
#include "present/settings/StorageSettingsSection.h"
#include "present/settings/SecuritySettingsSection.h"

#include "config/SessionStore.h"
#include "i18n/LocalizationService.h"
#include "core/product/DeploymentProfile.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace {

void LoadLocales() {
#ifdef PP_BROWSER_ASSETS_DIR
  ASSERT_TRUE(pp::dude::present::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
#endif
  pp::dude::present::LocalizationService::Instance().SetPreferredLanguage("en");
}

} // namespace

TEST(SettingsSectionsTest, SyncAndPersistenceSignals) {
  LoadLocales();
  pp::dude::present::BootstrapResult bootstrap;
  bootstrap.config.llm.preset = "cloud";
  bootstrap.config.llm.base_url = "https://api.openai.com/v1";
  bootstrap.config.llm.model = "gpt-4o-mini";
  bootstrap.config.llm.api_key = "saved-key";
  bootstrap.config.promoted_mcp.url = "https://promoted.example/mcp";
  bootstrap.config.search.provider = "duckduckgo";
  bootstrap.config.mcp_servers.push_back({.id = "custom", .url = "https://custom.example/mcp", .enabled = true});
  bootstrap.config.relay.base_url = "https://relay.example";
  bootstrap.config.directory.base_url = "https://directory.example";
  bootstrap.config.registration.base_url = "https://registration.example";
  bootstrap.profile_prefs.appearance = "dark";
  bootstrap.data_dir = "/tmp/data";
  bootstrap.profile_data_dir = "/tmp/data/profiles/default";

  pp::dude::present::SettingsUiState state;
  pp::dude::present::LlmSettingsSection llm_section;
  llm_section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.llm_model, "gpt-4o-mini");

  pp::dude::present::IntegrationsSettingsSection integrations_section;
  integrations_section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.promoted_mcp_url, "https://promoted.example/mcp");
  EXPECT_EQ(state.mcp_servers.size(), 1U);
  EXPECT_TRUE(integrations_section.IsPersisted(state, bootstrap));

  pp::dude::present::NetworkSettingsSection network_section;
  network_section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.relay_base_url, "https://relay.example");
  EXPECT_EQ(state.node_enabled, "on");
  EXPECT_TRUE(state.amp_listen_multiaddr.empty());
  EXPECT_TRUE(network_section.IsPersisted(state, bootstrap));

  state.node_enabled = "off";
  EXPECT_FALSE(network_section.IsPersisted(state, bootstrap));
  state.node_enabled = "on";
  EXPECT_TRUE(network_section.IsPersisted(state, bootstrap));

  pp::dude::present::AppearanceSettingsSection appearance_section;
  appearance_section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.appearance, "dark");
  EXPECT_EQ(state.appearance_label, "Dark");
  EXPECT_EQ(state.reduce_transparency, "off");

  bootstrap.profile_prefs.reduce_transparency = true;
  EXPECT_FALSE(appearance_section.IsPersisted(state, bootstrap));
  appearance_section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.reduce_transparency, "on");
  EXPECT_TRUE(appearance_section.IsPersisted(state, bootstrap));

  pp::dude::present::StorageSettingsSection storage_section;
  storage_section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.data_dir, "/tmp/data");
  EXPECT_TRUE(storage_section.IsWritable());

  pp::dude::present::AboutSettingsSection about_section;
  about_section.SyncFromSession(bootstrap, state);
  EXPECT_FALSE(state.app_name.empty());
  EXPECT_FALSE(state.app_version.empty());
  EXPECT_FALSE(state.app_build.empty());
  EXPECT_EQ(state.tester_build_number.empty(), !pp::core::IsTesterBuild())
      << "a tester build names itself in About; a store build shows no such line (RC022)";
  EXPECT_TRUE(about_section.IsWritable()) << "About owns the Show advanced settings switch";
}

TEST(SettingsSectionsTest, ScreenProtectionIsHiddenOnlyWhereThePlatformCannotEnforceIt) {
  EXPECT_FALSE(pp::dude::present::ScreenProtectionAvailableForOs("linux"));
  EXPECT_TRUE(pp::dude::present::ScreenProtectionAvailableForOs("windows"));
  EXPECT_TRUE(pp::dude::present::ScreenProtectionAvailableForOs("macos"));
  EXPECT_TRUE(pp::dude::present::ScreenProtectionAvailableForOs("android"));
  EXPECT_TRUE(pp::dude::present::ScreenProtectionAvailableForOs("ios"));
}

// Me → About → "Show advanced settings": off for everyone by default. The Integrations (MCP) section is listed
// only while it is on; the switch itself lives in the About section and persists to the profile prefs.
TEST(SettingsSectionsTest, AdvancedSettingsSwitchAndAdvancedOnlySections) {
  LoadLocales();
  EXPECT_TRUE(pp::dude::present::IntegrationsSettingsSection().ListItem().advanced_only);
  EXPECT_FALSE(pp::dude::present::AboutSettingsSection().ListItem().advanced_only);
  EXPECT_FALSE(pp::dude::present::NetworkSettingsSection().ListItem().advanced_only);

  pp::dude::present::BootstrapResult bootstrap;
  pp::dude::present::SettingsUiState state;
  pp::dude::present::AboutSettingsSection about;
  about.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.show_advanced_settings, "off");
  EXPECT_TRUE(about.IsPersisted(state, bootstrap));
  state.show_advanced_settings = "on";
  EXPECT_FALSE(about.IsPersisted(state, bootstrap));
  bootstrap.profile_prefs.show_advanced_settings = true;
  EXPECT_TRUE(about.IsPersisted(state, bootstrap));
}

// The tester switch (five taps on the version) is its own pref: off by default, independent of the advanced switch.
TEST(SettingsSectionsTest, TesterSwitchIsItsOwnPreferenceAndOffByDefault) {
  pp::dude::present::BootstrapResult bootstrap;
  pp::dude::present::SettingsUiState state;
  pp::dude::present::AboutSettingsSection about;
  about.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.show_tester_options, "off");
  EXPECT_FALSE(pp::dude::present::MachinePreferences{}.show_tester_options);
  state.show_tester_options = "on";
  EXPECT_FALSE(about.IsPersisted(state, bootstrap));
  EXPECT_EQ(state.show_advanced_settings, "off") << "the advanced switch does not follow";
  bootstrap.machine_prefs.show_tester_options = true; // the device's (profile-model PM006)
  EXPECT_TRUE(about.IsPersisted(state, bootstrap));
  pp::dude::present::SettingsUiState other;
  about.SyncFromSession(bootstrap, other);
  EXPECT_EQ(other.show_tester_options, "on");
  EXPECT_EQ(other.show_advanced_settings, "off");
}

// The close choice is a device pref: asked each time by default; "background" and "quit" are remembered choices, a
// reset brings the question back.
TEST(SettingsSectionsTest, CloseActionFollowsTheDevicesStoredChoice) {
  pp::dude::present::BootstrapResult bootstrap;
  pp::dude::present::SettingsUiState state;
  pp::dude::present::AboutSettingsSection about;
  about.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.close_action, "ask");
  EXPECT_EQ(state.close_action_label, pp::dude::present::CloseActionDisplayLabel("ask"));
  EXPECT_TRUE(about.IsPersisted(state, bootstrap));
  for (const char* choice : {"background", "quit"}) {
    bootstrap.machine_prefs.close_action = choice;
    EXPECT_FALSE(about.IsPersisted(state, bootstrap));
    about.SyncFromSession(bootstrap, state);
    EXPECT_EQ(state.close_action, choice);
    EXPECT_NE(state.close_action_label, pp::dude::present::CloseActionDisplayLabel("ask"));
    EXPECT_TRUE(about.IsPersisted(state, bootstrap));
  }
  pp::dude::present::SessionStore store;
  about.ResetToDefaults(state, store);
  EXPECT_EQ(state.close_action, "ask");
}

// Me → Storage → Auto-download: three choices; "everything" has a Wi-Fi and a mobile-network tick on phones only,
// and unticking the last one falls back to the default choice.
TEST(SettingsSectionsTest, AutoDownloadChoicesTicksAndFallback) {
  LoadLocales();
  pp::dude::present::BootstrapResult bootstrap;
  pp::dude::present::SettingsUiState state;
  pp::dude::present::StorageSettingsSection section;
  section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.attachment_download_policy, "smart");
  EXPECT_EQ(state.attachment_download_policy_label, "Auto-download small files (under 4 MB)");
  EXPECT_FALSE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::IOS));

  pp::dude::present::ChooseAttachmentDownloadPolicy(state, "on_demand");
  EXPECT_EQ(state.attachment_download_policy_label, "Download manually");
  EXPECT_FALSE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::Android));

  pp::dude::present::ChooseAttachmentDownloadPolicy(state, "always_auto");
  EXPECT_EQ(state.attachment_auto_on_wifi, "on");
  EXPECT_EQ(state.attachment_auto_on_cellular, "off");
  EXPECT_TRUE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::IOS));
  EXPECT_TRUE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::Android));
  EXPECT_FALSE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::Desktop));

  EXPECT_FALSE(section.IsPersisted(state, bootstrap));
  pp::dude::present::ToggleAttachmentAutoNetwork(state, /*cellular=*/true);
  EXPECT_EQ(state.attachment_download_policy, "always_auto");
  EXPECT_EQ(state.attachment_auto_on_cellular, "on");
  pp::dude::present::ToggleAttachmentAutoNetwork(state, /*cellular=*/false);
  EXPECT_EQ(state.attachment_download_policy, "always_auto") << "one tick is still on";
  EXPECT_EQ(state.attachment_auto_on_wifi, "off");
  pp::dude::present::ToggleAttachmentAutoNetwork(state, /*cellular=*/true);
  EXPECT_EQ(state.attachment_download_policy, "smart") << "the last tick off returns to the default";
  EXPECT_EQ(state.attachment_download_policy_label, "Auto-download small files (under 4 MB)");
  EXPECT_FALSE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::IOS));
  EXPECT_TRUE(section.IsPersisted(state, bootstrap));

  bootstrap.profile_prefs.attachment_download_policy = "always_auto";
  bootstrap.profile_prefs.attachment_auto_on_wifi = false;
  bootstrap.profile_prefs.attachment_auto_on_cellular = true;
  section.SyncFromSession(bootstrap, state);
  EXPECT_EQ(state.attachment_auto_on_wifi, "off");
  EXPECT_EQ(state.attachment_auto_on_cellular, "on");
  EXPECT_TRUE(section.IsPersisted(state, bootstrap));
}
