#include "config/ProfileServices.h"
#include "config/Config.h"
#include "config/SessionStore.h"
#include "config/UserPreferences.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <iterator>
#include <random>
#include <string>
#include <vector>
#include "config/types/Names.h"

namespace {

std::string UniquePath(const char* prefix) {
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  return (std::filesystem::temp_directory_path() /
          (std::string(prefix) + std::to_string(now) + "_" + std::to_string(std::random_device{}())))
      .string();
}

} // namespace

TEST(SessionStoreTest, SavesAndReloadsConfigAndProfilePreferences) {
  const std::string config_path = UniquePath("pp_browser_session_store_test_") + ".json";
  const std::string profile_dir = UniquePath("pp_browser_session_store_profile_");
  const std::string data_dir = UniquePath("pp_browser_session_store_data_");

  std::filesystem::create_directories(profile_dir);
  std::filesystem::create_directories(data_dir);

  pp::dude::config::BootstrapResult bootstrap{};
  bootstrap.config = pp::dude::config::Config::DefaultAppConfig();
  bootstrap.config_path = config_path;
  bootstrap.data_dir = data_dir;
  bootstrap.profile_data_dir = profile_dir;
  bootstrap.profile_prefs = pp::dude::config::UserPreferences::DefaultProfile();
  bootstrap.profile_prefs.theme = "themes/base.rcss";

  pp::dude::config::SessionStore store;
  store.Initialize(std::move(bootstrap));

  pp::dude::config::AppConfig edited = store.Snapshot().config;
  edited.llm.model = "edited-model";
  edited.llm.preset = "cloud";

  EXPECT_TRUE(store.SaveConfig(edited));
  EXPECT_EQ(store.Snapshot().config.llm.model, "edited-model");

  auto from_disk = pp::dude::config::Config::LoadFromFile(config_path);
  ASSERT_TRUE(static_cast<bool>(from_disk));
  EXPECT_EQ(from_disk->llm.model, "edited-model");

  pp::dude::config::ProfilePreferences prefs = store.Snapshot().profile_prefs;
  prefs.appearance = "dark";
  EXPECT_TRUE(store.SaveProfilePrefs(prefs));
  EXPECT_EQ(store.Snapshot().profile_prefs.appearance, "dark");

  auto reloaded_prefs = pp::dude::config::UserPreferences::LoadProfile(profile_dir);
  ASSERT_TRUE(static_cast<bool>(reloaded_prefs));
  EXPECT_EQ(reloaded_prefs->appearance, "dark");

  EXPECT_TRUE(store.ReloadProfilePrefs());
  EXPECT_EQ(store.Snapshot().profile_prefs.appearance, "dark");

  // Edit Home's choices are written to the profile's preferences.json and read back after a restart.
  prefs.home_widgets_hidden = {"brief"};
  prefs.home_widgets_order = {"calls", "favorites"};
  EXPECT_TRUE(store.SaveProfilePrefs(prefs));
  auto with_widgets = pp::dude::config::UserPreferences::LoadProfile(profile_dir);
  ASSERT_TRUE(static_cast<bool>(with_widgets));
  EXPECT_EQ(with_widgets->home_widgets_hidden, std::vector<std::string>{"brief"});
  EXPECT_EQ(with_widgets->home_widgets_order, (std::vector<std::string>{"calls", "favorites"}));

  // A starred contact stays starred after a restart (device-only, in preferences.json).
  prefs.starred_contacts = {"contact-7"};
  EXPECT_TRUE(store.SaveProfilePrefs(prefs));
  auto with_star = pp::dude::config::UserPreferences::LoadProfile(profile_dir);
  ASSERT_TRUE(static_cast<bool>(with_star));
  EXPECT_EQ(with_star->starred_contacts, std::vector<std::string>{"contact-7"});

  prefs.appearance = "light";
  EXPECT_TRUE(pp::dude::config::UserPreferences::SaveProfile(profile_dir, prefs));
  EXPECT_TRUE(store.ReloadProfilePrefs());
  EXPECT_EQ(store.Snapshot().profile_prefs.appearance, "light");

  std::filesystem::remove(config_path);
  std::filesystem::remove_all(profile_dir);
  std::filesystem::remove_all(data_dir);
}

