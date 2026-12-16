#pragma once

#include "config/Config.h"
#include "present/settings/SettingsUiState.h"

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

struct SettingsDraft {
  std::string llm_preset;
  std::string llm_base_url;
  std::string llm_model;
  std::string llm_api_key;
  std::string llm_api_key_env;
};

AppConfig ApplyLlmSettingsDraft(const AppConfig& base, const SettingsDraft& draft);
AppConfig ApplyIntegrationsSettingsDraft(const AppConfig& base, const SettingsUiState& state);
/**
 * A custom backend's relay or registration endpoint as its field shows it (multi-relay MR008): its relay link,
 * `base_url#relay:…`, or the base URL alone when it names no relay id.
 */
std::string EndpointLinkText(const ServiceEndpointConfig& endpoint);
/** The field's text back into `endpoint`: a relay link sets the base URL and the relay id; a bare URL clears it. */
void SetEndpointFromLinkText(ServiceEndpointConfig& endpoint, const std::string& text);

/**
 * Opens a service-prefill session on the custom-addresses page (#769): active only for a custom backend whose whole
 * services table is empty (a new one); remembers the current addresses and what each fillable field holds. Opening
 * changes no field.
 */
void BeginServicePrefill(SettingsUiState& state);
/**
 * Run on every change of a Network field while the session is open. A fillable field (account locker, client compat,
 * crash intake) the person edited or cleared since our last fill is theirs and is never filled again. When the relay or
 * registration address changed since the last check, each field still holding our last fill follows: the account locker
 * is the registration address, client compat and crash intake the relay address (as scripts/test/pp_app_lab.py
 * `lab_relay_services`, MR006), no relay id, no added path. The LLM gateway and token are never filled. Returns whether
 * a field changed.
 */
bool ApplyServicePrefill(SettingsUiState& state);

AppConfig ApplyNetworkSettingsDraft(const AppConfig& base, const SettingsUiState& state);
/**
 * The setting a release build misses to use the backend's relay (multi-relay MR008 item 4): `relay.relay_id`, or
 * `registration.relay_id` when registration is another origin; "" when nothing is missing — a developer build, the
 * compiled backend (`compiled_backend`: the build names it), or both named. Me → Network shows it; the hub does not use
 * such a relay.
 */
std::string MissingRelayIdSetting(const AppConfig& config, bool developer_build, bool compiled_backend);

} // namespace pp::dude::present
