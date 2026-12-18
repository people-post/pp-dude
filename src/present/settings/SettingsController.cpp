#include <stdexcept>
#include "present/AccountGate.h"
#include "present/ErrorText.h"
#include "view/ViewSystem.h"
#include "present/settings/SettingsController.h"

#include "core/crypto/CryptoConstants.h"
#include "core/product/DeploymentProfile.h"
#include "core/product/DevTools.h"
#include "platform/NativeFileDialog.h"

#include "core/product/AppPaths.h"
#include "config/BackendProfile.h"
#include "config/LlmPreset.h"
#include "core/types/SchemaVersion.h"
#include "config/SessionStore.h"
#include "i18n/LocalizationService.h"
#include "core/net/ClientCompat.h"
#include "common/runtime/AppRuntime.h"
#include "view/ContextMenuHost.h"
#include "view/TapAnchor.h"
#include "view/ViewCatalog.h"
#include "present/settings/AppearanceSettingsSection.h"
#include "present/settings/BackendChoices.h"
#include "present/settings/NodeRelays.h"
#include "present/settings/ReachabilityNudge.h"
#include "present/settings/StorageSettingsSection.h"
#include "present/settings/SettingsLogic.h"
#include "present/settings/SettingsPages.h"
#include "present/settings/SettingsPortsViews.h"
#include "view/shell/MascotPack.h"
#include "present/settings/ProfileSettingsSection.h"
#include "present/UnlockEnsurePorts.h"
#include "present/settings/SecuritySettingsSection.h"
#include "view/UiEditSession.h"
#include "view/UserFeedback.h"
#include "present/BlobQuotaRecoveryFlow.h"
#include "core/error/AppError.h"
#include "core/product/Platform.h"
#include "platform/PlatformShare.h"
#include "core/runtime/AppLifecycle.h"
#include "platform/ui/CloseRequestPolicy.h"
#include "platform/ui/RmlUi_Backend.h"
#include "present/settings/AboutSettingsSection.h"
#include "present/AccountInvite.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include <SDL3/SDL.h>

#include <filesystem>
#include <functional>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

bool IsMacOs() {
  return ViewOnMac();
}

constexpr uint64_t kDebounceMs = 500;
constexpr uint64_t kToastSuppressMs = 2000;

std::string ReachabilityStatusLabel(SettingsReachabilityView::Status status) {
  switch (status) {
    case SettingsReachabilityView::Status::Checking:
      return ViewText("settings.network.reachability.checking");
    case SettingsReachabilityView::Status::Reachable:
      return ViewText("settings.network.reachability.reachable");
    case SettingsReachabilityView::Status::OutboundOnly:
      return ViewText("settings.network.reachability.outbound_only");
    case SettingsReachabilityView::Status::Blocked:
      return ViewText("settings.network.reachability.blocked");
    case SettingsReachabilityView::Status::Unknown:
    default:
      return ViewText("settings.network.reachability.unknown");
  }
}

std::string ReachabilitySummary(const SettingsReachabilityView& view) {
  switch (view.status) {
    case SettingsReachabilityView::Status::Checking:
      return ViewText("settings.network.reachability.summary_checking");
    case SettingsReachabilityView::Status::Reachable:
      if (view.has_global_ipv6 && view.dial_back_ok) {
        return ViewText("settings.network.reachability.summary_reachable_ipv6");
      }
      if (view.upnp_mapped) {
        return ViewText("settings.network.reachability.summary_reachable_upnp");
      }
      return ViewText("settings.network.reachability.summary_reachable");
    case SettingsReachabilityView::Status::OutboundOnly:
      return ViewText("settings.network.reachability.summary_outbound_only");
    case SettingsReachabilityView::Status::Blocked:
      return ViewText("settings.network.reachability.summary_blocked");
    case SettingsReachabilityView::Status::Unknown:
    default:
      return ViewText("settings.network.reachability.summary_unknown");
  }
}

std::string BackendDisplayLabel(const std::string& env) {
  return ViewText("settings.network.backend." + std::string(BackendEnvName(ParseBackendEnv(env))));
}

constexpr const char* kLlmPresetIds[] = {"brief", "cloud", "ollama", "custom"};

std::string LlmPresetDisplayLabel(const std::string& preset) {
  return ViewText("settings.llm.preset_" + preset);
}

std::string DirectConnectionsDisplayLabel(const std::string& audience) {
  const auto parsed = mesh::DirectAudienceFromName(audience);
  return ViewText(std::string("settings.network.direct_connections.") +
                  mesh::DirectAudienceName(parsed.value_or(mesh::DirectAudience::Contacts)));
}

} // namespace

SettingsController::SettingsController() {
  redirectLogger("SettingsController");
  foreground_listener_ = AppLifecycle::AddForegroundListener([this]() {
    RefreshBannerTip();
    RefreshNotificationTips();
    OnForegrounded();
  });
  section_handlers_.push_back(std::make_unique<ProfileSettingsSection>());
  for (auto& section : CreateSettingsSections()) {
    section_handlers_.push_back(std::move(section));
  }
  section_handlers_.push_back(std::make_unique<SecuritySettingsSection>());
  for (const std::unique_ptr<SettingsSectionHandler>& handler : section_handlers_) {
    section_handlers_by_id_[handler->Id()] = handler.get();
  }
  // Section titles use ViewText(); catalogs load later in Application::Initialize.
  // Application calls RefreshLocalizedChrome() after LoadFromAssets + BindCommands.
}

SettingsController::~SettingsController() {
  *alive_ = false;
  AppLifecycle::RemoveListener(foreground_listener_);
}

void SettingsController::RefreshBannerTip() {
  QueryBannerStyle([this, alive = alive_](BannerStyle style) {
    if (!*alive) {
      return;
    }
    const bool show = ShowCallBannerTip(style);
    if (show == bindings().call_banner_tip_available) {
      return;
    }
    bindings().call_banner_tip_available = show;
    model_.Dirty("call_banner_tip_available");
  });
}

void SettingsController::RefreshNotificationTips() {
  QueryNotificationHealth([this, alive = alive_](NotificationHealth health) {
    if (!*alive) {
      return;
    }
    last_health_ = health;
    ApplyNotificationTips();
  });
}

void SettingsController::ApplyNotificationTips() {
  const NotificationTips tips = ComputeNotificationTips(last_health_, bindings().stay_connected == "on");
  auto set = [this](bool& slot, bool value, const char* name) {
    if (slot != value) {
      slot = value;
      model_.Dirty(name);
    }
  };
  set(bindings().tip_notifications_blocked, tips.notifications_blocked, "tip_notifications_blocked");
  set(bindings().tip_silenced, tips.silenced, "tip_silenced");
  set(bindings().tip_battery, tips.battery, "tip_battery");
  set(bindings().tip_autostart, tips.autostart, "tip_autostart");
  set(bindings().stay_help_plain, tips.stay_help == PushGap::None, "stay_help_plain");
  set(bindings().stay_help_build, tips.stay_help == PushGap::BuildHasNone, "stay_help_build");
  set(bindings().stay_help_no_google, tips.stay_help == PushGap::NoGoogleServices, "stay_help_no_google");
}

void SettingsController::BindCommands(SettingsCommands commands) {
  commands_ = std::move(commands);
  if (auto* profile = dynamic_cast<ProfileSettingsSection*>(FindHandler("profile"))) {
    profile->BindPorts(&commands_);
  }
  if (auto* appearance = dynamic_cast<AppearanceSettingsSection*>(FindHandler("appearance"))) {
    appearance->BindPorts(&commands_);
  }
  if (auto* security = dynamic_cast<SecuritySettingsSection*>(FindHandler("security"))) {
    security->BindPorts(&commands_);
  }
}

void SettingsController::BindShellNavigation(ShellNavigationPorts ports) {
  shell_navigation_ = std::move(ports);
}

void SettingsController::BindOpenHomeEdit(std::function<void()> open) {
  open_home_edit_ = std::move(open);
}

void SettingsController::ReconnectAccount(std::function<void(bool ok)> done) {
  profile_actions_.Register(/*quiet_success=*/true, std::move(done));
}

void SettingsController::BindRunWhenRegistrationIdle(
    std::function<void(SettingsProfileActions::RegistrationSlotRun)> run) {
  profile_actions_.BindRunWhenRegistrationIdle(std::move(run));
}

void SettingsController::OnMessagingTornDown() {
  profile_actions_.OnMessagingTornDown();
}

void SettingsController::OnProfileReset() {
  const SettingsUiState fresh;
  ui_state_.profile_nickname = fresh.profile_nickname;
  ui_state_.profile_peer_id = fresh.profile_peer_id;
  ui_state_.profile_account_id = fresh.profile_account_id;
  ui_state_.profile_registered = fresh.profile_registered;
  ui_state_.profile_registration_status = fresh.profile_registration_status;
  ui_state_.profile_registration_expires = fresh.profile_registration_expires;
  ui_state_.profile_register_label = fresh.profile_register_label;
  ui_state_.profile_show_register = fresh.profile_show_register;
  ui_state_.profile_register_primary = fresh.profile_register_primary;
  ui_state_.profile_show_rotate = fresh.profile_show_rotate;
  ui_state_.profile_icon_src = fresh.profile_icon_src;
  ui_state_.profile_has_icon = fresh.profile_has_icon;
  ui_state_.profile_icon_uploading = fresh.profile_icon_uploading;
  ui_state_.profile_show_clear_icon = fresh.profile_show_clear_icon;
  ui_state_.profile_avatar_letter = fresh.profile_avatar_letter;
  ui_state_.profile_avatar_tone = fresh.profile_avatar_tone;
  // The name field's baseline too, so the next load (the new account's) is not taken for an edit of the old name.
  UiEditSession::Instance().OnLoaded(kUiFieldProfileNickname, "");
  // The wide layout's right pane (a section such as Storage) and what was waiting to be saved belong to the old account
  // too: nothing is flushed into the new profile, and the next visit to Me opens on the list.
  dirty_sections_.clear();
  quiet_sections_.clear();
  debounce_deadline_ms_ = 0;
  screen().show_detail = false;
  screen().selected_id.clear();
  screen().selected_title.clear();
  screen().status = "";
  ResetSecurityPage();
  storage_manager_.Reset();
  if (shell_navigation_.clear_local_back) {
    shell_navigation_.clear_local_back("settings_detail");
  }
  // The new profile's switches (the reset put the profile's preferences back to their defaults): the Help switch back
  // to off, and the section list without the Advanced row (screen().selected_id was cleared above, so no page is left open on
  // a section that is gone). Without the rebuild the row stayed listed and opened an empty page until a relaunch.
  if (commands_.session_store) {
    const BootstrapResult& bootstrap = Store().Snapshot();
    ui_state_.show_advanced_settings = bootstrap.profile_prefs.show_advanced_settings ? "on" : "off";
    ui_state_.show_tester_options = bootstrap.machine_prefs.show_tester_options ? "on" : "off";
    ui_state_.close_action = bootstrap.machine_prefs.close_action;
    ui_state_.close_action_label = CloseActionDisplayLabel(ui_state_.close_action);
  }
  InitSections();
  PushUiStateToBindings();
  DirtyAll(/*include_profile_nickname=*/true);
}

void SettingsController::BindShowMyQr(std::function<void()> show) {
  profile_actions_.BindShowMyQr(std::move(show));
}

void SettingsController::BindOpenUiPerfTest(std::function<void()> open) {
  open_ui_perf_test_ = std::move(open);
}

void SettingsController::BindSimulateChatsLink(std::function<void(const std::string& state)> simulate) {
  simulate_chats_link_ = std::move(simulate);
}

void SettingsController::BindShellFeedback(ShellFeedbackPorts ports) {
  shell_feedback_ = std::move(ports);
}

ShellChromeSnapshot SettingsController::ChromeSnapshot() const {
  if (shell_navigation_.snapshot) {
    return shell_navigation_.snapshot();
  }
  return {};
}

void SettingsController::BindUnlockEnsure(UnlockEnsurePorts ports) {
  unlock_ensure_ = std::move(ports);
}

void SettingsController::BindPinPrompt(PinPromptPorts ports) {
  pin_prompt_ = std::move(ports);
}

SettingsCommands& SettingsController::Commands() {
  return commands_;
}

const SettingsCommands& SettingsController::Commands() const {
  return commands_;
}

SessionStore& SettingsController::Store() {
  if (!commands_.session_store) {
    throw std::runtime_error("SettingsController session_store port not bound");
  }
  return commands_.session_store();
}

SettingsSectionHandler* SettingsController::FindHandler(const std::string& section_id) {
  const auto it = section_handlers_by_id_.find(section_id);
  return it == section_handlers_by_id_.end() ? nullptr : it->second;
}

const SettingsSectionHandler* SettingsController::FindHandler(const std::string& section_id) const {
  const auto it = section_handlers_by_id_.find(section_id);
  return it == section_handlers_by_id_.end() ? nullptr : it->second;
}

void SettingsController::InitSections() {
  screen().sections.clear();
  // Advanced is listed (and so reachable) only while "show advanced settings" is on (Me → Help); Test options only
  // while the tester switch is on (five taps on the version).
  for (const SettingsPage* page :
       ListedSettingsPages(ui_state_.show_advanced_settings == "on", ui_state_.show_tester_options == "on")) {
    screen().sections.push_back(
        {.id = page->id, .title = ViewText(page->title_key).c_str(), .subtitle = "", .group = page->home_group});
  }
}