TEST(SessionStoreTest, ReloadFromDiskUsesDefaultsWhenConfigMissing) {
  const std::string config_path = UniquePath("pp_browser_session_store_missing_config_") + ".json";
  const std::string profile_dir = UniquePath("pp_browser_session_store_missing_profile_");
  const std::string data_dir = UniquePath("pp_browser_session_store_missing_data_");

  std::filesystem::create_directories(profile_dir);
  std::filesystem::create_directories(data_dir);
  ASSERT_FALSE(std::filesystem::exists(config_path));

  pp::dude::config::BootstrapResult bootstrap{};
  bootstrap.config = pp::dude::config::Config::DefaultAppConfig();
  bootstrap.config.llm.model = "in-memory-only";
  bootstrap.config_path = config_path;
  bootstrap.data_dir = data_dir;
  bootstrap.profile_data_dir = profile_dir;
  bootstrap.profile_prefs = pp::dude::config::UserPreferences::DefaultProfile();

  pp::dude::config::SessionStore store;
  store.Initialize(std::move(bootstrap));

  EXPECT_TRUE(store.ReloadFromDisk());
  EXPECT_EQ(store.Snapshot().config.llm.model, pp::dude::config::Config::DefaultAppConfig().llm.model);

  std::filesystem::remove_all(profile_dir);
  std::filesystem::remove_all(data_dir);
}

TEST(SessionStoreTest, ReloadConfigSkipsListenerWhenUnchanged) {
  const std::string config_path = UniquePath("pp_browser_session_store_reload_unchanged_") + ".json";
  const std::string profile_dir = UniquePath("pp_browser_session_store_reload_unchanged_profile_");
  const std::string data_dir = UniquePath("pp_browser_session_store_reload_unchanged_data_");

  std::filesystem::create_directories(profile_dir);
  std::filesystem::create_directories(data_dir);

  pp::dude::config::BootstrapResult bootstrap{};
  bootstrap.config = pp::dude::config::Config::DefaultAppConfig();
  bootstrap.config.llm.model = "stable-model";
  bootstrap.config_path = config_path;
  bootstrap.data_dir = data_dir;
  bootstrap.profile_data_dir = profile_dir;
  bootstrap.profile_prefs = pp::dude::config::UserPreferences::DefaultProfile();

  pp::dude::config::SessionStore store;
  store.Initialize(std::move(bootstrap));
  ASSERT_TRUE(store.SaveConfig(store.Snapshot().config));

  int notify_count = 0;
  store.AddConfigListener([&](const pp::dude::config::AppConfig&) { ++notify_count; });

  EXPECT_TRUE(store.ReloadConfig());
  EXPECT_EQ(notify_count, 0);

  pp::dude::config::AppConfig edited = store.Snapshot().config;
  edited.llm.model = "changed-model";
  ASSERT_TRUE(pp::dude::config::Config::SaveToFile(config_path, edited));

  EXPECT_TRUE(store.ReloadConfig());
  EXPECT_EQ(notify_count, 1);
  EXPECT_EQ(store.Snapshot().config.llm.model, "changed-model");

  std::filesystem::remove(config_path);
  std::filesystem::remove_all(profile_dir);
  std::filesystem::remove_all(data_dir);
}

