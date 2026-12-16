#include "config/Config.h"
#include "config/LlmPreset.h"
#include "present/settings/SettingsLogic.h"
#include "present/settings/SettingsUiState.h"
#include "core/base/testing/ScopedEnv.h"

#include <gtest/gtest.h>
#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <string>
#include "present/types/Names.h"

namespace {

/** PP_ORIGIN set to `value` (nullptr: unset) for the scope; its former name PP_BROWSER_ORIGIN, still read, unset. */
class ScopedOrigin {
public:
  explicit ScopedOrigin(const char* value) : origin_("PP_ORIGIN", value) {}

private:
  pp::core::test::ScopedEnv old_origin_{"PP_BROWSER_ORIGIN", nullptr};
  pp::core::test::ScopedEnv origin_;
};

constexpr const char* kOrigin = "https://backend.example.test";

} // namespace

TEST(ConfigMergeTest, LoadsDefaultsAndAppliesDrafts) {
  ScopedOrigin origin(kOrigin);
  const std::string partial_path =
      (std::filesystem::temp_directory_path() / "pp_browser_config_merge_test.json").string();
  {
    std::ofstream out(partial_path);
    out << R"json({ "llm": { "model": "custom-model" } })json";
  }

  auto config = pp::dude::present::Config::LoadFromFile(partial_path);
  ASSERT_TRUE(static_cast<bool>(config));
  EXPECT_EQ(config->llm.model, "custom-model");
  EXPECT_EQ(config->llm.base_url, "https://backend.example.test/api/llm/v1");
  EXPECT_TRUE(config->llm.require_api_key);
  EXPECT_EQ(config->relay.base_url, "https://backend.example.test/api/relay");

  const pp::dude::present::AppConfig defaults = pp::dude::present::Config::DefaultAppConfig();
  EXPECT_EQ(defaults.llm.base_url, "https://backend.example.test/api/llm/v1");
  EXPECT_TRUE(defaults.llm.require_api_key);
  EXPECT_EQ(defaults.llm.preset, "brief");
  EXPECT_EQ(defaults.theme, "themes/base.rcss");
  EXPECT_EQ(defaults.relay.base_url, "https://backend.example.test/api/relay");

  std::filesystem::remove(partial_path);

  const std::string roundtrip_path =
      (std::filesystem::temp_directory_path() / "pp_browser_config_roundtrip_test.json").string();
  pp::dude::present::AppConfig mutated = defaults;
  mutated.llm.model = "gpt-4o";
  mutated.llm.preset = "cloud";
  mutated.llm.base_url = "https://api.openai.com/v1";
  mutated.llm.require_api_key = true;
  mutated.llm.api_key = "test-key";
  ASSERT_TRUE(pp::dude::present::Config::SaveToFile(roundtrip_path, mutated));
  auto reloaded = pp::dude::present::Config::LoadFromFile(roundtrip_path);
  ASSERT_TRUE(static_cast<bool>(reloaded));
  EXPECT_EQ(reloaded->llm.model, "gpt-4o");
  EXPECT_EQ(reloaded->llm.preset, "cloud");
  EXPECT_TRUE(reloaded->llm.api_key.empty()) << "config.json never carries the key; secrets.enc does";
  std::filesystem::remove(roundtrip_path);

  pp::dude::present::AppConfig brief_config = defaults;
  pp::dude::present::ApplyPreset(brief_config, "brief", {});
  EXPECT_EQ(brief_config.llm.base_url, "https://backend.example.test/api/llm/v1");
  EXPECT_TRUE(brief_config.llm.require_api_key);
  EXPECT_EQ(brief_config.llm.preset, "brief");

  pp::dude::present::AppConfig ollama_config = defaults;
  pp::dude::present::ApplyPreset(ollama_config, "ollama", {});
  EXPECT_EQ(ollama_config.llm.base_url, "http://localhost:11434/v1");
  EXPECT_FALSE(ollama_config.llm.require_api_key);
  EXPECT_EQ(ollama_config.llm.preset, "ollama");

  pp::dude::present::AppConfig custom_config = defaults;
  custom_config.llm.preset = "custom";
  custom_config.llm.base_url = "https://proxy.example/v1";
  EXPECT_EQ(pp::dude::present::ResolvePreset(custom_config), "custom");

  pp::dude::present::SettingsDraft draft;
  draft.llm_preset = "brief";
  draft.llm_base_url = "https://backend.example.test/api/llm/v1";
  draft.llm_model = "brief"; // preset-name mistake → normalized to default
  const pp::dude::present::AppConfig brief_from_draft = pp::dude::present::ApplyLlmSettingsDraft(defaults, draft);
  EXPECT_EQ(brief_from_draft.llm.model, "xai");
  EXPECT_TRUE(brief_from_draft.llm.api_key.empty());

  pp::dude::present::SettingsDraft custom_draft;
  custom_draft.llm_preset = "custom";
  custom_draft.llm_base_url = "https://proxy.example/v1";
  custom_draft.llm_model = "my-model";
  custom_draft.llm_api_key_env = "OPENAI_API_KEY";
  const pp::dude::present::AppConfig built = pp::dude::present::ApplyLlmSettingsDraft(defaults, custom_draft);
  EXPECT_EQ(built.llm.model, "my-model");
  EXPECT_EQ(built.llm.base_url, "https://proxy.example/v1");
  EXPECT_EQ(built.llm_api_key_env, "OPENAI_API_KEY");
  EXPECT_EQ(built.llm.preset, "custom");
  EXPECT_TRUE(built.llm.require_api_key);

  pp::dude::present::SettingsDraft ollama_draft;
  ollama_draft.llm_preset = "custom";
  ollama_draft.llm_base_url = "http://192.168.1.10:11434/v1";
  ollama_draft.llm_model = "llama3.2";
  const pp::dude::present::AppConfig ollama_built = pp::dude::present::ApplyLlmSettingsDraft(defaults, ollama_draft);
  EXPECT_EQ(ollama_built.llm.base_url, "http://192.168.1.10:11434/v1");
  EXPECT_FALSE(ollama_built.llm.require_api_key);
  EXPECT_TRUE(ollama_built.llm.api_key.empty());

  pp::dude::present::AppConfig with_key = defaults;
  pp::dude::present::ApplyPreset(with_key, "cloud", {});
  with_key.llm.api_key = "saved-key";
  pp::dude::present::SettingsDraft model_only;
  model_only.llm_preset = "cloud";
  model_only.llm_base_url = with_key.llm.base_url;
  model_only.llm_model = "new-model";
  const pp::dude::present::AppConfig model_only_saved = pp::dude::present::ApplyLlmSettingsDraft(with_key, model_only);
  EXPECT_EQ(model_only_saved.llm.model, "new-model");
  EXPECT_EQ(model_only_saved.llm.api_key, "saved-key");

  pp::dude::present::SettingsUiState network_state;
  network_state.relay_base_url.clear();
  network_state.directory_base_url.clear();
  network_state.registration_base_url.clear();
  network_state.node_enabled = "off";
  const pp::dude::present::AppConfig network = pp::dude::present::ApplyNetworkSettingsDraft(defaults, network_state);
  EXPECT_EQ(network.relay.base_url, defaults.relay.base_url);
  EXPECT_EQ(network.directory.base_url, defaults.directory.base_url);
  EXPECT_EQ(network.registration.base_url, defaults.registration.base_url);
  EXPECT_FALSE(network.mesh.node_enabled);
  EXPECT_FALSE(network.mesh.bootstrap_peers.empty());

  pp::dude::present::SettingsUiState reset_node = network_state;
  reset_node.node_enabled = "on";
  const pp::dude::present::AppConfig after_reset = pp::dude::present::ApplyNetworkSettingsDraft(defaults, reset_node);
  EXPECT_TRUE(after_reset.mesh.node_enabled);
}