void SettingsController::PullBindingsToUiState() {
  ui_state_.llm_preset = bindings().llm_preset.c_str();
  ui_state_.llm_base_url = bindings().llm_base_url.c_str();
  ui_state_.llm_model = bindings().llm_model.c_str();
  ui_state_.llm_api_key = bindings().llm_api_key.c_str();
  ui_state_.llm_api_key_env = bindings().llm_api_key_env.c_str();
  ui_state_.promoted_mcp_url = bindings().promoted_mcp_url.c_str();
  ui_state_.search_provider = bindings().search_provider.c_str();
  ui_state_.relay_base_url = bindings().relay_base_url.c_str();
  ui_state_.directory_base_url = bindings().directory_base_url.c_str();
  ui_state_.registration_base_url = bindings().registration_base_url.c_str();
  ui_state_.service_account_locker = bindings().service_account_locker.c_str();
  ui_state_.service_client_compat = bindings().service_client_compat.c_str();
  ui_state_.service_llm_gateway = bindings().service_llm_gateway.c_str();
  ui_state_.service_llm_token = bindings().service_llm_token.c_str();
  ui_state_.service_crash_intake = bindings().service_crash_intake.c_str();
  ui_state_.service_mesh_nodes = bindings().service_mesh_nodes.c_str();
  ui_state_.service_promoted_mcp = bindings().service_promoted_mcp.c_str();
  ui_state_.node_enabled = bindings().node_enabled.c_str();
  ui_state_.show_node_toggle = bindings().show_node_toggle;
  ui_state_.amp_listen_multiaddr = bindings().amp_listen_multiaddr.c_str();
  ui_state_.mesh_status_message = bindings().mesh_status_message.c_str();
  ui_state_.reachability_status_label = bindings().reachability_status_label.c_str();
  ui_state_.reachability_summary = bindings().reachability_summary.c_str();
  ui_state_.reachability_help_kind = bindings().reachability_help_kind.c_str();
  ui_state_.show_connection_card = bindings().show_connection_card;
  ui_state_.show_reachability_help = bindings().show_reachability_help;
  ui_state_.circuit_relay_enabled = bindings().circuit_relay_enabled.c_str();
  ui_state_.show_circuit_relay_toggle = bindings().show_circuit_relay_toggle;
  ui_state_.media_relay_enabled = bindings().media_relay_enabled.c_str();
  ui_state_.show_media_relay_toggle = bindings().show_media_relay_toggle;
  ui_state_.dht_enabled = bindings().dht_enabled.c_str();
  ui_state_.show_dht_toggle = bindings().show_dht_toggle;
  ui_state_.prefer_contacts_for_routing = bindings().prefer_contacts_for_routing.c_str();
  ui_state_.backend_env = bindings().backend_env.c_str();
  ui_state_.direct_connections = bindings().direct_connections.c_str();
  ui_state_.trusted_relays_only = bindings().trusted_relays_only.c_str();
  ui_state_.reachable_without_relay = bindings().reachable_without_relay.c_str();
  ui_state_.show_prefer_contacts_toggle = bindings().show_prefer_contacts_toggle;
  ui_state_.profile_nickname = bindings().profile_nickname.c_str();
  ui_state_.profile_peer_id = bindings().profile_peer_id.c_str();
  ui_state_.profile_account_id = bindings().profile_account_id.c_str();
  ui_state_.profile_registered = bindings().profile_registered.c_str();
  ui_state_.profile_registration_status = bindings().profile_registration_status.c_str();
  ui_state_.profile_registration_expires = bindings().profile_registration_expires.c_str();
  ui_state_.profile_register_label = bindings().profile_register_label.c_str();
  ui_state_.profile_show_register = bindings().profile_show_register;
  ui_state_.profile_register_primary = bindings().profile_register_primary;
  ui_state_.profile_show_rotate = bindings().profile_show_rotate;
  ui_state_.profile_icon_src = bindings().profile_icon_src.c_str();
  ui_state_.profile_has_icon = bindings().profile_has_icon;
  ui_state_.profile_icon_uploading = bindings().profile_icon_uploading;
  ui_state_.profile_show_clear_icon = bindings().profile_show_clear_icon;
  ui_state_.profile_avatar_letter = bindings().profile_avatar_letter.c_str();
  ui_state_.profile_avatar_tone = bindings().profile_avatar_tone;
  ui_state_.auto_renew_registration = bindings().auto_renew_registration.c_str();
  ui_state_.show_notifications = bindings().show_notifications.c_str();
  ui_state_.show_notification_preview = bindings().show_notification_preview.c_str();
  ui_state_.stay_connected = bindings().stay_connected.c_str();
  ui_state_.lan_discovery = bindings().lan_discovery.c_str();
  ui_state_.brief_llm_key_masked = bindings().brief_llm_key_masked.c_str();
  ui_state_.appearance = bindings().appearance.c_str();
  ui_state_.appearance_label = bindings().appearance_label.c_str();
  ui_state_.language = bindings().language.c_str();
  ui_state_.language_label = bindings().language_label.c_str();
  ui_state_.reduce_transparency = bindings().reduce_transparency.c_str();
  ui_state_.call_diagnostics = bindings().call_diagnostics.c_str();
  ui_state_.home_show_dynamic = bindings().home_show_dynamic.c_str();
  ui_state_.home_animated_logo = bindings().home_animated_logo.c_str();
  ui_state_.show_advanced_settings = bindings().show_advanced_settings.c_str();
  ui_state_.show_tester_options = bindings().show_tester_options.c_str();
  ui_state_.close_action = bindings().close_action.c_str();
  ui_state_.close_action_label = bindings().close_action_label.c_str();
  ui_state_.pin_protection_status = bindings().pin_protection_status.c_str();
  ui_state_.pin_protection_is_default = bindings().pin_protection_is_default;
  ui_state_.pin_protection_not_setup = bindings().pin_protection_not_setup;
  ui_state_.security_can_change_pin = bindings().security_can_change_pin;
  ui_state_.security_can_export_link = bindings().security_can_export_link;
  ui_state_.security_has_recovery_phrase = bindings().security_has_recovery_phrase;
  ui_state_.unlock_grace_minutes = bindings().unlock_grace_minutes;
  ui_state_.unlock_grace_label = bindings().unlock_grace_label.c_str();
  ui_state_.security_grace_shown = bindings().security_grace_shown;
  ui_state_.security_biometric_shown = bindings().security_biometric_shown;
  ui_state_.security_biometric_on = bindings().security_biometric_on;
  ui_state_.security_biometric_label = bindings().security_biometric_label.c_str();
  ui_state_.security_screen_protection_shown = bindings().security_screen_protection_shown;
  ui_state_.security_screen_protection_on = bindings().security_screen_protection_on;
  ui_state_.security_screen_protection_hint = bindings().security_screen_protection_hint.c_str();
  ui_state_.group_invite_policy = bindings().group_invite_policy.c_str();
  ui_state_.group_invite_policy_label = bindings().group_invite_policy_label.c_str();
  ui_state_.call_invite_policy = bindings().call_invite_policy.c_str();
  ui_state_.call_invite_policy_label = bindings().call_invite_policy_label.c_str();
  ui_state_.attachment_download_policy = bindings().attachment_download_policy.c_str();
  ui_state_.attachment_download_policy_label = bindings().attachment_download_policy_label.c_str();
  ui_state_.attachment_auto_on_wifi = bindings().attachment_auto_on_wifi.c_str();
  ui_state_.attachment_auto_on_cellular = bindings().attachment_auto_on_cellular.c_str();
  ui_state_.tool_permissions_summary = bindings().tool_permissions_summary.c_str();
  ui_state_.tool_permissions_has_saved = bindings().tool_permissions_has_saved;

  ui_state_.mcp_servers.clear();
  ui_state_.mcp_servers.reserve(bindings().mcp_servers.size());
  for (const McpServerRow& row : bindings().mcp_servers) {
    ui_state_.mcp_servers.push_back({.id = row.id.c_str(),
                                     .url = row.url.c_str(),
                                     .command = row.command.c_str(),
                                     .args_text = row.args_text.c_str(),
                                     .enabled = row.enabled});
  }
}

void SettingsController::PushUiStateToBindings() {
  bindings().llm_preset = ui_state_.llm_preset.c_str();
  bindings().llm_preset_label = LlmPresetDisplayLabel(ui_state_.llm_preset).c_str();
  bindings().llm_base_url = ui_state_.llm_base_url.c_str();
  bindings().llm_model = ui_state_.llm_model.c_str();
  bindings().llm_api_key = ui_state_.llm_api_key.c_str();
  bindings().llm_api_key_env = ui_state_.llm_api_key_env.c_str();
  bindings().promoted_mcp_url = ui_state_.promoted_mcp_url.c_str();
  bindings().search_provider = ui_state_.search_provider.c_str();
  bindings().relay_base_url = ui_state_.relay_base_url.c_str();
  bindings().directory_base_url = ui_state_.directory_base_url.c_str();
  bindings().registration_base_url = ui_state_.registration_base_url.c_str();
  bindings().service_account_locker = ui_state_.service_account_locker.c_str();
  bindings().service_client_compat = ui_state_.service_client_compat.c_str();
  bindings().service_llm_gateway = ui_state_.service_llm_gateway.c_str();
  bindings().service_llm_token = ui_state_.service_llm_token.c_str();
  bindings().service_crash_intake = ui_state_.service_crash_intake.c_str();
  bindings().service_mesh_nodes = ui_state_.service_mesh_nodes.c_str();
  bindings().service_promoted_mcp = ui_state_.service_promoted_mcp.c_str();
  bindings().backend_services_missing = ui_state_.backend_services_missing.c_str();
  bindings().node_enabled = ui_state_.node_enabled.c_str();
  bindings().show_node_toggle = ui_state_.show_node_toggle;
  bindings().amp_listen_multiaddr = ui_state_.amp_listen_multiaddr.c_str();
  bindings().mesh_status_message = ui_state_.mesh_status_message.c_str();
  bindings().reachability_status_label = ui_state_.reachability_status_label.c_str();
  bindings().reachability_summary = ui_state_.reachability_summary.c_str();
  bindings().reachability_help_kind = ui_state_.reachability_help_kind.c_str();
  bindings().show_connection_card = ui_state_.show_connection_card;
  bindings().show_reachability_help = ui_state_.show_reachability_help;
  bindings().circuit_relay_enabled = ui_state_.circuit_relay_enabled.c_str();
  bindings().show_circuit_relay_toggle = ui_state_.show_circuit_relay_toggle;
  bindings().media_relay_enabled = ui_state_.media_relay_enabled.c_str();
  bindings().show_media_relay_toggle = ui_state_.show_media_relay_toggle;
  bindings().dht_enabled = ui_state_.dht_enabled.c_str();
  bindings().show_dht_toggle = ui_state_.show_dht_toggle;
  bindings().prefer_contacts_for_routing = ui_state_.prefer_contacts_for_routing.c_str();
  bindings().backend_env = ui_state_.backend_env.c_str();
  bindings().backend_label = BackendDisplayLabel(ui_state_.backend_env).c_str();
  bindings().backend_restart_pending = ui_state_.backend_restart_pending;
  bindings().backend_is_custom = ui_state_.backend_env == "custom";
  bindings().relay_id_missing = ui_state_.relay_id_missing;
  bindings().registration_required = ui_state_.registration_required;
  bindings().direct_connections = ui_state_.direct_connections.c_str();
  bindings().trusted_relays_only = ui_state_.trusted_relays_only.c_str();
  bindings().reachable_without_relay = ui_state_.reachable_without_relay.c_str();
  bindings().direct_connections_label = DirectConnectionsDisplayLabel(ui_state_.direct_connections).c_str();
  bindings().show_prefer_contacts_toggle = ui_state_.show_prefer_contacts_toggle;
  bindings().profile_nickname = ui_state_.profile_nickname.c_str();
  bindings().profile_peer_id = ui_state_.profile_peer_id.c_str();
  bindings().profile_account_id = ui_state_.profile_account_id.c_str();
  bindings().profile_account_id_display = ProfileAccountIdToShow(ui_state_.profile_account_id).c_str();
  bindings().profile_registered = ui_state_.profile_registered.c_str();
  bindings().profile_registration_status = ui_state_.profile_registration_status.c_str();
  bindings().profile_registration_expires = ui_state_.profile_registration_expires.c_str();
  bindings().profile_register_label = ui_state_.profile_register_label.c_str();
  bindings().profile_show_register = ui_state_.profile_show_register;
  bindings().profile_register_primary = ui_state_.profile_register_primary;
  profile_actions_.ShowInvite(ui_state_.profile_contact_locator);
  bindings().profile_show_rotate = ui_state_.profile_show_rotate;
  bindings().profile_icon_src = ui_state_.profile_icon_src.c_str();
  bindings().profile_has_icon = ui_state_.profile_has_icon;
  bindings().profile_icon_uploading = ui_state_.profile_icon_uploading;
  bindings().profile_show_clear_icon = ui_state_.profile_show_clear_icon;
  RefreshProfileAvatarGlyph(ui_state_);
  bindings().profile_avatar_letter = ui_state_.profile_avatar_letter.c_str();
  bindings().profile_avatar_tone = ui_state_.profile_avatar_tone;
  bindings().auto_renew_registration = ui_state_.auto_renew_registration.c_str();
  bindings().show_notifications = ui_state_.show_notifications.c_str();
  bindings().show_notification_preview = ui_state_.show_notification_preview.c_str();
  bindings().stay_connected = ui_state_.stay_connected.c_str();
  bindings().lan_discovery = ui_state_.lan_discovery.c_str();
  bindings().brief_llm_key_masked = ui_state_.brief_llm_key_masked.c_str();
  bindings().appearance = ui_state_.appearance.c_str();
  bindings().appearance_label = ui_state_.appearance_label.c_str();
  bindings().language = ui_state_.language.c_str();
  bindings().language_label = ui_state_.language_label.c_str();
  bindings().reduce_transparency = ui_state_.reduce_transparency.c_str();
  bindings().call_diagnostics = ui_state_.call_diagnostics.c_str();
  bindings().home_show_dynamic = ui_state_.home_show_dynamic.c_str();
  bindings().home_animated_logo = ui_state_.home_animated_logo.c_str();
  bindings().show_advanced_settings = ui_state_.show_advanced_settings.c_str();
  bindings().show_tester_options = ui_state_.show_tester_options.c_str();
  bindings().advanced = ui_state_.show_advanced_settings == "on";
  bindings().tester = ui_state_.show_tester_options == "on";
  bindings().close_action = ui_state_.close_action.c_str();
  bindings().close_action_label = ui_state_.close_action_label.c_str();
  bindings().close_action_available = CloseChoiceApplies(ViewOnDesktop(), IsMacOs());
  bindings().can_quit = CanQuit();
  bindings().profile_label = ui_state_.profile_label.c_str();
  bindings().config_dir = ui_state_.config_dir.c_str();
  bindings().data_dir = ui_state_.data_dir.c_str();
  bindings().profile_dir = ui_state_.profile_dir.c_str();
  bindings().attachment_download_policy = ui_state_.attachment_download_policy.c_str();
  bindings().attachment_download_policy_label = ui_state_.attachment_download_policy_label.c_str();
  bindings().attachment_auto_on_wifi = ui_state_.attachment_auto_on_wifi.c_str();
  bindings().attachment_auto_on_cellular = ui_state_.attachment_auto_on_cellular.c_str();
  bindings().attachment_auto_toggles_visible = AttachmentAutoTogglesVisible(ui_state_, Platform::Detect());
  bindings().pin_protection_status = ui_state_.pin_protection_status.c_str();
  bindings().pin_calls_note_shown = !ui_state_.pin_protection_is_default && !ui_state_.pin_protection_not_setup &&
                                    CurrentViewPlatform() == ViewPlatform::IOS;
  bindings().pin_protection_is_default = ui_state_.pin_protection_is_default;
  bindings().pin_protection_not_setup = ui_state_.pin_protection_not_setup;
  bindings().security_can_change_pin = ui_state_.security_can_change_pin;
  bindings().security_can_export_link = ui_state_.security_can_export_link;
  bindings().security_has_recovery_phrase = ui_state_.security_has_recovery_phrase;
  bindings().unlock_grace_minutes = ui_state_.unlock_grace_minutes;
  bindings().unlock_grace_label = ui_state_.unlock_grace_label.c_str();
  bindings().security_grace_shown = ui_state_.security_grace_shown;
  bindings().security_biometric_shown = ui_state_.security_biometric_shown;
  bindings().security_biometric_on = ui_state_.security_biometric_on;
  bindings().security_biometric_label = ui_state_.security_biometric_label.c_str();
  bindings().security_screen_protection_shown = ui_state_.security_screen_protection_shown;
  bindings().security_screen_protection_on = ui_state_.security_screen_protection_on;
  bindings().security_screen_protection_hint = ui_state_.security_screen_protection_hint.c_str();
  bindings().group_invite_policy = ui_state_.group_invite_policy.c_str();
  bindings().group_invite_policy_label = ui_state_.group_invite_policy_label.c_str();
  bindings().call_invite_policy = ui_state_.call_invite_policy.c_str();
  bindings().call_invite_policy_label = ui_state_.call_invite_policy_label.c_str();
  bindings().tool_permissions_summary = ui_state_.tool_permissions_summary.c_str();
  bindings().tool_permissions_has_saved = ui_state_.tool_permissions_has_saved;
  bindings().app_name = ui_state_.app_name.c_str();
  bindings().app_version = ui_state_.app_version.c_str();
  bindings().app_build = ui_state_.app_build.c_str();
  bindings().tester_build_number = ui_state_.tester_build_number.c_str();

  bindings().mcp_servers.clear();
  bindings().mcp_servers.reserve(ui_state_.mcp_servers.size());
  for (const McpServerUiState& row : ui_state_.mcp_servers) {
    bindings().mcp_servers.push_back({.id = row.id.c_str(),
                                      .url = row.url.c_str(),
                                      .command = row.command.c_str(),
                                      .args_text = row.args_text.c_str(),
                                      .enabled = row.enabled});
  }
  // The custom-address page has nothing left once the service is not Custom (a reset, a change of service): leave it
  // for the Advanced page rather than show an empty page.
  if (!bindings().backend_is_custom && std::string(screen().security_page.c_str()) == "backend_custom") {
    OnCloseSecurityPage();
  }
}

