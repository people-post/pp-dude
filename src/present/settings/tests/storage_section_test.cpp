// Me → Storage's first page (DEV/PLAN-storage-manager.md ①): the auto-download choice is three rows shown in place
// (no menu) whose tap is stored, the Wi-Fi / mobile-data switches only under "everything" on a phone, and the two
// bulk buttons are gone.
#include "present/settings/StorageSettingsSection.h"
#include "present/settings/SecuritySettingsSection.h"

#include "config/BootstrapTypes.h"
#include "config/SessionStore.h"
#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include "present/types/Names.h"

namespace {

std::string ReadView(const char* name) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views" / name);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

size_t CountOf(const std::string& text, const std::string& needle) {
  size_t count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size())) {
    ++count;
  }
  return count;
}

} // namespace

TEST(StorageSectionTest, AutoDownloadIsThreeRowsInPlaceAndTheBulkButtonsAreGone) {
  const std::string rml = ReadView("settings_section_storage.rml");
  ASSERT_FALSE(rml.empty());
  for (const char* policy : {"smart", "always_auto", "on_demand"}) {
    const std::string tap = std::string("choose_attachment_download_policy('") + policy + "')";
    EXPECT_EQ(CountOf(rml, tap), 1u) << tap;
    const std::string check = std::string("attachment_download_policy == '") + policy + "'";
    EXPECT_GE(CountOf(rml, check), 2u) << "a check on the chosen row and its own footer: " << check;
  }
  EXPECT_EQ(CountOf(rml, "../icons/v2/check.svg\" width=\"20\""), 3u);
  EXPECT_EQ(rml.find("on_choose_attachment_download_policy"), std::string::npos) << "no popup menu any more";
  EXPECT_EQ(rml.find("drain_pending_attachment_media"), std::string::npos);
  EXPECT_EQ(rml.find("clear_downloaded_attachments"), std::string::npos);
  // The switches show only while "everything" is chosen on a phone (AttachmentAutoTogglesVisible).
  EXPECT_EQ(CountOf(rml, "data-if=\"attachment_auto_toggles_visible\""), 2u);
  EXPECT_NE(rml.find("toggle_attachment_auto_wifi()"), std::string::npos);
  EXPECT_NE(rml.find("toggle_attachment_auto_cellular()"), std::string::npos);
  // The deeper pages are pages of their own, pushed over the section (StorageManagerController::OpenManage).
  EXPECT_EQ(rml.find("storage_page =="), std::string::npos);
  EXPECT_EQ(CountOf(rml, "storage_open_manage()"), 1u);
  EXPECT_NE(ReadView("storage_manage.rml").find("storage_open_chat(chat_index)"), std::string::npos);
  EXPECT_NE(ReadView("storage_items.rml").find("storage_tap_cell("), std::string::npos);
}

TEST(StorageSectionTest, TheMainPageFollowsTheMockupGroups) {
  const std::string rml = ReadView("settings_section_storage.rml");
  // Wi-Fi and mobile data are two independent switches, one level in, inside the auto-download card.
  EXPECT_EQ(CountOf(rml, "group-row--indent"), 2u);
  const size_t all = rml.find("choose_attachment_download_policy('always_auto')");
  const size_t wifi = rml.find("toggle_attachment_auto_wifi()");
  const size_t cell = rml.find("toggle_attachment_auto_cellular()");
  const size_t manual = rml.find("choose_attachment_download_policy('on_demand')");
  ASSERT_NE(all, std::string::npos);
  EXPECT_LT(all, wifi);
  EXPECT_LT(wifi, cell);
  EXPECT_LT(cell, manual);
  // The two reset rows are red rows of one card, with the warning line under it.
  EXPECT_EQ(CountOf(rml, "group-row group-row--danger"), 2u);
  EXPECT_NE(rml.find("settings.storage.reset_warning"), std::string::npos);
  const std::string main_page = rml.substr(0, rml.find("storage_page == 'manage'"));
  EXPECT_EQ(main_page.find("btn-danger-soft"), std::string::npos);
  EXPECT_EQ(main_page.find("settings-danger-zone"), std::string::npos);
}

TEST(StorageSectionTest, TheChosenRowIsStored) {
  ASSERT_TRUE(pp::dude::present::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  pp::dude::present::LocalizationService::Instance().SetPreferredLanguage("en");
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const std::filesystem::path profile_dir =
      std::filesystem::temp_directory_path() /
      ("pp_storage_section_" + std::to_string(stamp) + "_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(profile_dir);

  pp::dude::present::BootstrapResult bootstrap{};
  bootstrap.profile_data_dir = profile_dir.string();
  pp::dude::present::SessionStore store;
  store.Initialize(bootstrap);

  pp::dude::present::StorageSettingsSection section;
  pp::dude::present::SettingsUiState state;
  section.SyncFromSession(store.Snapshot(), state);
  for (const char* policy : {"on_demand", "always_auto", "smart"}) {
    pp::dude::present::ChooseAttachmentDownloadPolicy(state, policy);
    ASSERT_TRUE(section.Flush(state, store)) << policy;
    EXPECT_EQ(store.Snapshot().profile_prefs.attachment_download_policy, policy);
    EXPECT_TRUE(section.IsPersisted(state, store.Snapshot()));
  }

  // "Everything": the switches show on a phone, never on a desktop; both off goes back to the default (stored).
  pp::dude::present::ChooseAttachmentDownloadPolicy(state, "always_auto");
  EXPECT_TRUE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::IOS));
  EXPECT_FALSE(pp::dude::present::AttachmentAutoTogglesVisible(state, pp::dude::present::PlatformKind::Desktop));
  pp::dude::present::ToggleAttachmentAutoNetwork(state, /*cellular=*/false); // Wi-Fi off, mobile data was off
  EXPECT_EQ(state.attachment_download_policy, "smart");
  ASSERT_TRUE(section.Flush(state, store));
  EXPECT_EQ(store.Snapshot().profile_prefs.attachment_download_policy, "smart");

  std::error_code ec;
  std::filesystem::remove_all(profile_dir, ec);
}

TEST(SecuritySettingsSectionTest, ScreenProtectionToggleSavesOnlyItsProfileField) {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const std::filesystem::path profile_dir =
      std::filesystem::temp_directory_path() /
      ("pp_screen_protection_" + std::to_string(stamp) + "_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(profile_dir);

  pp::dude::present::BootstrapResult bootstrap{};
  bootstrap.profile_data_dir = profile_dir.string();
  bootstrap.profile_prefs.show_notifications = false;
  bootstrap.profile_prefs.screen_protection = true;
  pp::dude::present::SessionStore store;
  store.Initialize(bootstrap);
  pp::dude::present::SettingsUiState state;
  state.security_screen_protection_on = true;

  ASSERT_TRUE(pp::dude::present::ToggleScreenProtectionPreference(state, store));
  EXPECT_FALSE(state.security_screen_protection_on);
  EXPECT_FALSE(store.Snapshot().profile_prefs.screen_protection);
  EXPECT_FALSE(store.Snapshot().profile_prefs.show_notifications);

  std::filesystem::remove_all(profile_dir);
}