// projects/privacy T1: Me → Network → Direct connections saves mesh.direct_connections.
TEST(ConfigMergeTest, NetworkDraftCarriesDirectConnections) {
  const pp::dude::present::AppConfig defaults = pp::dude::present::Config::DefaultAppConfig();
  EXPECT_EQ(defaults.mesh.direct_connections, pp::mesh::DirectAudience::Contacts);
  pp::dude::present::SettingsUiState state;
  state.direct_connections = "friendly";
  EXPECT_EQ(pp::dude::present::ApplyNetworkSettingsDraft(defaults, state).mesh.direct_connections,
            pp::mesh::DirectAudience::Friendly);
  EXPECT_FALSE(pp::dude::present::ApplyNetworkSettingsDraft(defaults, state).mesh.trusted_relays_only);
  state.trusted_relays_only = "on";
  EXPECT_TRUE(pp::dude::present::ApplyNetworkSettingsDraft(defaults, state).mesh.trusted_relays_only);
  EXPECT_FALSE(pp::dude::present::ApplyNetworkSettingsDraft(defaults, state).mesh.reachable_without_relay)
      << "off by default";
  state.reachable_without_relay = "on";
  EXPECT_TRUE(pp::dude::present::ApplyNetworkSettingsDraft(defaults, state).mesh.reachable_without_relay);
  state.direct_connections = "strangers"; // not a choice: the saved value stands
  EXPECT_EQ(pp::dude::present::ApplyNetworkSettingsDraft(defaults, state).mesh.direct_connections,
            pp::mesh::DirectAudience::Contacts);
}