void SettingsController::SyncBindingsFromSession() {
  if (const SettingsPage* page = FindSettingsPage(screen().selected_id.c_str())) {
    if (SettingsPageHas(*page, SettingsPageAction::RefreshCasLibrary)) {
      cas_library_.Refresh();
    }
    if (SettingsPageHas(*page, SettingsPageAction::RefreshDevices)) {
      own_devices_.Refresh();
    }
    // My relays is a page of its own under Advanced on both layouts: read when it is entered (OpenSecurityPage).
  }

  const BootstrapResult& bootstrap = Store().Snapshot();
  for (const std::unique_ptr<SettingsSectionHandler>& handler : section_handlers_) {
    handler->SyncFromSession(bootstrap, ui_state_);
  }
  screen().ai_dot_shown = bootstrap.profile_prefs.ai_dot_shown;
  ai_dot_look_pref_ = bootstrap.profile_prefs.ai_dot_look;
  screen().ai_look_options = AiLookOptions(); // its names follow the language, its looks the pack in use
  ai_look_generation_ = ActiveMascotPackGeneration();
  screen().ai_dot_look = AiLookShown(ai_dot_look_pref_, screen().ai_look_options).c_str();
  ai_dot_size_ = bootstrap.profile_prefs.ai_dot_size.c_str();
  screen().ai_dot_size_label = ViewText("settings.ai_dot.size_" + bootstrap.profile_prefs.ai_dot_size).c_str();
  if (commands_.last_mesh_error) {
    ui_state_.mesh_status_message = commands_.last_mesh_error();
  } else {
    ui_state_.mesh_status_message.clear();
  }
  if (commands_.amp_listen_multiaddr) {
    ui_state_.amp_listen_multiaddr = commands_.amp_listen_multiaddr();
  } else {
    ui_state_.amp_listen_multiaddr.clear();
  }
  ApplyReachability();
  ApplySupportDiscovery();
  // Baseline for blur commit.
  // Sync+DirtyAll would SetValue the input and reset cursor / feel like focus loss.
  auto& edits = UiEditSession::Instance();
  const std::string live = bindings().profile_nickname.c_str();
  if (commands_.load_profile_identity) {
    const ProfileIdentityView view = commands_.load_profile_identity();
    if (view.ready) {
      // Resolve against the *previous* baseline first. OnLoaded before Resolve makes an
      // empty binding look mid-edit vs the freshly loaded nickname (keeps nickname blank).
      ui_state_.profile_nickname = edits.ResolveAfterLoad(kUiFieldProfileNickname, view.nickname, live);
      if (!edits.IsMidEdit(kUiFieldProfileNickname, live)) {
        edits.OnLoaded(kUiFieldProfileNickname, view.nickname);
      }
    }
  } else if (const std::string* baseline = edits.Baseline(kUiFieldProfileNickname)) {
    ui_state_.profile_nickname = edits.ResolveAfterLoad(kUiFieldProfileNickname, *baseline, live);
  }
  PushUiStateToBindings();
}

void SettingsController::ReloadFromDisk() {
  if (!commands_.reload_from_disk) {
    log().warning << "ReloadFromDisk: reload_from_disk port not bound";
    return;
  }
  if (auto reloaded = commands_.reload_from_disk(); !reloaded) {
    log().warning << "ReloadFromDisk failed: " << AppError::Log(reloaded.error());
    ReportFailure(reloaded.error());
    return;
  }
  screen().status = "";
  SyncBindingsFromSession();
}

bool SettingsController::RegisterModel(ui::Context* context) {
  bindings().show_backend_switch = BackendSwitchVisible(kUiDemoBuild);
  bindings().stay_connected_available = CurrentViewPlatform() == ViewPlatform::Android;
  bindings().dev_tools_available = kDevToolsBuild;
  return model_.RegisterModel(context, [this](ui::DataModelConstructor& ctor) {
    cas_library_.model().Bind(ctor);
    profile_actions_.Bind(ctor);
    security_actions_.Bind(ctor);
    own_devices_.model().Bind(ctor);
    my_relays_.model().Bind(ctor);
    my_relays_.nodes_model().Bind(ctor);
    my_relays_.payment_model().Bind(ctor);
    licences_.model().Bind(ctor);
    storage_manager_.Bind(ctor);
  });
}

void SettingsController::DirtyAll(bool include_profile_nickname) {
  model_.DirtyAll(include_profile_nickname);
}

void SettingsController::FinishPaneResync() {
  SyncBindingsFromSession();
  DirtyAll();
  model_.Update();
  MountSelectedSettingsSection();
  // Select widgets can emit a spurious change on the frame after remount.
  AppRuntime::PostUI([this]() {
    const ShellChromeSnapshot chrome = ChromeSnapshot();
    if (chrome.nav_tab != NavTab::Me) {
      suppress_auto_save_ = false;
      UiEditSession::Instance().EndRemount();
      return;
    }
    SyncBindingsFromSession();
    DirtyAll();
    model_.Update();
    MountSelectedSettingsSection();
    suppress_auto_save_ = false;
    UiEditSession::Instance().EndRemount();
  });
}

bool SettingsController::SheetMountEmpty() const {
  return model_.SheetMountEmpty();
}

void SettingsController::MountSelectedSettingsSection() {
  const bool use_sheet_mount = screen().show_detail;
  if (!model_.HasSectionMount(use_sheet_mount)) {
    return;
  }
  if (screen().selected_id.empty()) {
    model_.MountSection(use_sheet_mount, {});
    return;
  }
  const SettingsPage* page = FindSettingsPage(screen().selected_id);
  if (!page) {
    log().error << "No settings page '" << screen().selected_id << "'";
    return;
  }
  const std::string key = page->view_key;
  const std::string body = ViewCatalog::LoadBody(key);
  if (body.empty()) {
    log().error << "Failed to load settings section body for '" << key << "'";
    return;
  }
  model_.MountSection(use_sheet_mount, body);
  DirtyAll();
}

namespace {
/** The settings detail pane is the one shown (the wide layout's right pane, or a settings page pushed over a tab). */
bool SettingsPaneShown(const ShellChromeSnapshot& chrome) {
  return chrome.settings_detail_primary || chrome.settings_detail_transient;
}
} // namespace

bool SettingsController::ShowsSecuritySection() const {
  if (screen().selected_id != "security") {
    return false;
  }
  if (screen().show_detail) {
    return true; // phones: the open section
  }
  if (compact_layout_) {
    return false;
  }
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  return chrome.nav_tab == NavTab::Me && SettingsPaneShown(chrome);
}

void SettingsController::OnShellLayoutSynced() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  // Wide layout shows the phrase on its page in the settings detail pane. A chat selected from a notification replaces
  // that pane without changing the tab (no OnMeSurfaceClosed), even under the PIN gate: as soon as the pane is gone the
  // words are cleared, or a reveal still on the gate is void. Any other page pushed in the pane goes with it too (its
  // back entry, a link reply), as when another section is picked; the section shows again when Settings comes back.
  if (chrome.layout_mode != LayoutMode::Compact && chrome.nav_tab == NavTab::Me && !SettingsPaneShown(chrome)) {
    if (!screen().security_page.empty()) {
      ResetSecurityPage();
    }
    CloseRecoveryPhraseOrVoidReveal();
  }
  if (!suppress_auto_save_) {
    // A remount this controller did not start (e.g. the list pane was collapsed) still empties the
    // detail pane's section mount; fill it again or the open section shows blank.
    // Phones too: a page pushed over the open section (Security > Blocked) and popped again remounts the shell.
    if (!screen().selected_id.empty() &&
        (chrome.settings_detail_primary ||
         (screen().show_detail && chrome.nav_tab == NavTab::Me && SheetMountEmpty()))) {
      suppress_auto_save_ = true;
      UiEditSession::Instance().BeginRemount();
      FinishPaneResync();
    }
    return;
  }
  if (chrome.nav_tab == NavTab::Me) {
    FinishPaneResync();
  } else {
    suppress_auto_save_ = false;
    UiEditSession::Instance().EndRemount();
  }
}

void SettingsController::OnNavTabActivated(const bool keep_place) {
  log().info << "OnNavTabActivated keep_place=" << keep_place;
  // Load only — never flush on activate (bindings may still be empty).
  dirty_sections_.clear();
  debounce_deadline_ms_ = 0;
  if (!keep_place) {
    screen().show_detail = false;
    screen().selected_id.clear();
    screen().selected_title.clear();
    ResetSecurityPage();
    if (shell_navigation_.clear_local_back) {
      shell_navigation_.clear_local_back("settings_detail");
    }
  }
  compact_layout_ = ChromeSnapshot().layout_mode == LayoutMode::Compact;
  // Remount gate must wrap Reload/Sync: an empty nickname binding vs a prior baseline
  // would otherwise look mid-edit and keep the field blank (then blur-commit wipes it).
  suppress_auto_save_ = true;
  UiEditSession::Instance().BeginRemount();
  ReloadFromDisk();
  DirtyAll();
  model_.Update();
}

