// A backend's table can lack a service (a custom one that names none). The feature stays in the settings model, off, with
// a plain-language reason — it does not disappear and nothing else's address stands in (profile-model P2).
#include "present/settings/AboutSettingsSection.h"
#include "present/settings/BackendServiceEntries.h"
#include "present/settings/IntegrationsSettingsSection.h"
#include "present/settings/LlmSettingsSection.h"
#include "present/settings/NetworkSettingsSection.h"
#include "present/settings/SettingsLogic.h"

#include "config/Config.h"
#include "config/SessionStore.h"
#include "i18n/LocalizationService.h"
#include "core/product/BackendTable.h"
#include "core/product/DeploymentProfile.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace {

void LoadLocale(const char* language) {
#ifdef PP_BROWSER_ASSETS_DIR
  ASSERT_TRUE(pp::dude::present::LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
#endif
  pp::dude::present::LocalizationService::Instance().SetPreferredLanguage(language);
}

pp::dude::present::CustomServices FullCustom() {
  pp::dude::present::CustomServices services;
  services.org_relay_url = "https://custom.example.test/api/relay";
  services.org_relay_id = "relay:custom";
  services.registration_url = "https://custom.example.test/api/relay";
  services.directory_providers = {"https://custom.example.test/api/relay"};
  services.account_locker_url = "https://custom.example.test/api/relay";
  services.client_compat_url = "https://custom.example.test/api/relay";
  services.llm_gateway_url = "https://custom.example.test/api/llm/v1";
  services.llm_token_url = "https://custom.example.test/api/llm/v1";
  services.promoted_mcp_url = "https://custom.example.test/mcp";
  return services;
}

struct Case {
  const char* entry;
  void (*remove)(pp::dude::present::CustomServices&);
};

const Case kCases[] = {
    {"ai", [](pp::dude::present::CustomServices& s) { s.llm_gateway_url.clear(); }},
    {"ai_key", [](pp::dude::present::CustomServices& s) { s.llm_token_url.clear(); }},
    {"people", [](pp::dude::present::CustomServices& s) { s.directory_providers.clear(); }},
    {"feeds", [](pp::dude::present::CustomServices& s) { s.promoted_mcp_url.clear(); }},
    {"account_backup", [](pp::dude::present::CustomServices& s) { s.account_locker_url.clear(); }},
    {"support_info", [](pp::dude::present::CustomServices& s) { s.client_compat_url.clear(); }},
};

const pp::dude::present::BackendServiceEntry* Find(const std::vector<pp::dude::present::BackendServiceEntry>& entries,
                                                   const std::string& id) {
  const auto it = std::find_if(entries.begin(), entries.end(), [&id](const auto& e) { return e.id == id; });
  return it == entries.end() ? nullptr : &*it;
}

} // namespace

// For each service in turn removed from a custom table: the entry is still in the model, off, with its reason; the
// other six are on and say nothing.
TEST(BackendServiceEntriesTest, ARemovedServiceKeepsItsEntryWithAReason) {
  LoadLocale("en");
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.entry);
    pp::dude::present::CustomServices services = FullCustom();
    test.remove(services);
    const auto entries = pp::dude::present::BackendServiceEntries(
        pp::core::CustomBackendTable(services, pp::dude::present::BuildKind::Store), false);
    ASSERT_EQ(entries.size(), 6U) << "no entry disappears";
    for (const pp::dude::present::BackendServiceEntry& entry : entries) {
      EXPECT_FALSE(entry.title.empty());
      if (entry.id == test.entry) {
        EXPECT_FALSE(entry.available);
        EXPECT_FALSE(entry.reason.empty());
        EXPECT_EQ(entry.reason.rfind("This custom service has no ", 0), 0U) << entry.reason;
        // Plain words: no protocol terms (memory: plain wording in dialogs).
        for (const char* term : {"MCP", "URL", "relay", "token", "API", "HTTP", "locker", "compat"}) {
          EXPECT_EQ(entry.reason.find(term), std::string::npos) << term << " in: " << entry.reason;
        }
      } else {
        EXPECT_TRUE(entry.available) << entry.id;
        EXPECT_TRUE(entry.reason.empty()) << entry.id;
      }
    }
  }
}

TEST(BackendServiceEntriesTest, TheReasonIsInBothLanguages) {
  pp::dude::present::CustomServices services = FullCustom();
  services.llm_gateway_url.clear();
  const pp::dude::present::BackendTable table =
      pp::core::CustomBackendTable(services, pp::dude::present::BuildKind::Store);
  LoadLocale("en");
  EXPECT_EQ(Find(pp::dude::present::BackendServiceEntries(table, false), "ai")->reason,
            "This custom service has no AI address set.");
  LoadLocale("zh-Hans");
  const std::string zh = Find(pp::dude::present::BackendServiceEntries(table, false), "ai")->reason;
  EXPECT_FALSE(zh.empty());
  EXPECT_NE(zh, "This custom service has no AI address set.");
  EXPECT_NE(zh, "settings.service.ai.missing") << "the key exists in zh-Hans.json";
  LoadLocale("en");
}