TEST(ConfigMergeTest, NetworkDraftCarriesBackendChoiceAndKeepsCustomUrlsWhenNotCustom) {
  pp::dude::present::AppConfig base = pp::dude::present::Config::DefaultAppConfig();
  base.relay.base_url = "https://custom.example.test/api/relay";
  pp::dude::present::SettingsUiState state;
  state.backend_env = "prod";
  state.relay_base_url = "https://typed.example.test/api/relay";
  const pp::dude::present::AppConfig prod = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
  EXPECT_EQ(prod.backend.env, "prod");
  EXPECT_EQ(prod.relay.base_url, "https://custom.example.test/api/relay") << "URL fields belong to custom only";

  state.backend_env = "custom";
  const pp::dude::present::AppConfig custom = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
  EXPECT_EQ(custom.backend.env, "custom");
  EXPECT_EQ(custom.relay.base_url, "https://typed.example.test/api/relay");
}

// Release-compatibility RC022: a saved choice this build cannot run (a tester build's `prod`) is kept by every save but
// a switch the user makes; the switch is the new saved choice.
TEST(ConfigMergeTest, OnlyAUsersSwitchReplacesASavedChoiceThisBuildCannotRun) {
  pp::dude::present::AppConfig base = pp::dude::present::Config::DefaultAppConfig();
  base.backend.env = "staging";          // what runs
  base.backend.unavailable_env = "prod"; // what the file says
  pp::dude::present::SettingsUiState state;
  state.backend_env = "staging"; // the row shows what runs; another network setting changed
  state.node_enabled = "off";
  const pp::dude::present::AppConfig kept = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
  EXPECT_EQ(kept.backend.env, "staging");
  EXPECT_EQ(kept.backend.unavailable_env, "prod") << "not rewritten by a save that switched nothing";
  EXPECT_FALSE(kept.mesh.node_enabled);

  state.backend_env = "dev";
  const pp::dude::present::AppConfig switched = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
  EXPECT_EQ(switched.backend.env, "dev");
  EXPECT_TRUE(switched.backend.unavailable_env.empty()) << "the user's switch is the saved choice";
}