void SettingsController::OnMeSurfaceClosed() {
  // A tab switch: the phrase does not stay bound behind another tab, nor does a reveal on the PIN gate complete there
  // (a pane replaced on wide: OnShellLayoutSynced).
  CloseRecoveryPhraseOrVoidReveal();
  CommitProfileNickname(/*show_toast=*/false);
  FlushPending();
}

void SettingsController::OnCallUiShown() {
  CloseRecoveryPhraseOrVoidReveal();
}

void SettingsController::CloseRecoveryPhraseOrVoidReveal() {
  if (security_actions_.RecoveryPhraseShown()) {
    ResetSecurityPage(); // clears the words, closes the page and its back entry
  } else {
    security_actions_.VoidPendingReveal(); // a PIN that passes later decodes into nothing and opens nothing
  }
}

void SettingsController::SyncLayoutMode() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  const bool compact = chrome.layout_mode == LayoutMode::Compact;
  if (compact_layout_ == compact) {
    return;
  }
  compact_layout_ = compact;

  const std::string saved_id = screen().selected_id;
  const std::string saved_title = screen().selected_title;
  const bool had_detail = !saved_id.empty() || screen().show_detail;
  ResetSecurityPage(); // a page pushed in one layout does not carry over to the other

  if (chrome.nav_tab != NavTab::Me) {
    return;
  }
  if (compact) {
    // Me stays the selected tab; a detail open in the expanded primary pane becomes the inline detail.
    if (shell_navigation_.clear_primary_pane) {
      shell_navigation_.clear_primary_pane();
    }
    screen().selected_id = saved_id;
    screen().selected_title = saved_title;
    screen().show_detail = had_detail;
    if (had_detail) {
      if (shell_navigation_.clear_local_back) {
        shell_navigation_.clear_local_back("settings_detail");
      }
      if (shell_navigation_.push_local_back) {
        shell_navigation_.push_local_back("settings_detail", [this] { ApplyBackToListUi(); });
      }
      storage_manager_.RestoreBackStack();
    }
    DirtyAll();
    return;
  }
  // Compact inline detail moves to the expanded primary pane.
  if (shell_navigation_.clear_local_back) {
    shell_navigation_.clear_local_back("settings_detail");
  }
  screen().selected_id = saved_id;
  screen().selected_title = saved_title;
  screen().show_detail = false;
  if (had_detail && !screen().selected_id.empty()) {
    OpenSettingsDetailPane();
    storage_manager_.RestoreBackStack();
  }
  DirtyAll();
}

void SettingsController::MarkSectionDirty(const std::string& section_id, const bool show_toast) {
  if (suppress_auto_save_ || UiEditSession::Instance().RemountBlocking()) {
    log().info << "MarkSectionDirty(" << section_id << ") suppressed during UI transition";
    return;
  }

  SettingsSectionHandler* handler = FindHandler(section_id);
  if (!handler || !handler->IsWritable()) {
    return;
  }

  dirty_sections_.insert(section_id);
  if (show_toast) {
    quiet_sections_.erase(section_id);
  } else {
    quiet_sections_.insert(section_id);
  }
  if (handler->FlushMode() == SettingsFlushMode::Debounced) {
    debounce_deadline_ms_ = SDL_GetTicks() + kDebounceMs;
    return;
  }

  FlushSection(section_id, show_toast);
}

void SettingsController::OnNetworkFieldChanged() {
  // A new custom backend's service fields follow its relay / registration addresses (#769): the fill is made before the
  // save, so what the fields show is what is saved.
  PullBindingsToUiState();
  if (ApplyServicePrefill(ui_state_)) {
    PushUiStateToBindings();
    model_.Dirty("service_account_locker");
    model_.Dirty("service_client_compat");
    model_.Dirty("service_crash_intake");
  }
  MarkSectionDirty("network");
}

void SettingsController::FlushPending() {
  FlushAllDirty();
}

void SettingsController::FlushAllDirty() {
  if (dirty_sections_.empty()) {
    debounce_deadline_ms_ = 0;
    return;
  }

  for (const std::unique_ptr<SettingsSectionHandler>& handler : section_handlers_) {
    if (dirty_sections_.count(handler->Id()) == 0) {
      continue;
    }
    if (!FlushSection(handler->Id())) {
      return;
    }
  }
}

bool SettingsController::RefreshAiLooksIfChanged() {
  if (ai_look_generation_ == ActiveMascotPackGeneration()) {
    return false;
  }
  // A pack applied (or dropped) while Settings is open: the buttons and the lit one follow.
  ai_look_generation_ = ActiveMascotPackGeneration();
  screen().ai_look_options = AiLookOptions();
  screen().ai_dot_look = AiLookShown(ai_dot_look_pref_, screen().ai_look_options).c_str();
  model_.Dirty("ai_look_options");
  model_.Dirty("ai_dot_look");
  return true;
}

void SettingsController::Tick() {
  RefreshAiLooksIfChanged();
  if (debounce_deadline_ms_ == 0 || dirty_sections_.empty()) {
    return;
  }
  if (SDL_GetTicks() >= debounce_deadline_ms_) {
    debounce_deadline_ms_ = 0;
    for (const std::unique_ptr<SettingsSectionHandler>& handler : section_handlers_) {
      if (handler->FlushMode() != SettingsFlushMode::Debounced) {
        continue;
      }
      if (dirty_sections_.count(handler->Id()) == 0) {
        continue;
      }
      if (!FlushSection(handler->Id())) {
        return;
      }
    }
  }
}

bool SettingsController::FlushSection(const std::string& section_id, bool show_toast) {
  if (quiet_sections_.erase(section_id) > 0) {
    show_toast = false;
  }
  if (suppress_auto_save_ || UiEditSession::Instance().RemountBlocking()) {
    log().info << "FlushSection(" << section_id << ") suppressed during UI transition";
    return true;
  }

  SettingsSectionHandler* handler = FindHandler(section_id);
  if (!handler || !handler->IsWritable()) {
    dirty_sections_.erase(section_id);
    if (dirty_sections_.empty()) {
      debounce_deadline_ms_ = 0;
    }
    return true;
  }

  if (section_id == "profile" && !AccountRegistered()) {
    dirty_sections_.erase(section_id);
    return false; // no account: the name is not edited (the page is not reachable either)
  }
  log().info << "FlushSection(" << section_id << ")";

  PullBindingsToUiState();
  if (auto flushed = handler->Flush(ui_state_, Store()); !flushed) {
    log().warning << "FlushSection(" << section_id << ") failed: " << AppError::Log(flushed.error());
    ReportFailure(flushed.error());
    if (ui_state_.registration_required) {
      PushToView(false); // the page says why (Network: an account server URL is required)
    }
    return false;
  }

  dirty_sections_.erase(section_id);
  if (dirty_sections_.empty()) {
    debounce_deadline_ms_ = 0;
  }
  if (section_id == "network" && commands_.set_backend_switch_pending) {
    const BootstrapResult& saved = Store().Snapshot();
    const bool pending = BackendSwitchPending(saved.config, saved.backend_key);
    commands_.set_backend_switch_pending(pending);
    // A custom backend's registration URL or org relay edited is a switch too (PM010, #745): the same banner.
    ShowRestartBanner(pending);
  }

  screen().status = "";
  if (section_id == "profile" && commands_.load_profile_identity) {
    const ProfileIdentityView view = commands_.load_profile_identity();
    if (view.ready) {
      UiEditSession::Instance().OnCommitted(kUiFieldProfileNickname, view.nickname);
      ui_state_.profile_nickname = view.nickname;
    }
  }
  PushUiStateToBindings();

  // Field commits must not DirtyAll/DirtyNavChrome: SetValue/remount re-enters blur and
  // looks like per-keystroke focus loss. Toast paths refresh via DirtyFeedback in show_toast.
  if (section_id == "profile" && !show_toast) {
    return true;
  }

  DirtyAll();
  if (show_toast) {
    MaybeShowSaveToast(section_id);
  }
  return true;
}

void SettingsController::CommitProfileNickname(bool show_toast) {
  // An update of the card is out (it took the nickname already): saving another one now would interleave with it.
  if (suppress_auto_save_ || UiEditSession::Instance().RemountBlocking() || profile_actions_.RegistrationStarted()) {
    return;
  }
  const std::string live = bindings().profile_nickname.c_str();
  if (!UiEditSession::Instance().ShouldCommit(kUiFieldProfileNickname, live)) {
    return;
  }
  FlushSection("profile", show_toast);
}

void SettingsController::EditProfileNickname() {
  if (AccountGate* gate = AccountGate::Installed(); gate != nullptr && gate->OfferCardIfNoAccount()) {
    return; // no account: the card (nothing waits)
  }
  if (!shell_feedback_.show_prompt) {
    return;
  }
  // The saved name is what the dialog starts from; the binding only holds a name that was saved (or the desktop's
  // unsaved typing, which the phone page does not have).
  const std::string* baseline = UiEditSession::Instance().Baseline(kUiFieldProfileNickname);
  const std::string current = baseline ? *baseline : std::string(bindings().profile_nickname.c_str());
  shell_feedback_.show_prompt(ViewText("settings.nickname"), ViewText("settings.profile.nickname_prompt"), current,
                              [this](const bool ok, const std::string& value) {
                                if (ok) {
                                  ApplyProfileNicknameFromDialog(value);
                                }
                              });
}

void SettingsController::ApplyProfileNicknameFromDialog(const std::string& value) {
  auto& edits = UiEditSession::Instance();
  const std::string* baseline = edits.Baseline(kUiFieldProfileNickname);
  if (baseline && value == *baseline) {
    return;
  }
  if (profile_actions_.RegistrationStarted()) {
    UserFeedback::Fail(ViewText("chat.reconnect.please_wait")); // not saved: the update in flight sends the saved name
    return;
  }
  // The same guards CommitProfileNickname has: it returns without a word, so ask first. Nothing is written to the
  // binding when the save cannot run, and the page keeps showing the saved name.
  if (!baseline || suppress_auto_save_ || edits.RemountBlocking()) {
    UserFeedback::Fail(ViewText("settings.profile.nickname_not_saved"));
    return;
  }
  const std::string saved_name = *baseline;
  bindings().profile_nickname = value.c_str();
  const bool flushed = FlushSection("profile", /*show_toast=*/true);
  // A successful save moved the baseline to the stored name and pushed it to the page (FlushSection -> DirtyAll).
  // Anything else leaves the unsaved name in the binding: put the saved one back. A failed flush has already told
  // the user why (ReportFailure); a flush that returned true without saving gets our own line.
  if (!flushed || edits.IsMidEdit(kUiFieldProfileNickname, bindings().profile_nickname.c_str())) {
    bindings().profile_nickname = saved_name.c_str();
    ui_state_.profile_nickname = saved_name;
    DirtyAll();
    if (flushed) {
      UserFeedback::Fail(ViewText("settings.profile.nickname_not_saved"));
    }
  }
}

void SettingsController::MaybeShowSaveToast(const std::string& section_id) {
  const uint64_t now = SDL_GetTicks();
  if (last_toast_section_ == section_id && now - last_toast_at_ms_ < kToastSuppressMs) {
    return;
  }
  last_toast_section_ = section_id;
  last_toast_at_ms_ = now;
  UserFeedback::Ok(ViewText("settings.saved"));
}

void SettingsController::ReportFailure(const Error& err) {
  log().warning << "Settings failure: " << AppError::Log(err);
  screen().status = FailWithError(err).c_str();
  model_.Dirty("status");
}

void SettingsController::ReportFailure(const std::string& technical_message) {
  ReportFailure(Error(technical_message));
}

void SettingsController::OnResetSection(const std::string& section_id) {
  SettingsSectionHandler* handler = FindHandler(section_id);
  if (!handler || !handler->IsWritable()) {
    return;
  }

  if (!shell_feedback_.show_confirm_destructive) {
    return;
  }
  shell_feedback_.show_confirm_destructive(
      ViewText("settings.reset_defaults_confirm_title"),
      ViewText(section_id == "network" ? "settings.reset_defaults_confirm_message.network"
                                       : "settings.reset_defaults_confirm_message"),
      [this, section_id](const bool ok) {
        if (!ok) {
          return;
        }
        PerformResetSection(section_id);
      },
      {});
}

void SettingsController::PerformResetSection(const std::string& section_id) {
  SettingsSectionHandler* handler = FindHandler(section_id);
  if (!handler || !handler->IsWritable()) {
    return;
  }

  handler->ResetToDefaults(ui_state_, Store());
  PushUiStateToBindings();
  DirtyAll();
  FlushSection(section_id);
}