TEST(SessionStoreTest, ProfilePrefsListenerFiresOnRelevantChange) {
  const std::string config_path = UniquePath("pp_browser_session_store_prefs_listener_") + ".json";
  const std::string profile_dir = UniquePath("pp_browser_session_store_prefs_listener_profile_");
  const std::string data_dir = UniquePath("pp_browser_session_store_prefs_listener_data_");

  std::filesystem::create_directories(profile_dir);
  std::filesystem::create_directories(data_dir);

  pp::dude::config::BootstrapResult bootstrap{};
  bootstrap.config = pp::dude::config::Config::DefaultAppConfig();
  bootstrap.config_path = config_path;
  bootstrap.data_dir = data_dir;
  bootstrap.profile_data_dir = profile_dir;
  bootstrap.profile_prefs = pp::dude::config::UserPreferences::DefaultProfile();
  bootstrap.profile_prefs.group_invite_policy = "contacts_only";

  pp::dude::config::SessionStore store;
  store.Initialize(std::move(bootstrap));

  int prefs_notify = 0;
  int appearance_notify = 0;
  std::string last_policy;
  store.AddProfilePrefsListener([&](const pp::dude::config::ProfilePreferences& prefs) {
    ++prefs_notify;
    last_policy = prefs.group_invite_policy;
  });
  store.AddAppearanceListener([&](const std::string&) { ++appearance_notify; });

  pp::dude::config::ProfilePreferences prefs = store.Snapshot().profile_prefs;
  EXPECT_TRUE(store.SaveProfilePrefs(prefs));
  EXPECT_EQ(prefs_notify, 0);

  prefs.group_invite_policy = "everyone";
  EXPECT_TRUE(store.SaveProfilePrefs(prefs));
  EXPECT_EQ(prefs_notify, 1);
  EXPECT_EQ(last_policy, "everyone");
  EXPECT_EQ(appearance_notify, 0);

  prefs.appearance = "dark";
  EXPECT_TRUE(store.SaveProfilePrefs(prefs));
  EXPECT_EQ(prefs_notify, 2);
  EXPECT_EQ(appearance_notify, 1);

  std::filesystem::remove(config_path);
  std::filesystem::remove_all(profile_dir);
  std::filesystem::remove_all(data_dir);
}

// profile-model PM011 (#744): the user's promoted MCP is the profile's. One a config.json still holds moves to the
// profile's services.json; a save keeps it there and out of config.json; a reload overlays it again; cleared, the
// backend's seed is back.
TEST(SessionStoreTest, TheUsersPromotedMcpIsTheProfilesNotConfigJsons) {
  const std::string config_path = UniquePath("pp_browser_session_store_mcp_") + ".json";
  const std::string profile_dir = UniquePath("pp_browser_session_store_mcp_profile_");
  std::filesystem::create_directories(profile_dir);
  {
    std::ofstream out(config_path);
    out << R"({ "config_version": 1, "promoted_mcp": { "url": "https://mine.example.test/mcp", "set_by_user": true } })";
  }
  auto loaded = pp::dude::config::Config::LoadFromFile(config_path);
  ASSERT_TRUE(static_cast<bool>(loaded));
  ASSERT_TRUE(loaded->promoted_mcp.user_set);

  pp::dude::config::BootstrapResult bootstrap;
  bootstrap.config = *loaded;
  bootstrap.config_path = config_path;
  bootstrap.profile_data_dir = profile_dir;
  pp::dude::config::SessionStore store;
  store.Initialize(std::move(bootstrap));
  ASSERT_TRUE(pp::dude::config::LoadProfileServices(profile_dir).promoted_mcp.has_value()) << "moved to the profile";
  EXPECT_EQ(store.Snapshot().config.promoted_mcp.url, "https://mine.example.test/mcp");

  ASSERT_TRUE(static_cast<bool>(store.SaveConfig(store.Snapshot().config)));
  {
    std::ifstream in(config_path);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(text.find("mine.example.test"), std::string::npos) << "config.json no longer holds it";
  }
  EXPECT_EQ(store.Snapshot().config.promoted_mcp.url, "https://mine.example.test/mcp") << "overlaid after the save";
  ASSERT_TRUE(static_cast<bool>(store.ReloadConfig()));
  EXPECT_EQ(store.Snapshot().config.promoted_mcp.url, "https://mine.example.test/mcp") << "and after a reload";

  pp::dude::config::AppConfig cleared = store.Snapshot().config;
  cleared.promoted_mcp = pp::dude::config::McpConfig{};
  ASSERT_TRUE(static_cast<bool>(store.SaveConfig(cleared)));
  EXPECT_FALSE(pp::dude::config::LoadProfileServices(profile_dir).promoted_mcp.has_value());
  EXPECT_FALSE(store.Snapshot().config.promoted_mcp.user_set) << "the backend's seed again";

  std::filesystem::remove(config_path);
  std::filesystem::remove_all(profile_dir);
}