TEST(ConfigMergeTest, NetworkDraftWritesCustomUrlsToTheSavedCopyWhenAnOriginReplacedThem) {
  pp::dude::present::AppConfig base = pp::dude::present::Config::DefaultAppConfig();
  base.backend.has_saved_urls = true;
  base.relay.base_url = "https://derived.example.test/api/relay";
  pp::dude::present::SettingsUiState state;
  state.backend_env = "custom";
  state.relay_base_url = "https://typed.example.test/api/relay";
  const pp::dude::present::AppConfig out = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
  EXPECT_EQ(out.backend.saved_relay.base_url, "https://typed.example.test/api/relay");
  EXPECT_EQ(out.relay.base_url, "https://derived.example.test/api/relay");
}

// Multi-relay MR008: the custom backend's relay and registration fields take relay links (the relay's address with its
// relay id after `#`); a bare URL names none, so the old relay id (another relay's) does not stay with a new URL.
TEST(ConfigMergeTest, TheCustomRelayFieldsTakeRelayLinks) {
  const pp::dude::present::AppConfig defaults = pp::dude::present::Config::DefaultAppConfig();
  pp::dude::present::SettingsUiState state;
  state.backend_env = "custom";
  state.relay_base_url = "https://relay.example.test/api/relay#relay:AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8";
  state.registration_base_url = "https://other.example.test/api/relay";
  const pp::dude::present::AppConfig saved = pp::dude::present::ApplyNetworkSettingsDraft(defaults, state);
  EXPECT_EQ(saved.relay.base_url, "https://relay.example.test/api/relay");
  EXPECT_EQ(saved.relay.relay_id, "relay:AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8");
  EXPECT_EQ(saved.registration.base_url, "https://other.example.test/api/relay");
  EXPECT_TRUE(saved.registration.relay_id.empty());
  EXPECT_EQ(pp::dude::present::EndpointLinkText(saved.relay), state.relay_base_url) << "the field shows the link again";
}

// MR008 item 4: a release build's custom backend whose relay names no relay ID is not used, and Me → Network says
// which setting is missing; a developer build, or the compiled backend, takes it on first use instead.
TEST(ConfigMergeTest, AReleaseBuildsCustomRelayWithoutItsIdIsNamedAsMissing) {
  pp::dude::present::AppConfig config;
  config.relay.base_url = "https://relay.example.test/api/relay";
  config.registration.base_url = "https://relay.example.test/api/relay/";
  EXPECT_EQ(pp::dude::present::MissingRelayIdSetting(config, false, false), "relay.relay_id");
  EXPECT_EQ(pp::dude::present::MissingRelayIdSetting(config, true, false), "")
      << "a developer build: first use, warned";
  EXPECT_EQ(pp::dude::present::MissingRelayIdSetting(config, false, true), "")
      << "the compiled backend: the build's relay id";
  config.relay.relay_id = "relay:AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8";
  EXPECT_EQ(pp::dude::present::MissingRelayIdSetting(config, false, false), "")
      << "the same origin: the relay's id serves";
  config.registration.base_url = "https://accounts.example.test/api/relay";
  EXPECT_EQ(pp::dude::present::MissingRelayIdSetting(config, false, false), "registration.relay_id")
      << "another origin";
  config.registration.relay_id = "relay:AQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQE";
  EXPECT_EQ(pp::dude::present::MissingRelayIdSetting(config, false, false), "");
}

// profile-model P2b (#753): the Network page edits a custom backend's whole table, each service by its own address; an
// empty one is absent. A built-in backend's page writes none of them.
TEST(ConfigMergeTest, TheCustomPageWritesTheWholeTableEmptyIsAbsent) {
  pp::dude::present::AppConfig base = pp::dude::present::Config::DefaultAppConfig();
  base.backend.env = "custom";
  pp::dude::present::SettingsUiState state;
  state.backend_env = "custom";
  state.relay_base_url = "https://custom.example.test/api/relay";
  state.registration_base_url = "https://custom.example.test/api/relay";
  state.service_account_locker = " https://locker.example.test/api/relay ";
  state.service_llm_gateway = "https://llm.example.test/api/llm/v1";
  state.service_crash_intake = "";
  const pp::dude::present::AppConfig saved = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
  EXPECT_EQ(saved.backend.services.account_locker_url, "https://locker.example.test/api/relay") << "trimmed";
  EXPECT_EQ(saved.backend.services.llm_gateway_url, "https://llm.example.test/api/llm/v1");
  EXPECT_TRUE(saved.backend.services.crash_intake_url.empty()) << "absent: no fallback";
  EXPECT_TRUE(saved.backend.services.client_compat_url.empty());

  pp::dude::present::SettingsUiState prod = state;
  prod.backend_env = "prod";
  base.backend.env = "prod";
  EXPECT_TRUE(pp::dude::present::ApplyNetworkSettingsDraft(base, prod).backend.services.account_locker_url.empty())
      << "a built-in backend's page leaves the custom table alone";
}