void SettingsController::OnSelectSection(const std::string& section_id) {
  log().info << "OnSelectSection(" << section_id << ")";
  // The own profile (its name, its photo, its QR code and ID) belongs to an account: with none the card opens instead,
  // and while the state is not known nothing opens. Every way in (the Me header, the list row, OpenSection, the wide
  // pane's selection) comes through here.
  // The linked-devices page is the same: its whole subject is the account.
  if (section_id == "profile" || section_id == "devices") {
    if (AccountGate* gate = AccountGate::Installed(); gate != nullptr && gate->State() != AccountState::Registered) {
      gate->OfferCardIfNoAccount();
      return;
    }
  }
  if (section_id == "devices") {
    security_actions_.RefreshLinkCanScan(); // the first camera enumeration: only where the link page can show
  }
  FlushPending();
  ResetSecurityPage();

  screen().selected_id.clear();
  screen().selected_title.clear();
  for (const SectionListRow& section : screen().sections) {
    if (section.id == section_id.c_str()) {
      screen().selected_id = section.id;
      screen().selected_title = section.title;
      break;
    }
  }
  if (screen().selected_id.empty()) {
    return;
  }

  screen().status = "";
  const SettingsPage* opened = FindSettingsPage(section_id);
  if (opened && SettingsPageHas(*opened, SettingsPageAction::RefreshBlockedCount)) {
    RefreshBlockedCount();
  }
  if (opened && SettingsPageHas(*opened, SettingsPageAction::RefreshBannerTip)) {
    RefreshBannerTip();
    RefreshNotificationTips();
  }
  storage_manager_.Reset();
  if (opened && SettingsPageHas(*opened, SettingsPageAction::EnterStorage)) {
    storage_manager_.Enter();
  }
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (chrome.layout_mode == LayoutMode::Compact) {
    screen().show_detail = true;
    DirtyAll();
    model_.Update();
    if (shell_navigation_.push_local_back) {
      shell_navigation_.push_local_back("settings_detail", [this] { ApplyBackToListUi(); });
    }
    AppRuntime::PostUI([this]() {
      suppress_auto_save_ = true;
      UiEditSession::Instance().BeginRemount();
      FinishPaneResync();
      if (shell_navigation_.refresh_dismiss_gestures) {
        shell_navigation_.refresh_dismiss_gestures();
      }
      log().info << "OnSelectSection (sheet) complete id=" << screen().selected_id.c_str();
    });
    return;
  }

  screen().show_detail = false;
  OpenSettingsDetailPane();
  DirtyAll();
  model_.Update();
  AppRuntime::PostUI([this]() {
    suppress_auto_save_ = true;
    UiEditSession::Instance().BeginRemount();
    FinishPaneResync();
    log().info << "OnSelectSection (pane) complete id=" << screen().selected_id.c_str();
  });
}

void SettingsController::OpenSettingsDetailPane() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  compact_layout_ = chrome.layout_mode == LayoutMode::Compact;
  // Compact Me shows the detail inline, not in a transient pane.
  if (compact_layout_) {
    return;
  }

  if (chrome.settings_detail_transient) {
    if (shell_navigation_.pop_transient) {
      shell_navigation_.pop_transient();
    }
  }
  if (shell_navigation_.set_primary_pane) {
    shell_navigation_.set_primary_pane("settings_detail");
  }
}

bool SettingsController::CloseSettingsDetailPane() {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (chrome.settings_detail_transient) {
    if (shell_navigation_.pop_transient) {
      shell_navigation_.pop_transient();
    }
    return true;
  }
  if (chrome.layout_mode != LayoutMode::Compact && chrome.nav_tab == NavTab::Me) {
    if (shell_navigation_.clear_primary_pane) {
      shell_navigation_.clear_primary_pane();
    }
    return true;
  }
  return false;
}

void SettingsController::OnDetailDismissed() {
  FlushPending();
  ResetSecurityPage();
  screen().selected_id.clear();
  screen().selected_title.clear();
  screen().show_detail = false;
  screen().status = "";
  DirtyAll();
}

void SettingsController::ApplyBackToListUi() {
  FlushPending();
  ResetSecurityPage();
  screen().show_detail = false;
  screen().selected_id.clear();
  screen().selected_title.clear();
  screen().status = "";
  AppRuntime::PostUI([this]() {
    suppress_auto_save_ = true;
    UiEditSession::Instance().BeginRemount();
    DirtyAll();
    model_.Update();
    suppress_auto_save_ = false;
    UiEditSession::Instance().EndRemount();
    if (shell_navigation_.refresh_dismiss_gestures) {
      shell_navigation_.refresh_dismiss_gestures();
    }
  });
}

std::string SettingsController::SectionTitle(const std::string& section) const {
  if (section == "settings_detail") {
    return screen().selected_title.c_str();
  }
  if (section == "settings_subpage") {
    // Under an open licence the page is the licences' list (the title field holds the licence's name meanwhile).
    return licences_.IsOpen() && screen().security_page == "licences"
               ? ViewText("settings.licences.title")
               : std::string(screen().security_page_title.c_str());
  }
  if (section == "settings_licence") {
    return licences_.IsOpen() ? licences_.OpenName() : std::string();
  }
  return {};
}

void SettingsController::OnBackToList() {
  log().info << "OnBackToList";
  FlushPending();
  if (shell_navigation_.has_local_back && shell_navigation_.has_local_back("settings_detail")) {
    if (shell_navigation_.request_dismiss_instant) {
      shell_navigation_.request_dismiss_instant();
    }
    return;
  }
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (chrome.layout_mode == LayoutMode::Compact) {
    ApplyBackToListUi();
    return;
  }
  if (!CloseSettingsDetailPane()) {
    OnDetailDismissed();
  } else {
    OnDetailDismissed();
  }
}

void SettingsController::RefreshBlockedCount() {
  screen().blocked_count = commands_.blocked_count ? commands_.blocked_count() : 0;
  model_.Dirty("blocked_count");
}

std::string SettingsController::LinkQrSide() const {
  return model_.LinkQrSide(ChromeSnapshot().layout_mode == LayoutMode::Compact);
}

void SettingsController::OpenSecurityPage(const std::string& page) {
  if (page == "transfer") {
    security_actions_.RefreshLinkCanScan();
  }
  // The pages a row pushes: on a phone over the section (screen().show_detail), on the wide layout in the right pane in place of
  // the section (settings_detail.rml). Devices has the transfer page; Advanced has the pages that hold its free-text
  // fields (the custom endpoint, the integrations, the custom service addresses) and My relays.
  const bool section_open = screen().show_detail || (!compact_layout_ && !screen().selected_id.empty());
  const bool on_devices = screen().selected_id == "devices" && section_open;
  const bool on_advanced = screen().selected_id == "advanced" && section_open;
  bool secret = false; // the transfer code is on it: no tab bar under it
  if (screen().selected_id == "security" && section_open && page == "pin") {
    // The PIN page: the rows that start the PIN gate's steps (B2: the gate keeps the fields, not this page).
    screen().security_page_title = ViewText("settings.security.pin_row").c_str();
  } else if (on_devices && page == "transfer") {
    screen().security_page_title = ViewText("settings.security.transfer_row").c_str();
    secret = true;
  } else if (screen().selected_id == "security" && section_open && page == "recovery") {
    // The recovery phrase's own page, titled in the bar like every settings page. The words are on it: no tab bar
    // under it, like the transfer code's page.
    screen().security_page_title = ViewText("settings.security.recovery").c_str();
    secret = true;
  } else if (on_advanced && page == "ai_endpoint") {
    screen().security_page_title = ViewText("settings.llm.endpoint.title").c_str();
  } else if (on_advanced && page == "integrations") {
    screen().security_page_title = ViewText("settings.integrations.page.title").c_str();
  } else if (on_advanced && page == "backend_custom" && bindings().backend_is_custom) {
    screen().security_page_title = ViewText("settings.network.backend.custom_addresses").c_str();
    PullBindingsToUiState();
    BeginServicePrefill(ui_state_); // a new backend's service fields will follow its addresses (#769)
  } else if (on_advanced && page == "relays") {
    screen().security_page_title = ViewText("settings.relays.title").c_str();
    my_relays_.Refresh();
  } else if (screen().selected_id == "help" && section_open && page == "licences") {
    screen().security_page_title = ViewText("settings.licences.title").c_str();
    licences_.Load();
  } else {
    return;
  }
  log().info << "OpenSecurityPage " << page;
  security_actions_.ClearLinkReply(); // a fresh visit starts on the buttons, not on an old reply
  screen().security_page = page.c_str();
  screen().status = "";
  DirtyAll();
  model_.Update(); // the page must be in the DOM before the shell plays its push
  if (shell_navigation_.push_local_back) {
    shell_navigation_.push_local_back("settings_subpage", [this] { ApplyCloseSecurityPage(); });
  }
  if (secret && shell_navigation_.set_secret_page_open) {
    shell_navigation_.set_secret_page_open(true);
  }
}

void SettingsController::OpenLicence(const int index) {
  if (screen().security_page != "licences" || !licences_.Open(index)) {
    return;
  }
  screen().security_page_title = licences_.OpenName().c_str();
  DirtyAll();
  model_.Update();
  model_.ScrollLicenceToTop(); // the text starts at its top, wherever the list was scrolled
  if (shell_navigation_.push_local_back) {
    shell_navigation_.push_local_back("settings_licence", [this] { CloseLicence(); });
  }
}

void SettingsController::CloseLicence() {
  if (!licences_.IsOpen()) {
    return;
  }
  licences_.Close();
  if (screen().security_page == "licences") {
    screen().security_page_title = ViewText("settings.licences.title").c_str();
  }
  AppRuntime::PostUI([this]() {
    DirtyAll();
    model_.Update();
    if (shell_navigation_.refresh_dismiss_gestures) {
      shell_navigation_.refresh_dismiss_gestures();
    }
  });
}

void SettingsController::OnCloseSecurityPage() {
  if (shell_navigation_.has_local_back && shell_navigation_.has_local_back("settings_subpage")) {
    if (shell_navigation_.request_dismiss_instant) {
      shell_navigation_.request_dismiss_instant();
    }
    return;
  }
  ApplyCloseSecurityPage();
}

void SettingsController::ApplyCloseSecurityPage() {
  if (shell_navigation_.set_secret_page_open) {
    shell_navigation_.set_secret_page_open(false);
  }
  security_actions_.ClearLinkReply();
  if (shell_navigation_.clear_local_back) {
    shell_navigation_.clear_local_back("settings_licence");
  }
  licences_.Close();
  const bool was_recovery = screen().security_page == "recovery";
  screen().security_page = "";
  screen().security_page_title = "";
  if (was_recovery) {
    security_actions_.HideRecoveryPhrase(); // the words do not outlive their page
  }
  screen().choice_page.Close();
  screen().choice_foot = "";
  screen().choice_help_topic = "";
  screen().status = "";
  AppRuntime::PostUI([this]() {
    DirtyAll();
    model_.Update();
    if (shell_navigation_.refresh_dismiss_gestures) {
      shell_navigation_.refresh_dismiss_gestures();
    }
  });
}

void SettingsController::ResetSecurityPage() {
  if (shell_navigation_.clear_local_back) {
    shell_navigation_.clear_local_back("settings_licence");
    shell_navigation_.clear_local_back("settings_subpage");
  }
  licences_.Close();
  if (shell_navigation_.set_secret_page_open) {
    shell_navigation_.set_secret_page_open(false);
  }
  security_actions_.HideRecoveryPhrase(); // the phrase does not follow the user off the page
  security_actions_.ClearLinkReply();     // nor does a link reply
  if (screen().security_page.empty()) {
    return;
  }
  screen().security_page = "";
  screen().security_page_title = "";
  screen().choice_page.Close();
  screen().choice_foot = "";
  screen().choice_help_topic = "";
  model_.Dirty("security_page");
  model_.Dirty("security_page_title");
  model_.Dirty("choice_options");
}

void SettingsController::OnLlmPresetChanged(const std::string& value) {
  if (suppress_auto_save_) {
    return;
  }

  if (!llm_preset_chosen_.empty()) {
    // The phone's chooser already applied this preset; the hidden <select> only echoes the new value back (its binding
    // changed), twice per pick. Any other value is a genuine pick in the select and ends the guard.
    if (value == llm_preset_chosen_.c_str()) {
      return;
    }
    llm_preset_chosen_.clear();
  }
  if (!value.empty()) {
    bindings().llm_preset = value;
  }
  ApplyLlmPreset();
}

void SettingsController::OnChooseLlmPreset(const MenuAnchor at) {
  const std::string current = bindings().llm_preset.c_str();
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : kLlmPresetIds) {
    options.push_back({id, LlmPresetDisplayLabel(id).c_str(), current == id});
  }
  ShowChoice(at, "llm_preset", ViewText("settings.llm.preset"), ViewText("settings.llm.preset_help"), {},
             std::move(options), [this](const std::string& id) { ApplyLlmPresetChoice(id); });
}

void SettingsController::ApplyLlmPresetChoice(const std::string& preset) {
  if (suppress_auto_save_) {
    return;
  }
  bool known = false;
  for (const char* id : kLlmPresetIds) {
    known = known || preset == id;
  }
  if (!known) {
    return;
  }
  bindings().llm_preset = preset.c_str();
  llm_preset_chosen_ = preset;
  ApplyLlmPreset();
}