TEST(BackendServiceEntriesTest, ABuiltInBackendHasEveryServiceAndAUsersOwnFeedNeedsNoneOfTheBackends) {
  LoadLocale("en");
  pp::dude::present::CompiledOrigins compiled{.prod = "https://prod.example.test", .prod_relay_id = "relay:prod"};
  for (const pp::dude::present::BackendServiceEntry& entry : pp::dude::present::BackendServiceEntries(
           pp::core::BuiltInBackendTable(pp::dude::present::BackendEnv::Prod, compiled), false)) {
    EXPECT_TRUE(entry.available) << entry.id;
  }
  pp::dude::present::CustomServices services = FullCustom();
  services.promoted_mcp_url.clear();
  const pp::dude::present::BackendTable table =
      pp::core::CustomBackendTable(services, pp::dude::present::BuildKind::Store);
  EXPECT_FALSE(Find(pp::dude::present::BackendServiceEntries(table, false), "feeds")->available);
  EXPECT_TRUE(Find(pp::dude::present::BackendServiceEntries(table, true), "feeds")->available);
}

// The settings sections put the entries in the page state the settings pages read, from the table this run latched.
TEST(BackendServiceEntriesTest, TheSettingsSectionsListThemFromTheActiveTable) {
  LoadLocale("en");
  const pp::dude::present::ScopedCompiledOriginsForTest compiled(
      pp::dude::present::CompiledOrigins{.prod = "https://prod.example.test", .prod_relay_id = "relay:prod"});
  pp::dude::present::CustomServices services = FullCustom();
  services.llm_gateway_url.clear();
  pp::core::LatchActiveBackend(pp::dude::present::BackendEnv::Custom, services);
  pp::dude::present::BootstrapResult bootstrap;
  bootstrap.config = pp::dude::present::Config::DefaultAppConfig(false);
  bootstrap.config.backend.env = "custom";
  pp::dude::present::SettingsUiState state;
  pp::dude::present::NetworkSettingsSection{}.SyncFromSession(bootstrap, state);
  ASSERT_EQ(state.backend_services.size(), 6U);
  EXPECT_FALSE(Find(state.backend_services, "ai")->available);
  EXPECT_TRUE(Find(state.backend_services, "people")->available);
  for (const char* id : {"ai"}) {
    EXPECT_FALSE(Find(state.backend_services, id)->reason.empty());
  }
  // The same list on the pages that hold the AI and feed entries.
  pp::dude::present::SettingsUiState llm_state;
  pp::dude::present::LlmSettingsSection{}.SyncFromSession(bootstrap, llm_state);
  EXPECT_FALSE(Find(llm_state.backend_services, "ai")->available);
  pp::dude::present::SettingsUiState integrations_state;
  pp::dude::present::IntegrationsSettingsSection{}.SyncFromSession(bootstrap, integrations_state);
  ASSERT_EQ(integrations_state.backend_services.size(), 6U);
  EXPECT_TRUE(Find(integrations_state.backend_services, "feeds")->available);
}

// A custom backend's account server URL names its account (profile folder, registration): the Network page does not save
// an empty one, and says why on the page.
TEST(NetworkRegistrationTest, ACustomBackendWithoutAnAccountServerUrlIsNotSaved) {
  LoadLocale("en");
  pp::dude::present::SettingsUiState state;
  state.backend_env = "custom";
  state.registration_base_url = "  ";
  EXPECT_FALSE(state.registration_required);
  // The refusal needs the saved config to be custom; Flush reads it from the store.
  pp::dude::present::SessionStore store;
  pp::dude::present::BootstrapResult bootstrap;
  bootstrap.config.backend.env = "custom";
  store.Initialize(std::move(bootstrap));
  auto flushed = pp::dude::present::NetworkSettingsSection{}.Flush(state, store);
  EXPECT_FALSE(flushed);
  EXPECT_TRUE(state.registration_required);
  EXPECT_EQ(flushed.error().message, "Enter the account server URL. A custom service can't be saved without one.");
  LoadLocale("zh-Hans");
  EXPECT_NE(pp::dude::present::Tr("settings.network.registration_required"), "settings.network.registration_required");
  LoadLocale("en");
}

// The Integrations field shows the backend's seed until the user types an address; only that address is marked as theirs
// (`set_by_user`) and saved. Clearing the field removes the entry and its marker.
TEST(IntegrationsPromotedMcpTest, OnlyAnAddressTheUserTypedIsMarkedAndClearingRemovesIt) {
  const pp::dude::present::ScopedCompiledOriginsForTest compiled(
      pp::dude::present::CompiledOrigins{.prod = "https://prod.example.test"});
  pp::core::LatchActiveBackend(pp::dude::present::BackendEnv::Prod);
  pp::dude::present::AppConfig base = pp::dude::present::Config::DefaultAppConfig(false);
  ASSERT_EQ(base.promoted_mcp.url, "https://prod.example.test/mcp");
  pp::dude::present::SettingsUiState state;
  state.promoted_mcp_url = base.promoted_mcp.url; // another field of the page was edited: the shown seed comes back
  EXPECT_FALSE(pp::dude::present::ApplyIntegrationsSettingsDraft(base, state).promoted_mcp.user_set);
  state.promoted_mcp_url = "https://mine.example.test/mcp";
  const pp::dude::present::AppConfig typed = pp::dude::present::ApplyIntegrationsSettingsDraft(base, state);
  EXPECT_TRUE(typed.promoted_mcp.user_set);
  EXPECT_EQ(typed.promoted_mcp.url, "https://mine.example.test/mcp");
  // Edited again on a later visit (the field now shows the user's own address): still theirs.
  EXPECT_TRUE(pp::dude::present::ApplyIntegrationsSettingsDraft(typed, state).promoted_mcp.user_set);
  state.promoted_mcp_url.clear();
  const pp::dude::present::AppConfig cleared = pp::dude::present::ApplyIntegrationsSettingsDraft(typed, state);
  EXPECT_FALSE(cleared.promoted_mcp.IsConfigured());
  EXPECT_FALSE(cleared.promoted_mcp.user_set);
}