// #769: a new custom backend's service fields follow its own addresses, as scripts/test/pp_app_lab.py
// lab_relay_services places them (MR006): the account locker at the registration URL, client compat and crash intake at
// the relay URL; the LLM gateway and token are never filled.
namespace {
pp::dude::present::SettingsUiState NewCustomPage() {
  pp::dude::present::SettingsUiState state;
  state.backend_env = "custom";
  pp::dude::present::BeginServicePrefill(state);
  return state;
}
} // namespace

TEST(ServicePrefillTest, BothAddressesFillTheThreeFieldsAndNeverTheLlmOnes) {
  pp::dude::present::SettingsUiState state = NewCustomPage();
  state.relay_base_url = "https://relay.example.test/api/relay#relay:AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8";
  state.registration_base_url = "https://accounts.example.test/api/relay";
  EXPECT_TRUE(pp::dude::present::ApplyServicePrefill(state));
  EXPECT_EQ(state.service_account_locker, "https://accounts.example.test/api/relay");
  EXPECT_EQ(state.service_client_compat, "https://relay.example.test/api/relay") << "no relay id";
  EXPECT_EQ(state.service_crash_intake, "https://relay.example.test/api/relay");
  EXPECT_TRUE(state.service_llm_gateway.empty());
  EXPECT_TRUE(state.service_llm_token.empty());
  EXPECT_TRUE(state.service_mesh_nodes.empty());
  EXPECT_TRUE(state.service_promoted_mcp.empty());
  const pp::dude::present::AppConfig saved =
      pp::dude::present::ApplyNetworkSettingsDraft(pp::dude::present::Config::DefaultAppConfig(), state);
  EXPECT_EQ(saved.backend.services.account_locker_url, "https://accounts.example.test/api/relay");
  EXPECT_EQ(saved.backend.services.client_compat_url, "https://relay.example.test/api/relay");
  EXPECT_TRUE(saved.backend.services.llm_gateway_url.empty());
  EXPECT_TRUE(saved.backend.services.llm_token_url.empty());
}

TEST(ServicePrefillTest, OnlyTheRegistrationAddressFillsOnlyTheLocker) {
  pp::dude::present::SettingsUiState state = NewCustomPage();
  state.registration_base_url = " https://accounts.example.test/api/relay ";
  EXPECT_TRUE(pp::dude::present::ApplyServicePrefill(state));
  EXPECT_EQ(state.service_account_locker, "https://accounts.example.test/api/relay") << "trimmed";
  EXPECT_TRUE(state.service_client_compat.empty());
  EXPECT_TRUE(state.service_crash_intake.empty());
}

TEST(ServicePrefillTest, AClearedFieldStaysClearedWhateverIsEditedAfter) {
  pp::dude::present::SettingsUiState state = NewCustomPage();
  state.relay_base_url = "https://relay.example.test/api/relay";
  state.registration_base_url = "https://relay.example.test/api/relay";
  pp::dude::present::ApplyServicePrefill(state);
  state.service_crash_intake.clear(); // the person cleared it
  EXPECT_FALSE(pp::dude::present::ApplyServicePrefill(state));
  EXPECT_TRUE(state.service_crash_intake.empty());
  state.relay_base_url = "https://other.example.test/api/relay";
  pp::dude::present::ApplyServicePrefill(state);
  EXPECT_TRUE(state.service_crash_intake.empty()) << "still theirs after the relay address changed";
  EXPECT_EQ(state.service_client_compat, "https://other.example.test/api/relay") << "the untouched one follows";
}