void SettingsController::ApplyLlmPreset() {
  ++llm_preset_applies_;
  PullBindingsToUiState();
  bindings().llm_preset_label = LlmPresetDisplayLabel(ui_state_.llm_preset).c_str();
  // Translate preset intent → precise default model before flush/normalize.
  const std::string preset = ui_state_.llm_preset;
  if (const std::string default_model = DefaultModelForPreset(preset); !default_model.empty()) {
    ui_state_.llm_model = default_model;
    bindings().llm_model = default_model.c_str();
  }
  if (preset != "custom") {
    // Known presets own base_url; clear custom URL so Normalize/ApplyPreset fill it.
    AppConfig scratch;
    ApplyPreset(scratch, preset, {});
    ui_state_.llm_base_url = scratch.llm.base_url;
    bindings().llm_base_url = scratch.llm.base_url.c_str();
  }
  model_.Dirty("llm_model");
  model_.Dirty("llm_base_url");
  model_.Dirty("llm_preset");
  model_.Dirty("llm_preset_label");

  const SettingsSectionHandler* handler = FindHandler("llm");
  if (!handler) {
    return;
  }
  if (handler->IsPersisted(ui_state_, Store().Snapshot())) {
    return;
  }

  FlushSection("llm");
}

void SettingsController::ShowChoice(const MenuAnchor at, const std::string& kind, const std::string& title,
                                    const std::string& foot, const std::string& help_topic,
                                    std::vector<SettingsChoicePage::Option> options,
                                    std::function<void(const std::string&)> apply) {
  if (!screen().show_detail || !compact_layout_) {
    // The desktop: the float menu under the row's value, as before.
    std::vector<ContextMenuAction> actions;
    actions.reserve(options.size());
    for (const SettingsChoicePage::Option& option : options) {
      const std::string id = option.id.c_str();
      actions.push_back({.id = id,
                         .label = option.label.c_str(),
                         .enabled = {},
                         .run = [apply, id]() { apply(id); },
                         .icon = {},
                         .danger = false,
                         .selected = option.selected});
    }
    ShowMenuAt(at, std::move(actions));
    return;
  }
  // Phones (Kenneth 2026-11-04): a page pushed over the section, one row per value, the current one checked.
  log().info << "OpenChoicePage " << kind;
  ++choice_pop_generation_;
  screen().choice_page.Open(kind, title, foot, help_topic, std::move(options), std::move(apply));
  screen().security_page = "choice";
  screen().security_page_title = title.c_str();
  screen().choice_foot = foot.c_str();
  screen().choice_help_topic = help_topic.c_str();
  screen().status = "";
  DirtyAll();
  model_.Update(); // the page must be in the DOM before the shell plays its push
  if (shell_navigation_.push_local_back) {
    shell_navigation_.push_local_back("settings_subpage", [this] { ApplyCloseSecurityPage(); });
  }
}

void SettingsController::OnPickChoice(const std::string& id) {
  if (screen().security_page != "choice" || !screen().choice_page.Pick(id)) {
    return;
  }
  // The value is applied (and its row's label updated) by now; the check shows on the picked row, then the page goes.
  model_.Dirty("choice_options");
  const uint64_t generation = ++choice_pop_generation_;
  // A short beat so the check is seen landing; a thread, so the wait also ends while nothing else wakes the loop.
  // The beat can outlive this controller (the app's teardown, a test's fixture): `alive` is read on the UI thread,
  // where this controller is destroyed, before `this` is touched. The generation alone cannot tell: a new controller
  // at the same address counts its own generations, and one of them can match.
  std::thread([this, alive = alive_, generation]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(SettingsChoicePage::kPopDelayMs));
    AppRuntime::PostUI([this, alive, generation]() {
      if (*alive && generation == choice_pop_generation_ && screen().security_page == "choice") {
        OnCloseSecurityPage();
      }
    });
  }).detach();
}

void SettingsController::OnChooseTheme(const MenuAnchor at) {
  const std::string current = bindings().appearance.empty() ? "system" : std::string(bindings().appearance.c_str());
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : {"system", "light", "dark"}) {
    options.push_back({id, ThemeDisplayLabel(id).c_str(), current == id});
  }
  ShowChoice(at, "theme", ViewText("settings.theme.label"), ViewText("settings.theme.help"), {}, std::move(options),
             [this](const std::string& id) { ApplyThemeChoice(id); });
}

void SettingsController::ApplyThemeChoice(const std::string& appearance_pref) {
  if (suppress_auto_save_) {
    return;
  }
  bindings().appearance = appearance_pref.c_str();
  bindings().appearance_label = ThemeDisplayLabel(appearance_pref).c_str();
  PullBindingsToUiState();
  // Live apply via app port; SessionStore → ConfigApplyBridge re-applies after flush.
  if (commands_.apply_appearance) {
    commands_.apply_appearance(appearance_pref);
  }
  MarkSectionDirty("appearance");
  FlushPending();
  DirtyAll();
}

void SettingsController::OnChooseLanguage(const MenuAnchor at) {
  if (!commands_.language_display_label || !commands_.available_locales) {
    log().warning << "OnChooseLanguage: locale ports not bound";
    return;
  }

  const std::string current = bindings().language.empty() ? "system" : std::string(bindings().language.c_str());
  std::vector<SettingsChoicePage::Option> options;
  options.push_back({"system", commands_.language_display_label("system").c_str(), current == "system"});
  for (const LocaleInfo& info : commands_.available_locales()) {
    options.push_back({info.tag.c_str(), commands_.language_display_label(info.tag).c_str(), current == info.tag});
  }
  ShowChoice(at, "language", ViewText("settings.language.label"), ViewText("settings.language.help"), {},
             std::move(options), [this](const std::string& id) { ApplyLanguageChoice(id); });
}

void SettingsController::ApplyLanguageChoice(const std::string& language_pref) {
  if (suppress_auto_save_) {
    return;
  }
  bindings().language = language_pref.c_str();
  if (commands_.language_display_label) {
    bindings().language_label = commands_.language_display_label(language_pref).c_str();
  } else {
    bindings().language_label = language_pref.c_str();
  }
  PullBindingsToUiState();
  MarkSectionDirty("appearance");
  FlushPending();
  DirtyAll();
}

std::vector<SettingsChoicePage::Option> SettingsController::BackendChoiceOptions() const {
  const std::string current = bindings().backend_env.c_str();
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : BackendChoicesOffered(ui_state_.backend_prod_available, ui_state_.backend_staging_available,
                                              ui_state_.backend_dev_available, ui_state_.show_tester_options == "on")) {
    options.push_back({id, BackendDisplayLabel(id).c_str(), current == id});
  }
  return options;
}

void SettingsController::OnChooseBackend(const MenuAnchor at) {
  ShowChoice(at, "backend", ViewText("settings.network.backend"), ViewText("settings.network.backend.help"), {},
             BackendChoiceOptions(), [this](const std::string& id) { ApplyBackendChoice(id); });
}

bool SettingsController::CanQuit() const {
  return quit_override_ ? quit_override_->can_quit : !ViewOnMobile();
}

void SettingsController::QuitApp() {
  if (quit_override_) {
    if (quit_override_->quit) {
      quit_override_->quit();
    }
    return;
  }
  Backend::RequestExit();
}

void SettingsController::SaveBackendChoice(const std::string& env) {
  ui_state_.backend_env = env;
  PushUiStateToBindings();
  MarkSectionDirty("network");
  FlushPending();
  DirtyAll();
  if (CanQuit()) {
    return;
  }
  // No quit here: pin a banner while the saved service differs from the one this run started on.
  ShowRestartBanner(BackendSwitchPending(Store().Snapshot().config, Store().Snapshot().backend_key));
}

void SettingsController::ShowRestartBanner(const bool pending) {
  if (pending && !restart_banner_shown_ && shell_feedback_.show_banner) {
    shell_feedback_.show_banner(ViewText("settings.network.backend.restart_banner"), true);
    restart_banner_shown_ = true;
  } else if (!pending && restart_banner_shown_ && shell_feedback_.dismiss_banner) {
    shell_feedback_.dismiss_banner();
    restart_banner_shown_ = false;
  }
}

void SettingsController::ApplyBackendChoice(const std::string& env) {
  if (suppress_auto_save_) {
    return;
  }
  // Against what the choice page shows as selected (bindings().backend_env, see BackendChoiceOptions).
  const std::string original = bindings().backend_env.c_str();
  if (!BackendSwitchNeedsConfirm(original, env)) {
    return;
  }
  if (!shell_feedback_.show_confirm) {
    SaveBackendChoice(env);
    return;
  }
  // Nothing is saved until confirmed, so a cancel leaves the original selected.
  const std::string orig_label = BackendDisplayLabel(original);
  const std::string dest_label = BackendDisplayLabel(env);
  shell_feedback_.show_confirm(
      ViewText("settings.network.backend.switch_title"),
      ViewText("settings.network.backend.switch_confirm", {{"origEnv", orig_label}, {"destEnv", dest_label}}),
      [this, env, dest_label](const bool ok) {
        if (!ok) {
          return;
        }
        SaveBackendChoice(env);
        if (ParseBackendEnv(Store().Snapshot().config.backend.env) != ParseBackendEnv(env)) {
          return; // the save failed (reported by the flush): do not quit or claim a switch
        }
        if (CanQuit()) {
          QuitApp();
        } else if (BackendSwitchPending(Store().Snapshot().config, Store().Snapshot().backend_key) &&
                   shell_feedback_.show_alert) {
          // Only a switch away from the running service needs a reopen; back to it, the banner is gone and that is all.
          shell_feedback_.show_alert(ViewText("settings.network.backend.switch_title"),
                                     ViewText("settings.network.backend.switched_reopen", {{"destEnv", dest_label}}),
                                     {}, ViewText("common.ok"));
        }
      },
      ViewText("common.yes"));
}

void SettingsController::OnChooseDirectConnections(const MenuAnchor at) {
  const std::string current =
      bindings().direct_connections.empty() ? "contacts" : std::string(bindings().direct_connections.c_str());
  std::vector<SettingsChoicePage::Option> options;
  for (const mesh::DirectAudience audience : {mesh::DirectAudience::Everyone, mesh::DirectAudience::Contacts,
                                              mesh::DirectAudience::Friendly, mesh::DirectAudience::Nobody}) {
    const std::string id = mesh::DirectAudienceName(audience);
    options.push_back({id.c_str(), DirectConnectionsDisplayLabel(id).c_str(), current == id});
  }
  ShowChoice(at, "direct_connections", ViewText("settings.network.direct_connections"),
             ViewText("settings.network.direct_connections.help"), "settings.network.direct_connections",
             std::move(options), [this](const std::string& id) { ApplyDirectConnectionsChoice(id); });
}

void SettingsController::ApplyDirectConnectionsChoice(const std::string& audience) {
  if (suppress_auto_save_) {
    return;
  }
  bindings().direct_connections = audience.c_str();
  bindings().direct_connections_label = DirectConnectionsDisplayLabel(audience).c_str();
  PullBindingsToUiState();
  MarkSectionDirty("network");
  FlushPending();
  DirtyAll();
}

void SettingsController::OnChooseCallInvitePolicy(const MenuAnchor at) {
  const std::string current =
      bindings().call_invite_policy.empty() ? "everyone" : std::string(bindings().call_invite_policy.c_str());
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : {"everyone", "contacts_only", "nobody"}) {
    options.push_back({id, CallInvitePolicyDisplayLabel(id).c_str(), current == id});
  }
  ShowChoice(at, "call_invite_policy", ViewText("settings.security.calls"), ViewText("settings.security.calls.help"),
             {}, std::move(options), [this](const std::string& id) { ApplyCallInvitePolicyChoice(id); });
}

void SettingsController::ApplyCallInvitePolicyChoice(const std::string& policy) {
  if (suppress_auto_save_) {
    return;
  }
  bindings().call_invite_policy = policy.c_str();
  bindings().call_invite_policy_label = CallInvitePolicyDisplayLabel(policy).c_str();
  PullBindingsToUiState();
  MarkSectionDirty("security");
  FlushPending();
  DirtyAll();
}

void SettingsController::OnChooseUnlockGrace(const MenuAnchor at) {
  const int current = bindings().unlock_grace_minutes;
  std::vector<SettingsChoicePage::Option> options;
  for (const int minutes : OfferedUnlockGraceMinutes()) {
    options.push_back({std::to_string(minutes).c_str(), UnlockGraceDisplayLabel(minutes).c_str(), current == minutes});
  }
  ShowChoice(at, "unlock_grace", ViewText("settings.security.grace.title"), ViewText("settings.security.grace.help"),
             {}, std::move(options), [this](const std::string& id) { ApplyUnlockGraceChoice(id); });
}

void SettingsController::ApplyUnlockGraceChoice(const std::string& minutes_id) {
  if (suppress_auto_save_) {
    return;
  }
  const int minutes = minutes_id == "0"                                  ? 0
                      : minutes_id == "5"                                ? 5
                      : minutes_id == "60"                               ? 60
                      : minutes_id == std::to_string(kUnlockGraceAlways) ? kUnlockGraceAlways
                                                                         : 15;
  bindings().unlock_grace_minutes = minutes;
  bindings().unlock_grace_label = UnlockGraceDisplayLabel(minutes).c_str();
  PullBindingsToUiState();
  MarkSectionDirty("security");
  FlushPending(); // the section saves it, then tells the app (set_grace_minutes)
  DirtyAll();
}

void SettingsController::OnChooseGroupInvitePolicy(const MenuAnchor at) {
  const std::string current =
      bindings().group_invite_policy.empty() ? "everyone" : std::string(bindings().group_invite_policy.c_str());
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : {"everyone", "contacts_only", "nobody"}) {
    options.push_back({id, GroupInvitePolicyDisplayLabel(id).c_str(), current == id});
  }
  ShowChoice(at, "group_invite_policy", ViewText("settings.security.group_invites"),
             ViewText("settings.security.group_invites.help"), {}, std::move(options),
             [this](const std::string& id) { ApplyGroupInvitePolicyChoice(id); });
}

