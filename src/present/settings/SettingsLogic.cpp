#include "present/settings/SettingsLogic.h"

#include "core/base/ArgsText.h"
#include "config/Config.h"
#include "core/product/MeshRole.h"
#include "config/LlmPreset.h"
#include "core/product/BackendTable.h"
#include "core/product/DeploymentProfile.h"
#include "present/settings/SettingsUiState.h"

#include "present/types/Names.h"

#include <utility>

namespace pp::dude::present {

AppConfig ApplyLlmSettingsDraft(const AppConfig& base, const SettingsDraft& draft) {
  AppConfig config = base;

  ApplyPreset(config, draft.llm_preset, draft.llm_base_url);
  config.llm.model = draft.llm_model;

  if (!draft.llm_api_key.empty()) {
    config.llm.api_key = draft.llm_api_key;
    config.llm_api_key_env.clear();
  } else if (!draft.llm_api_key_env.empty()) {
    config.llm_api_key_env = draft.llm_api_key_env;
    config.llm.api_key.clear();
  } else if (ResolvePreset(config) == "brief" || ResolvePreset(config) == "ollama") {
    config.llm.api_key.clear();
    config.llm_api_key_env.clear();
  }

  NormalizeLlmConfig(config);
  return config;
}

AppConfig ApplyIntegrationsSettingsDraft(const AppConfig& base, const SettingsUiState& state) {
  AppConfig config = base;
  // The field shows the backend's seed until the user types an address of their own; only that is marked as theirs
  // (`set_by_user`) and saved. Clearing the field removes the entry and its marker.
  const bool typed = !state.promoted_mcp_url.empty() &&
                     (base.promoted_mcp.user_set || state.promoted_mcp_url != ActiveBackendTable().promoted_mcp_url);
  config.promoted_mcp.url = state.promoted_mcp_url;
  config.promoted_mcp.command.clear();
  config.promoted_mcp.args.clear();
  config.promoted_mcp.user_set = typed;
  if (state.promoted_mcp_url.empty()) {
    config.promoted_mcp = McpConfig{};
  }
  config.search.provider = state.search_provider.empty() ? config.search.provider : state.search_provider;

  config.mcp_servers.clear();
  int auto_id = 1;
  for (const McpServerUiState& row : state.mcp_servers) {
    if (row.url.empty() && row.command.empty()) {
      continue;
    }
    McpConfig entry;
    entry.id = row.id.empty() ? ("custom-" + std::to_string(auto_id++)) : row.id;
    entry.url = row.url;
    entry.command = row.command;
    entry.args = ParseArgsText(row.args_text);
    entry.enabled = row.enabled;
    config.mcp_servers.push_back(std::move(entry));
  }
  return config;
}

std::string EndpointLinkText(const ServiceEndpointConfig& endpoint) {
  return endpoint.relay_id.empty() ? endpoint.base_url : endpoint.base_url + "#" + endpoint.relay_id;
}

void SetEndpointFromLinkText(ServiceEndpointConfig& endpoint, const std::string& text) {
  const size_t hash = text.find('#');
  endpoint.base_url = text.substr(0, hash);
  endpoint.relay_id = hash == std::string::npos ? std::string() : text.substr(hash + 1);
}

std::string MissingRelayIdSetting(const AppConfig& config, const bool developer_build, const bool compiled_backend) {
  if (OrgRelayFirstUseAllowed(developer_build, compiled_backend)) {
    return {};
  }
  const auto trimmed = [](std::string url) {
    while (!url.empty() && url.back() == '/') {
      url.pop_back();
    }
    return url;
  };
  if (!config.relay.base_url.empty() && config.relay.relay_id.empty()) {
    return "relay.relay_id";
  }
  const bool apart = trimmed(config.registration.base_url) != trimmed(config.relay.base_url);
  if (apart && !config.registration.base_url.empty() && config.registration.relay_id.empty()) {
    return "registration.relay_id";
  }
  return {};
}

namespace {

std::string TrimBlanks(const std::string& text) {
  const size_t begin = text.find_first_not_of(" \t");
  const size_t end = text.find_last_not_of(" \t");
  return begin == std::string::npos ? std::string() : text.substr(begin, end - begin + 1);
}

// The field's address without its relay id (`#relay:…`).
std::string AddressOnly(const std::string& link_text) {
  return TrimBlanks(link_text.substr(0, link_text.find('#')));
}

} // namespace

void BeginServicePrefill(SettingsUiState& state) {
  ServicePrefillMemory memory;
  memory.active = state.backend_env == "custom" && state.service_account_locker.empty() &&
                  state.service_client_compat.empty() && state.service_llm_gateway.empty() &&
                  state.service_llm_token.empty() && state.service_crash_intake.empty() &&
                  state.service_mesh_nodes.empty() && state.service_promoted_mcp.empty();
  memory.seen_relay = AddressOnly(state.relay_base_url);
  memory.seen_registration = AddressOnly(state.registration_base_url);
  state.service_prefill = std::move(memory);
}

bool ApplyServicePrefill(SettingsUiState& state) {
  ServicePrefillMemory& memory = state.service_prefill;
  if (!memory.active) {
    return false;
  }
  struct Field {
    ServicePrefillMemory::Slot& slot;
    std::string& value;
    const std::string target;
  };
  const std::string relay = AddressOnly(state.relay_base_url);
  const std::string registration = AddressOnly(state.registration_base_url);
  Field fields[] = {{memory.account_locker, state.service_account_locker, registration},
                    {memory.client_compat, state.service_client_compat, relay},
                    {memory.crash_intake, state.service_crash_intake, relay}};
  const bool address_changed = relay != memory.seen_relay || registration != memory.seen_registration;
  bool changed = false;
  for (Field& field : fields) {
    if (field.value != field.slot.followed) {
      field.slot.touched = true; // typed over or cleared: theirs from now on
    }
    if (field.slot.touched || !address_changed || field.value == field.target) {
      continue;
    }
    field.value = field.target;
    field.slot.followed = field.target;
    changed = true;
  }
  memory.seen_relay = relay;
  memory.seen_registration = registration;
  return changed;
}

AppConfig ApplyNetworkSettingsDraft(const AppConfig& base, const SettingsUiState& state) {
  AppConfig config = base;
  const AppConfig defaults = Config::DefaultAppConfig();
  if (!state.backend_env.empty()) {
    const std::string picked = BackendEnvName(ParseBackendEnv(state.backend_env));
    if (picked != config.backend.env) {
      // A switch the user made is the new saved choice; any other save keeps the one this build cannot run.
      config.backend.env = picked;
      config.backend.unavailable_env.clear();
    }
  }
  // The URL fields are the custom backend's; prod / staging / dev derive theirs from the origin and leave them alone.
  if (state.backend_env.empty() || state.backend_env == "custom") {
    // When an origin replaced the loaded URLs, the saved copies are what the fields show and what a save writes.
    ServiceEndpointConfig& relay = config.backend.has_saved_urls ? config.backend.saved_relay : config.relay;
    DirectoryConfig& directory = config.backend.has_saved_urls ? config.backend.saved_directory : config.directory;
    ServiceEndpointConfig& registration =
        config.backend.has_saved_urls ? config.backend.saved_registration : config.registration;
    // The relay fields take relay links (MR008: the relay's address with its PeerId).
    SetEndpointFromLinkText(relay,
                            state.relay_base_url.empty() ? EndpointLinkText(defaults.relay) : state.relay_base_url);
    directory.base_url = state.directory_base_url.empty() ? defaults.directory.base_url : state.directory_base_url;
    // Settings UI edits the primary URL only; clear providers so EffectiveDirectoryProviders
    // follows base_url (N029 nd3). Advanced providers[] remain config.json / ops.
    directory.providers.clear();
    directory.transport = "http";
    SetEndpointFromLinkText(registration, state.registration_base_url.empty() ? EndpointLinkText(defaults.registration)
                                                                              : state.registration_base_url);
    // The rest of the custom backend's table (profile-model PM002): each one as typed, empty is absent (no fallback).
    const auto trimmed = [](const std::string& text) {
      const size_t begin = text.find_first_not_of(" \t");
      const size_t end = text.find_last_not_of(" \t");
      return begin == std::string::npos ? std::string() : text.substr(begin, end - begin + 1);
    };
    CustomServices& services = config.backend.services;
    services.account_locker_url = trimmed(state.service_account_locker);
    services.client_compat_url = trimmed(state.service_client_compat);
    services.llm_gateway_url = trimmed(state.service_llm_gateway);
    services.llm_token_url = trimmed(state.service_llm_token);
    services.crash_intake_url = trimmed(state.service_crash_intake);
    services.mesh_nodes_url = trimmed(state.service_mesh_nodes);
    services.promoted_mcp_url = trimmed(state.service_promoted_mcp);
  }
  config.mesh.node_enabled = (state.node_enabled != "off");
  config.mesh.capabilities.circuit_relay = (state.circuit_relay_enabled == "on");
  config.mesh.capabilities.media_relay = (state.media_relay_enabled == "on");
  config.mesh.capabilities.dht = (state.dht_enabled == "on");
  config.mesh.prefer_contacts_for_routing = (state.prefer_contacts_for_routing != "off");
  config.mesh.trusted_relays_only = (state.trusted_relays_only == "on");
  config.mesh.reachable_without_relay = (state.reachable_without_relay == "on");
  if (auto audience = mesh::DirectAudienceFromName(state.direct_connections)) {
    config.mesh.direct_connections = *audience;
  }
  NormalizeMeshConfig(config.mesh, ParseBackendEnv(config.backend.env)); // the backend picked, for the next start
  return config;
}

} // namespace pp::dude::present