TEST(ServicePrefillTest, AnEditedFieldStaysAndTheOthersFollowAChangedRelayAddress) {
  pp::dude::present::SettingsUiState state = NewCustomPage();
  state.relay_base_url = "https://relay.example.test/api/relay";
  state.registration_base_url = "https://accounts.example.test/api/relay";
  pp::dude::present::ApplyServicePrefill(state);
  state.service_client_compat = "https://compat.example.test/v1"; // typed over
  state.relay_base_url = "https://relay2.example.test/api/relay";
  EXPECT_TRUE(pp::dude::present::ApplyServicePrefill(state));
  EXPECT_EQ(state.service_client_compat, "https://compat.example.test/v1");
  EXPECT_EQ(state.service_crash_intake, "https://relay2.example.test/api/relay");
  EXPECT_EQ(state.service_account_locker, "https://accounts.example.test/api/relay") << "its address did not change";
}

TEST(ServicePrefillTest, AFieldTypedBeforeAnyAddressIsTheirsToo) {
  pp::dude::present::SettingsUiState state = NewCustomPage();
  state.service_account_locker = "https://locker.example.test/api/relay";
  state.registration_base_url = "https://accounts.example.test/api/relay";
  pp::dude::present::ApplyServicePrefill(state);
  EXPECT_EQ(state.service_account_locker, "https://locker.example.test/api/relay");
}

TEST(ServicePrefillTest, AnExistingBackendOpenedAndSavedWithoutEditsKeepsItsTableByteForByte) {
  // A saved custom backend, with a table or without: opening the page and an unrelated field change fill nothing.
  for (const bool with_table : {true, false}) {
    pp::dude::present::AppConfig base = pp::dude::present::Config::DefaultAppConfig();
    base.backend.env = "custom";
    base.relay.base_url = "https://relay.example.test/api/relay";
    base.registration.base_url = "https://accounts.example.test/api/relay";
    if (with_table) {
      base.backend.services.account_locker_url = "https://locker.example.test/api/relay";
      base.backend.services.llm_gateway_url = "https://llm.example.test/api/llm/v1";
    }
    pp::dude::present::SettingsUiState state;
    state.backend_env = "custom";
    state.relay_base_url = pp::dude::present::EndpointLinkText(base.relay);
    state.directory_base_url = base.directory.base_url;
    state.registration_base_url = pp::dude::present::EndpointLinkText(base.registration);
    state.service_account_locker = base.backend.services.account_locker_url;
    state.service_llm_gateway = base.backend.services.llm_gateway_url;
    pp::dude::present::BeginServicePrefill(state);
    EXPECT_EQ(state.service_prefill.active, !with_table) << "a table that names anything is never filled over";
    EXPECT_FALSE(pp::dude::present::ApplyServicePrefill(state)) << "no address changed";
    const pp::dude::present::AppConfig out = pp::dude::present::ApplyNetworkSettingsDraft(base, state);
    EXPECT_EQ(out.backend.services.account_locker_url, base.backend.services.account_locker_url);
    EXPECT_EQ(out.backend.services.client_compat_url, base.backend.services.client_compat_url);
    EXPECT_EQ(out.backend.services.crash_intake_url, base.backend.services.crash_intake_url);
    EXPECT_EQ(out.backend.services.llm_gateway_url, base.backend.services.llm_gateway_url);
  }
}

TEST(ServicePrefillTest, ABuiltInBackendPageIsNeverFilled) {
  pp::dude::present::SettingsUiState state;
  state.backend_env = "prod";
  pp::dude::present::BeginServicePrefill(state);
  state.relay_base_url = "https://relay.example.test/api/relay";
  EXPECT_FALSE(pp::dude::present::ApplyServicePrefill(state));
  EXPECT_TRUE(state.service_client_compat.empty());
}