void SettingsController::ApplyGroupInvitePolicyChoice(const std::string& policy) {
  if (suppress_auto_save_) {
    return;
  }
  bindings().group_invite_policy = policy.c_str();
  bindings().group_invite_policy_label = GroupInvitePolicyDisplayLabel(policy).c_str();
  PullBindingsToUiState();
  MarkSectionDirty("security");
  FlushPending();
  DirtyAll();
}

void SettingsController::ApplyAttachmentDownloadPolicyChoice(const std::string& policy) {
  if (suppress_auto_save_) {
    return;
  }
  PullBindingsToUiState();
  ChooseAttachmentDownloadPolicy(ui_state_, policy);
  PushUiStateToBindings();
  MarkSectionDirty("storage");
  FlushPending();
  DirtyAll();
}

void SettingsController::ToggleAttachmentAutoNetwork(const bool cellular) {
  if (suppress_auto_save_) {
    return;
  }
  PullBindingsToUiState();
  pp::dude::present::ToggleAttachmentAutoNetwork(ui_state_, cellular);
  PushUiStateToBindings();
  MarkSectionDirty("storage");
  FlushPending();
  DirtyAll();
}

void SettingsController::RefreshLocalizedChrome() {
  SyncBindingsFromSession();
  InitSections(); // after the sync: the advanced flag comes from the profile prefs
  ApplySupportDiscovery();
  if (!screen().selected_id.empty()) {
    if (const SettingsPage* page = FindSettingsPage(screen().selected_id.c_str())) {
      screen().selected_title = ViewText(page->title_key).c_str();
    }
  }
  DirtyAll();
}

void SettingsController::SyncSupportDiscovery() {
  ApplySupportDiscovery();
  model_.Dirty("support_visible");
  model_.Dirty("support_display_name");
  model_.Dirty("support_subtitle");
}

void SettingsController::ApplySupportDiscovery() {
  bindings().support_visible = false;
  bindings().support_display_name.clear();
  bindings().support_subtitle = ViewText("support.entry.subtitle").c_str();
  if (!commands_.load_support_discovery) {
    return;
  }
  const std::optional<ClientCompatSupport> discovery = commands_.load_support_discovery();
  if (!discovery || !discovery->enabled || discovery->account_id.empty()) {
    return;
  }
  bindings().support_visible = true;
  // Localised title first ("PP 客服" / "PP Support"); the server's display name only when the locale has none.
  const std::string title = ViewText("support.entry.title");
  bindings().support_display_name = title.empty() ? discovery->display_name.c_str() : title.c_str();
}

void SettingsController::OnOpenSupportChat() {
  if (!commands_.open_support_chat) {
    ReportFailure(Error("Support is not available").WithUser(ViewText("settings.support.unavailable")));
    return;
  }
  if (auto opened = commands_.open_support_chat({}); !opened) {
    ReportFailure(opened.error());
  }
}

std::string SettingHelpQuestion(const std::string& label_key) {
  if (label_key.rfind("settings.", 0) != 0) {
    return {};
  }
  const std::string title = ViewText(label_key);
  if (title.empty() || title == label_key) {
    return {};
  }
  return ViewText("settings.help.question", {{"title", title}});
}

void SettingsController::OnAskSettingHelp(const std::string& label_key) {
  const std::string question = SettingHelpQuestion(label_key);
  if (question.empty()) {
    return;
  }
  // Kenneth 2026-11-18 (DEV/PLAN-help-to-support-panel.md): on phones PP 客服 answers it, in the half-screen sheet
  // over this page (the PP 客服 chat itself); no AI first.
  if (commands_.ask_support_panel && commands_.ask_support_panel(question)) {
    return;
  }
  if (!commands_.ask_support) {
    ReportFailure(Error("Support is not available").WithUser(ViewText("settings.support.unavailable")));
    return;
  }
  // The desktop (no panel yet): the question goes straight to PP 客服 and the user watches the answer come.
  if (auto asked = commands_.ask_support(question); !asked) {
    ReportFailure(asked.error());
  }
}

void SettingsController::OnShowSettingNote(const std::string& title_key, const std::string& text_key) {
  // Only this app's own settings strings; a key without text shows nothing rather than its own name.
  const auto text_of = [](const std::string& key) {
    if (key.rfind("settings.", 0) != 0) {
      return std::string();
    }
    const std::string text = ViewText(key);
    return text == key ? std::string() : text;
  };
  const std::string title = text_of(title_key);
  const std::string text = text_of(text_key);
  if (title.empty() || text.empty() || !shell_feedback_.show_alert) {
    return;
  }
  // The shell's alert: a titled card with the sentence and one OK. No network, no AI.
  shell_feedback_.show_alert(title, text, {}, ViewText("common.ok"));
}

void SettingsController::OpenNetworkSettings() {
  OpenSection("advanced");
}

void SettingsController::SelectMeToOpen() {
  // Me at its first page (projects/nav-stacks NV007): the section opens over the Settings home, not over a section the
  // tab kept from before.
  if (shell_navigation_.select_nav_tab_to_open) {
    shell_navigation_.select_nav_tab_to_open(NavTab::Me);
  } else if (shell_navigation_.select_nav_tab) {
    shell_navigation_.select_nav_tab(NavTab::Me);
  }
}

void SettingsController::OpenSection(const std::string& section_id) {
  const ShellChromeSnapshot chrome = ChromeSnapshot();
  if (chrome.nav_tab != NavTab::Me) {
    SelectMeToOpen();
    // OnNavTabActivated clears selection; open the page on the next UI turn.
    AppRuntime::PostUI([this, section_id]() { OnSelectSection(section_id); });
    return;
  }
  OnSelectSection(section_id);
}

bool SettingsController::OfferNodeRelayLink(const std::string& text) {
  const RelayAddKind kind = RelayAddKindOf(text);
  if (kind == RelayAddKind::kHttps) {
    return false;
  }
  const bool listed = std::any_of(screen().sections.begin(), screen().sections.end(),
                                  [](const SectionListRow& section) { return section.id == "advanced"; });
  if (!listed) {
    // My relays is a page of Advanced.
    UserFeedback::Note(ViewText(kind == RelayAddKind::kNodeClaim ? "settings.node_relays.scan.advanced_off.claim"
                                                                 : "settings.node_relays.scan.advanced_off"));
    return true;
  }
  const auto open = [this, text]() {
    OnSelectSection("advanced");
    OpenSecurityPage("relays");
    my_relays_.StartAddWith(text);
  };
  if (ChromeSnapshot().nav_tab != NavTab::Me) {
    SelectMeToOpen();
    AppRuntime::PostUI(open); // OnNavTabActivated clears the selection: open on the next UI turn (as OpenSection)
    return true;
  }
  open();
  return true;
}

void SettingsController::ApplyReachability() {
  const bool mesh_ready =
      commands_.mesh_ready ? commands_.mesh_ready() : (commands_.messaging_ready && commands_.messaging_ready());
  ui_state_.show_connection_card = ui_state_.show_node_toggle && ui_state_.node_enabled == "on" && mesh_ready;
  ui_state_.show_circuit_relay_toggle = ui_state_.show_connection_card;
  ui_state_.show_media_relay_toggle = ui_state_.show_connection_card;
  ui_state_.show_dht_toggle = ui_state_.show_connection_card;
  ui_state_.show_prefer_contacts_toggle = ui_state_.show_connection_card;

  if (ui_state_.show_connection_card && commands_.load_reachability) {
    const SettingsReachabilityView view = commands_.load_reachability();
    ui_state_.reachability_status_label = ReachabilityStatusLabel(view.status);
    ui_state_.reachability_summary = ReachabilitySummary(view);
    ui_state_.reachability_help_kind = view.help_kind;
  } else {
    ui_state_.reachability_status_label.clear();
    ui_state_.reachability_summary.clear();
    ui_state_.reachability_help_kind.clear();
    ui_state_.show_reachability_help = false;
  }

  if (commands_.session_store) {
    const auto& cfg = Store().Snapshot().config.mesh;
    ui_state_.circuit_relay_enabled = cfg.capabilities.circuit_relay ? "on" : "off";
    ui_state_.media_relay_enabled = cfg.capabilities.media_relay ? "on" : "off";
    ui_state_.dht_enabled = cfg.capabilities.dht ? "on" : "off";
    ui_state_.prefer_contacts_for_routing = cfg.prefer_contacts_for_routing ? "on" : "off";
    ui_state_.direct_connections = mesh::DirectAudienceName(cfg.direct_connections);
    ui_state_.trusted_relays_only = cfg.trusted_relays_only ? "on" : "off";
    ui_state_.reachable_without_relay = cfg.reachable_without_relay ? "on" : "off";
  }
  PushUiStateToBindings();
}

void SettingsController::SyncReachability() {
  ApplyReachability();
  DirtyAll();
}

void SettingsController::AckReachabilityNudge(const std::string& status_key) {
  if (status_key != kReachabilityNudgeOutboundOnly && status_key != kReachabilityNudgeBlocked) {
    return;
  }
  if (!commands_.session_store) {
    return;
  }
  ProfilePreferences prefs = Store().Snapshot().profile_prefs;
  const int new_sev = ReachabilityNudgeSeverity(status_key);
  if (new_sev <= ReachabilityNudgeSeverity(prefs.reachability_nudge_acked_status)) {
    return;
  }
  prefs.reachability_nudge_acked_status = status_key;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  if (auto saved = Store().SaveProfilePrefs(prefs); !saved) {
    ReportFailure(saved.error());
    return;
  }
}

void SettingsController::ToggleNodeEnabled() {
  if (!bindings().show_node_toggle) {
    return;
  }
  bindings().node_enabled = bindings().node_enabled == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  ApplyReachability();
  DirtyAll();
}

void SettingsController::RetestReachability() {
  if (Commands().run_reachability_probe) {
    Commands().run_reachability_probe(false);
  }
  SyncReachability();
}

void SettingsController::TryUpnpPort() {
  if (Commands().try_upnp_port_mapping) {
    Commands().try_upnp_port_mapping();
  }
  SyncReachability();
}

void SettingsController::ShowReachabilityHelp() {
  bindings().show_reachability_help = true;
  PullBindingsToUiState();
  DirtyAll();
}

void SettingsController::DismissReachabilityHelp() {
  const std::string help_kind = bindings().reachability_help_kind.c_str();
  bindings().show_reachability_help = false;
  PullBindingsToUiState();
  if (help_kind == kReachabilityNudgeOutboundOnly || help_kind == kReachabilityNudgeBlocked) {
    AckReachabilityNudge(help_kind);
  }
  DirtyAll();
}

void SettingsController::ToggleCircuitRelay() {
  if (!bindings().show_circuit_relay_toggle) {
    return;
  }
  bindings().circuit_relay_enabled = bindings().circuit_relay_enabled == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleMediaRelay() {
  if (!bindings().show_media_relay_toggle) {
    return;
  }
  bindings().media_relay_enabled = bindings().media_relay_enabled == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleDht() {
  if (!bindings().show_dht_toggle) {
    return;
  }
  bindings().dht_enabled = bindings().dht_enabled == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::TogglePreferContacts() {
  if (!bindings().show_prefer_contacts_toggle) {
    return;
  }
  bindings().prefer_contacts_for_routing = bindings().prefer_contacts_for_routing == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleReachableWithoutRelay() {
  bindings().reachable_without_relay = bindings().reachable_without_relay == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleTrustedRelays() {
  bindings().trusted_relays_only = bindings().trusted_relays_only == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("network", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleShowNotifications() {
  bindings().show_notifications = bindings().show_notifications == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("profile", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleShowNotificationPreview() {
  bindings().show_notification_preview = bindings().show_notification_preview == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("profile", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleStayConnected() {
  bindings().stay_connected = bindings().stay_connected == "on" ? "off" : "on";
  ApplyNotificationTips(); // the auto-start and battery rows follow this switch
  PullBindingsToUiState();
  MarkSectionDirty("profile", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleLanDiscovery() {
  if (bindings().profile_registered != "yes") {
    return; // the row is greyed until there is an account: its prompt must not come up during account setup
  }
  const bool enabled = bindings().lan_discovery != "on";
  if (commands_.set_lan_discovery && !commands_.set_lan_discovery(enabled)) { // the system's prompt follows this tap
    return;                                                                   // not saved: the switch stays as it was
  }
  bindings().lan_discovery = enabled ? "on" : "off";
  PullBindingsToUiState();
  MarkSectionDirty("profile", /*show_toast=*/false);
  DirtyAll();
  if (enabled) {
    CheckLocalNetworkAccess(/*explain=*/true); // the system's alert, the first time, comes from this check
  } else {
    ++lan_probe_generation_; // an answer still on its way is for a switch that is off now
  }
}

void SettingsController::OnForegrounded() {
  const bool stored_on =
      commands_.session_store && Store().IsInitialized() && Store().Snapshot().profile_prefs.lan_discovery_enabled;
  if (bindings().lan_discovery == "on" || stored_on) {
    CheckLocalNetworkAccess(/*explain=*/false);
  }
}

void SettingsController::CheckLocalNetworkAccess(const bool explain) {
  if (!commands_.probe_local_network) {
    return;
  }
  const uint64_t generation = ++lan_probe_generation_;
  commands_.probe_local_network([this, alive = alive_, generation, explain](const LocalNetworkAccess access) {
    if (!*alive || generation != lan_probe_generation_ || access != LocalNetworkAccess::Denied) {
      return; // Granted and Unknown leave the switch as it is
    }
    if (commands_.set_lan_discovery && !commands_.set_lan_discovery(false)) {
      return; // not saved: the switch stays as it was (and says so honestly)
    }
    bindings().lan_discovery = "off";
    PullBindingsToUiState();
    MarkSectionDirty("profile", /*show_toast=*/false);
    DirtyAll();
    if (explain) {
      ExplainLocalNetworkOff();
    }
  });
}

void SettingsController::ExplainLocalNetworkOff() {
  if (!shell_feedback_.show_confirm_labeled) {
    return;
  }
  shell_feedback_.show_confirm_labeled(
      ViewText("settings.network.lan_denied.title"), ViewText("settings.network.lan_denied.body"),
      [this, alive = alive_](const bool open_settings) {
        if (*alive && open_settings && commands_.open_app_settings) {
          commands_.open_app_settings();
        }
      },
      ViewText("settings.network.lan_denied.open"), ViewText("settings.network.lan_denied.later"));
}

void SettingsController::ToggleTransparency() {
  // The switch reads "Transparency" (on by default): on is reduce_transparency off.
  bindings().reduce_transparency = bindings().reduce_transparency == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("appearance", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleCallDiagnostics() {
  bindings().call_diagnostics = bindings().call_diagnostics == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("appearance", /*show_toast=*/false);
  DirtyAll();
}

Roe<void> ClearAskAiIntroSeen(SessionStore& store) {
  ProfilePreferences prefs = store.Snapshot().profile_prefs;
  prefs.ai_panel_intro_seen = false;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  return store.SaveProfilePrefs(prefs);
}

void SettingsController::ShowAskAiIntroAgain() {
  if (!commands_.session_store) {
    return;
  }
  if (auto saved = ClearAskAiIntroSeen(Store()); !saved) {
    ReportFailure(saved.error());
    return;
  }
  UserFeedback::Ok(ViewText("settings.tester.show_ask_ai_intro.done"));
}

void SettingsController::ToggleHomeAnimatedLogo() {
  // Phones only (Me → AI assistant): on draws the AI Home's logo as the animated mascot (the look picked below it), off
  // keeps the static app icon. Saved at once, like the AI dot's switches: ConfigApplyBridge hands the pref to the shell,
  // which swaps the logo on the next frame.
  if (!commands_.session_store) {
    return;
  }
  const bool animated = bindings().home_animated_logo != "on";
  ProfilePreferences prefs = Store().Snapshot().profile_prefs;
  prefs.home_animated_logo = animated;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  if (auto saved = Store().SaveProfilePrefs(prefs); !saved) {
    ReportFailure(saved.error());
    return;
  }
  bindings().home_animated_logo = animated ? "on" : "off";
  PullBindingsToUiState();
  model_.Dirty("home_animated_logo");
}

void SettingsController::ToggleHomeShowDynamic() {
  // Phones only: on shows the 动态 widgets section on Home, off is the minimal AI-first Home. Saved through the
  // appearance section (SaveProfilePrefs), which the Home's prefs listener picks up to redraw.
  bindings().home_show_dynamic = bindings().home_show_dynamic == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("appearance", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::ToggleAiDot() {
  SaveAiDot(!screen().ai_dot_shown, ai_dot_look_pref_, ai_dot_size_.c_str());
}

std::vector<SettingsController::AiLookOption> SettingsController::AiLookOptions() {
  std::vector<AiLookOption> options;
  const std::string language = LocalizationService::Instance().ResolvedLanguage();
  const MascotPackLook& fallback = LookOrDefault(kDefaultLook, BuiltInMascotPack());
  for (const MascotPackLook& look : ActiveMascotPack().looks) {
    if (IsPickable(look)) {
      // A downloaded look without a picture of its own shows the default look's.
      const std::string icon = look.icon.empty() ? LookFileSrc(fallback, fallback.icon) : LookFileSrc(look, look.icon);
      const std::string name = look.name_key.empty() ? LookName(look, language) : ViewText(look.name_key);
      options.push_back({look.id.c_str(), icon.c_str(), name.c_str()});
    }
  }
  return options;
}

std::string SettingsController::AiLookShown(const std::string& pref, const std::vector<AiLookOption>& options) {
  for (const AiLookOption& option : options) {
    if (pref == option.id.c_str()) {
      return pref;
    }
  }
  return "auto"; // an id no look in use has (a pack not loaded yet, or withdrawn): Auto lit, the pref kept
}

void SettingsController::SetAiDotLook(const std::string& look) {
  if (!IsLookPref(look)) {
    return;
  }
  SaveAiDot(screen().ai_dot_shown, look, ai_dot_size_.c_str());
}

void SettingsController::OnChooseAiDotSize(const MenuAnchor at) {
  const std::string current = ai_dot_size_.c_str();
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : {"s", "m", "l"}) {
    options.push_back({id, ViewText(std::string("settings.ai_dot.size_") + id).c_str(), current == id});
  }
  ShowChoice(at, "ai_dot_size", ViewText("settings.ai_dot.size"), {}, {}, std::move(options),
             [this](const std::string& id) { SaveAiDot(screen().ai_dot_shown, ai_dot_look_pref_, id); });
}

void SettingsController::SaveAiDot(const bool shown, const std::string& look, const std::string& size) {
  if (!commands_.session_store) {
    return;
  }
  // Saved at once (no section flush): ConfigApplyBridge hands the new prefs to the shell, which shows, hides or
  // redraws the dot on the next frame.
  ProfilePreferences prefs = Store().Snapshot().profile_prefs;
  prefs.ai_dot_shown = shown;
  prefs.ai_dot_look = look;
  prefs.ai_dot_size = size;
  prefs.schema_version = ProfilePreferences::kSchemaVersion;
  if (auto saved = Store().SaveProfilePrefs(prefs); !saved) {
    ReportFailure(saved.error());
    return;
  }
  screen().ai_dot_shown = shown;
  ai_dot_look_pref_ = look;
  screen().ai_dot_look = AiLookShown(look, screen().ai_look_options).c_str();
  ai_dot_size_ = size.c_str();
  screen().ai_dot_size_label = ViewText("settings.ai_dot.size_" + size).c_str();
  model_.Dirty("ai_dot_shown");
  model_.Dirty("ai_dot_look");
  model_.Dirty("ai_dot_size_label");
}

void SettingsController::OnTapVersion() {
  const bool was_on = bindings().show_tester_options == "on";
  const VersionTapCounter::Result tap = version_taps_.Tap(SDL_GetTicks());
  if (tap.action == VersionTapCounter::Action::Toggle) {
    ToggleShowTesterOptions();
    UserFeedback::Ok(ViewText(was_on ? "settings.help.tester_off" : "settings.help.tester_on"));
  } else if (tap.action == VersionTapCounter::Action::Hint) {
    UserFeedback::Ok(ViewText(was_on ? "settings.help.tap_close" : "settings.help.tap_open",
                              {{"n", std::to_string(tap.taps_left)}}));
  }
}

void SettingsController::ToggleShowAdvancedSettings() {
  bindings().show_advanced_settings = bindings().show_advanced_settings == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("about", /*show_toast=*/false);
  InitSections(); // the advanced-only sections appear or go
  PushUiStateToBindings();
  DirtyAll();
}

void SettingsController::ToggleShowTesterOptions() {
  bindings().show_tester_options = bindings().show_tester_options == "on" ? "off" : "on";
  PullBindingsToUiState();
  MarkSectionDirty("about", /*show_toast=*/false);
  InitSections(); // the Test options page appears or goes
  PushUiStateToBindings();
  DirtyAll();
}

void SettingsController::OnChooseCloseAction(const MenuAnchor at) {
  const std::string current = bindings().close_action.empty() ? "ask" : std::string(bindings().close_action.c_str());
  std::vector<SettingsChoicePage::Option> options;
  for (const char* id : {"ask", "background", "quit"}) {
    options.push_back({id, CloseActionDisplayLabel(id).c_str(), current == id});
  }
  ShowChoice(at, "close_action", ViewText("settings.help.close_action"), {}, {}, std::move(options),
             [this](const std::string& id) { ApplyCloseActionChoice(id); });
}

void SettingsController::ApplyCloseActionChoice(const std::string& action) {
  if (suppress_auto_save_) {
    return;
  }
  bindings().close_action = action.c_str();
  bindings().close_action_label = CloseActionDisplayLabel(action).c_str();
  PullBindingsToUiState();
  MarkSectionDirty("about", /*show_toast=*/false);
  FlushPending(); // the shell reads the stored choice at the next press of the close button
  DirtyAll();
}

void SettingsController::ToggleAutoRenewRegistration() {
  bindings().auto_renew_registration = bindings().auto_renew_registration == "auto" ? "off" : "auto";
  PullBindingsToUiState();
  MarkSectionDirty("profile", /*show_toast=*/false);
  DirtyAll();
}

void SettingsController::OnAddMcpServer() {
  bindings().mcp_servers.push_back({});
  ui_state_.mcp_servers.push_back({});
  model_.Dirty("mcp_servers");
  MarkSectionDirty("integrations");
}

void SettingsController::OnRemoveMcpServer(const int index) {
  if (index < 0 || index >= static_cast<int>(bindings().mcp_servers.size())) {
    return;
  }
  bindings().mcp_servers.erase(bindings().mcp_servers.begin() + index);
  PullBindingsToUiState();
  if (index < static_cast<int>(ui_state_.mcp_servers.size())) {
    ui_state_.mcp_servers.erase(ui_state_.mcp_servers.begin() + index);
  }
  PushUiStateToBindings();
  model_.Dirty("mcp_servers");
  MarkSectionDirty("integrations");
}

void SettingsController::ShowStatus(const std::string& status) {
  screen().status = status.c_str();
  model_.Dirty("status");
}

void SettingsController::OnProfileUnlocked() {
  Resync(/*include_profile_nickname=*/true);
}

void SettingsController::OnOwnIconChanged() {
  Resync(/*include_profile_nickname=*/false); // an edit of the name in progress is left alone
}

void SettingsController::Resync(const bool include_profile_nickname) {
  SyncBindingsFromSession();
  DirtyAll(include_profile_nickname);
}

SettingsUiState& SettingsController::UiState() {
  return ui_state_;
}

void SettingsController::PullFromView() {
  PullBindingsToUiState();
}

void SettingsController::PushToView(const bool include_profile_nickname) {
  PushUiStateToBindings();
  DirtyAll(include_profile_nickname);
}

void SettingsController::SaveProfileNickname() {
  CommitProfileNickname(/*show_toast=*/false);
}

void SettingsController::RequestSyncLayout(const char* reason) {
  if (shell_navigation_.request_sync_layout) {
    shell_navigation_.request_sync_layout(/*restore_focus_after=*/false, reason);
  }
}

void SettingsController::OnBiometricLost() {
  bindings().security_biometric_on = false;
  ui_state_.security_biometric_on = false;
  model_.Dirty("security_biometric_on");
}

void SettingsController::OpenChangePin() {
  security_actions_.ChangePin();
}

void SettingsController::OpenRecoveryPage() {
  OpenSecurityPage("recovery");
}

void SettingsController::CloseRecoveryPage() {
  if (screen().security_page == "recovery") {
    OnCloseSecurityPage();
  }
}

Roe<void> SettingsController::ForgetToolPermissions() {
  auto* security = dynamic_cast<SecuritySettingsSection*>(FindHandler("security"));
  if (!security) {
    return Error("Security settings unavailable");
  }
  PullBindingsToUiState();
  if (auto reset = security->ResetToolPermissions(ui_state_, Store()); !reset) {
    return reset.error();
  }
  PushUiStateToBindings();
  DirtyAll(false);
  MaybeShowSaveToast("security");
  return {};
}

void SettingsController::OpenBlockedPeople() {
  if (commands_.open_blocked_people) {
    commands_.open_blocked_people();
  }
}

void SettingsController::OnLlmFieldChanged() {
  MarkSectionDirty("llm");
}

void SettingsController::OnIntegrationsFieldChanged() {
  MarkSectionDirty("integrations");
}

void SettingsController::OnProfileNicknameCommit() {
  CommitProfileNickname(/*show_toast=*/false);
}

void SettingsController::OpenNotificationSettingsPage() {
  OpenNotificationSettings();
}

void SettingsController::OpenNotificationFixPage(const std::string& fix) {
  if (fix == "notifications") {
    OpenNotificationFix(NotificationFix::AppNotifications);
  } else if (fix == "silenced") {
    OpenNotificationFix(NotificationFix::DoNotDisturb);
  } else if (fix == "battery") {
    OpenNotificationFix(NotificationFix::Battery);
  } else if (fix == "autostart") {
    OpenNotificationFix(NotificationFix::Autostart);
  }
}

void SettingsController::OpenUiPerfTest() {
  if constexpr (kDevToolsBuild) {
    if (open_ui_perf_test_) {
      open_ui_perf_test_();
    }
  }
}

void SettingsController::SimulateChatsLink(const std::string& state) {
  if constexpr (kDevToolsBuild) {
    if (simulate_chats_link_) {
      simulate_chats_link_(state);
    }
  }
}

void SettingsController::OpenHomeEdit() {
  if (open_home_edit_) {
    open_home_edit_();
  }
}

void SettingsController::QuitIfAllowed() {
  if (CanQuit()) {
    QuitApp();
  }
}

} // namespace pp::dude::present
