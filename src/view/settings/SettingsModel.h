#pragma once

#include "view/TapAnchor.h"
#include "view/settings/SettingsChoicePage.h"

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
class DataModelConstructor;
} // namespace ui

namespace pp::dude::view {

/** One row of Me's section list. */
struct SettingsSectionRow {
  std::string id;
  std::string title;
  std::string subtitle;
  /** The Home list group (SettingsPage::home_group). */
  int group = 0;
  /** A count beside the chevron (Nodes: invites to answer and payments due); 0 draws none. */
  int badge = 0;
};

/** One MCP server of Me → Integrations. */
struct McpServerRow {
  std::string id;
  std::string url;
  std::string command;
  std::string args_text;
  bool enabled = true;
};

/** A look's button in Me → AI assistant → Look (after the fixed "Auto"): its id, picture and name. */
struct AiLookOption {
  std::string id;
  std::string icon; ///< Relative to the settings views.
  std::string name;
};

/** The sections' fields as the settings model shows them (and as the editable ones hold the person's edits). */
struct SettingsBindings {
  std::string llm_preset = "brief";
  std::string llm_preset_label;
  std::string llm_base_url;
  std::string llm_model;
  std::string llm_api_key;
  std::string llm_api_key_env;
  std::string promoted_mcp_url;
  std::string search_provider = "duckduckgo";
  std::vector<McpServerRow> mcp_servers;
  std::string relay_base_url;
  std::string directory_base_url;
  std::string registration_base_url;
  std::string service_account_locker;
  std::string service_client_compat;
  std::string service_llm_gateway;
  std::string service_llm_token;
  std::string service_crash_intake;
  std::string service_mesh_nodes;
  std::string service_promoted_mcp;
  std::string backend_services_missing;
  std::string node_enabled = "on";
  bool show_node_toggle = true;
  std::string amp_listen_multiaddr;
  std::string mesh_status_message;
  std::string reachability_status_label;
  std::string reachability_summary;
  std::string reachability_help_kind;
  bool show_connection_card = false;
  bool show_reachability_help = false;
  std::string circuit_relay_enabled = "off";
  bool show_circuit_relay_toggle = false;
  std::string media_relay_enabled = "on";
  bool show_media_relay_toggle = false;
  std::string dht_enabled = "off";
  bool show_dht_toggle = false;
  std::string prefer_contacts_for_routing = "on";
  std::string backend_env = "prod";
  std::string backend_label;
  bool backend_restart_pending = false;
  bool backend_is_custom = false;
  /** The backend's relay names no relay ID: not used in this build (MR008). */
  bool relay_id_missing = false;
  bool registration_required = false;
  /** Hidden in the UI demo app (BackendSwitchVisible). */
  bool show_backend_switch = true;
  std::string direct_connections = "contacts";
  std::string direct_connections_label;
  std::string trusted_relays_only = "off";
  std::string reachable_without_relay = "off";
  bool show_prefer_contacts_toggle = false;
  std::string profile_nickname;
  std::string profile_peer_id;
  std::string profile_account_id;
  std::string profile_account_id_display;
  std::string profile_registered = "no";
  std::string profile_registration_status = "not registered";
  std::string profile_registration_expires;
  std::string profile_register_label = "Register on network";
  bool profile_show_register = true;
  bool profile_register_primary = true;
  bool profile_show_rotate = false;
  std::string profile_icon_src;
  bool profile_has_icon = false;
  bool profile_icon_uploading = false;
  bool profile_show_clear_icon = false;
  std::string profile_avatar_letter = "?";
  int profile_avatar_tone = 0;
  std::string auto_renew_registration = "auto";
  std::string show_notifications = "on";
  std::string show_notification_preview = "on";
  std::string stay_connected = "off";
  std::string lan_discovery = "off";
  /** The "Stay connected" row shows (Android: phones without a push service). */
  bool stay_connected_available = false;
  /** The "banner style" tip row shows (iOS: PP's banner style is "Temporary", which cuts a call ringtone short). */
  bool call_banner_tip_available = false;
  /** The Android tips on Me → Notifications (ComputeNotificationTips). */
  bool tip_notifications_blocked = false;
  bool tip_silenced = false;
  bool tip_battery = false;
  bool tip_autostart = false;
  /** The sentence under "Stay connected": the plain one, or the one that says why the phone needs the switch. */
  bool stay_help_plain = true;
  bool stay_help_build = false;
  bool stay_help_no_google = false;
  /** kDevToolsBuild: the About page shows the developer-only rows. */
  bool dev_tools_available = false;
  std::string brief_llm_key_masked;
  std::string appearance = "system";
  std::string appearance_label = "System";
  std::string language = "system";
  std::string language_label = "System";
  std::string reduce_transparency = "off";
  std::string call_diagnostics = "off";
  std::string home_show_dynamic = "off";
  std::string home_animated_logo = "on";
  std::string show_advanced_settings = "off";
  /** show_advanced_settings == "on"; templates gate technical rows on it. */
  bool advanced = false;
  std::string show_tester_options = "off";
  /** What the title-bar close button does (Windows / Linux): "ask", "background" or "quit". */
  std::string close_action = "ask";
  std::string close_action_label;
  bool close_action_available = false;
  bool can_quit = false;
  /** show_tester_options == "on"; the Test options page gates on it. */
  bool tester = false;
  std::string profile_label;
  std::string config_dir;
  std::string data_dir;
  std::string profile_dir;
  std::string attachment_download_policy = "smart";
  std::string attachment_download_policy_label;
  std::string attachment_auto_on_wifi = "on";
  std::string attachment_auto_on_cellular = "off";
  /** Phone and "everything" chosen: the Wi-Fi / mobile-network ticks show. */
  bool attachment_auto_toggles_visible = false;
  std::string pin_protection_status;
  bool pin_protection_is_default = false;
  bool pin_protection_not_setup = false;
  bool security_can_change_pin = false;
  bool security_can_export_link = false;
  bool security_has_recovery_phrase = false;
  /** PIN grace window (#21): the minutes (not bound) and the row's label; the row shows when grace_shown. */
  int unlock_grace_minutes = 15;
  std::string unlock_grace_label;
  bool pin_calls_note_shown = false; // PIN page caption about calls: an own PIN on an iPhone
  bool security_grace_shown = false;
  /** Face / fingerprint unlock (at-rest A014): the switch shows, its state, its title. */
  bool security_biometric_shown = false;
  bool security_biometric_on = false;
  std::string security_biometric_label;
  bool security_screen_protection_shown = false;
  bool security_screen_protection_on = true;
  std::string security_screen_protection_hint;
  std::string group_invite_policy = "everyone";
  std::string group_invite_policy_label = "Everyone";
  std::string call_invite_policy = "everyone";
  std::string call_invite_policy_label = "Everyone";
  std::string tool_permissions_summary = "None saved";
  bool tool_permissions_has_saved = false;
  std::string app_name;
  std::string app_version;
  std::string app_build;
  /** "" in a store build: the "Tester build" line is hidden (RC022). */
  std::string tester_build_number;
  bool support_visible = false;
  std::string support_display_name;
  std::string support_subtitle;
};

/** The screen's own fields: the section list, the open section, the page pushed over it and the AI dot's rows. */
struct SettingsScreen {
  std::vector<SettingsSectionRow> sections;
  std::string selected_id;
  std::string selected_title;
  bool show_detail = false;
  /**
   * Phones: the page pushed over the section ("" none; Security's "change_pin", "transfer"; "choice", a pick-one-value
   * page of any section) and its title.
   */
  std::string security_page;
  std::string security_page_title;
  SettingsChoicePage choice_page;
  std::string choice_foot;
  std::string choice_help_topic;
  /** Security's "Blocked" row: how many people are blocked (0: no number shown). */
  int blocked_count = 0;
  /** Me → AI assistant (phones): the AI dot's switch, the lit look button (AiLookShown), the buttons, the size's name. */
  bool ai_dot_shown = true;
  std::string ai_dot_look = "auto";
  std::vector<AiLookOption> ai_look_options;
  std::string ai_dot_size_label;
  /** The status line under the open section. */
  std::string status;
};

/** What Me's pages let the user do; the settings screen's owner implements it. UI thread. */
class SettingsActions {
public:
  virtual ~SettingsActions() = default;

  // The list and the pages over it.
  virtual void OnSelectSection(const std::string& section_id) = 0;
  virtual void OnBackToList() = 0;
  virtual void OpenSecurityPage(const std::string& page) = 0;
  virtual void OnCloseSecurityPage() = 0;
  virtual void OnPickChoice(const std::string& id) = 0;
  virtual void OnResetSection(const std::string& section_id) = 0;
  virtual void OpenLicence(int index) = 0;
  /** Help → Terms of Use ("terms") or Privacy Policy ("privacy"), on a document page. */
  virtual void OpenLegalText(const std::string& name) = 0;
  virtual void OpenBlockedPeople() = 0;
  virtual void OnOpenSupportChat() = 0;
  virtual void OnAskSettingHelp(const std::string& label_key) = 0;
  virtual void OnShowSettingNote(const std::string& title_key, const std::string& text_key) = 0;

  // Fields edited in place (the model holds the edits until PullBindingsToUiState).
  virtual void OnLlmFieldChanged() = 0;
  /** The desktop's Preset `<select>` changed to `value`. */
  virtual void OnLlmPresetChanged(const std::string& value) = 0;
  virtual void OnIntegrationsFieldChanged() = 0;
  virtual void OnNetworkFieldChanged() = 0;
  /** The nickname field lost focus. */
  virtual void OnProfileNicknameCommit() = 0;
  virtual void EditProfileNickname() = 0;
  virtual void OnAddMcpServer() = 0;
  virtual void OnRemoveMcpServer(int index) = 0;

  // Rows that pick one value: `at` is under the row's value (where the desktop's menu opens).
  virtual void OnChooseTheme(MenuAnchor at) = 0;
  virtual void OnChooseLanguage(MenuAnchor at) = 0;
  virtual void OnChooseAiDotSize(MenuAnchor at) = 0;
  virtual void OnChooseGroupInvitePolicy(MenuAnchor at) = 0;
  virtual void OnChooseCallInvitePolicy(MenuAnchor at) = 0;
  virtual void OnChooseUnlockGrace(MenuAnchor at) = 0;
  virtual void OnChooseLlmPreset(MenuAnchor at) = 0;
  virtual void OnChooseBackend(MenuAnchor at) = 0;
  virtual void OnChooseDirectConnections(MenuAnchor at) = 0;
  virtual void OnChooseCloseAction(MenuAnchor at) = 0;
  virtual void ApplyAttachmentDownloadPolicyChoice(const std::string& policy) = 0;
  virtual void ToggleAttachmentAutoNetwork(bool cellular) = 0;

  // Switches and buttons.
  virtual void ToggleShowNotifications() = 0;
  virtual void ToggleShowNotificationPreview() = 0;
  virtual void ToggleStayConnected() = 0;
  virtual void ToggleLanDiscovery() = 0;
  /** The system's notification settings for the app. */
  virtual void OpenNotificationSettingsPage() = 0;
  /** One Android tip's fix: "notifications", "silenced", "battery" or "autostart". */
  virtual void OpenNotificationFixPage(const std::string& fix) = 0;
  virtual void ToggleTransparency() = 0;
  virtual void ToggleCallDiagnostics() = 0;
  virtual void ShowAskAiIntroAgain() = 0;
  virtual void ToggleHomeShowDynamic() = 0;
  virtual void ToggleHomeAnimatedLogo() = 0;
  /** Developer builds only. */
  virtual void OpenUiPerfTest() = 0;
  /** Developer builds only: "offline", "connecting" or "online". */
  virtual void SimulateChatsLink(const std::string& state) = 0;
  virtual void OpenHomeEdit() = 0;
  virtual void OnTapVersion() = 0;
  virtual void ToggleShowAdvancedSettings() = 0;
  /** "Quit": quits where the platform can. */
  virtual void QuitIfAllowed() = 0;
  virtual void ToggleAiDot() = 0;
  virtual void SetAiDotLook(const std::string& look) = 0;
  virtual void ToggleAutoRenewRegistration() = 0;
  virtual void ToggleNodeEnabled() = 0;
  virtual void RetestReachability() = 0;
  virtual void TryUpnpPort() = 0;
  virtual void ShowReachabilityHelp() = 0;
  virtual void DismissReachabilityHelp() = 0;
  virtual void ToggleCircuitRelay() = 0;
  virtual void ToggleMediaRelay() = 0;
  virtual void ToggleDht() = 0;
  virtual void TogglePreferContacts() = 0;
  virtual void ToggleTrustedRelays() = 0;
  virtual void ToggleReachableWithoutRelay() = 0;
};

/**
 * Me's screen as the "settings" data model shows it: the section list, the open section (mounted from its view), the
 * page pushed over it, and every section's fields. Its parts (profile card, security, storage, …) bind their own
 * fields into the same model. Taps go to SettingsActions. UI thread.
 */
class SettingsModel {
public:
  explicit SettingsModel(SettingsActions& actions);

  /** Registers the "settings" model on `context`; `bind_parts` binds the parts' fields and events into it. */
  bool RegisterModel(ui::Context* context, const std::function<void(ui::DataModelConstructor&)>& bind_parts);
  SettingsBindings& bindings() { return bindings_; }
  const SettingsBindings& bindings() const { return bindings_; }
  SettingsScreen& screen() { return screen_; }
  const SettingsScreen& screen() const { return screen_; }

  /** Every field redrawn; the nickname only with `include_profile_nickname` (it may be being typed). */
  void DirtyAll(bool include_profile_nickname);
  void Dirty(const char* key);
  /** The document laid out now (a page must be in the DOM before the shell plays its push). */
  void Update();
  /** There is a mount for the open section (settings_section.rml's, its pushed page in every column). */
  bool HasSectionMount() const;
  /** Puts `body` into the open section's mount ("" empties it). */
  void MountSection(const std::string& body);
  /** The open section's mount was emptied by a shell remount (a page pushed over it and popped). */
  bool SectionMountEmpty() const;
  /** The link page's QR code side as CSS ("340dp") on this window, beside the settings list on a desktop. */
  std::string LinkQrSide(bool compact) const;

private:
  void Bind(ui::DataModelConstructor& ctor);

  SettingsActions& actions_;
  SettingsBindings bindings_;
  SettingsScreen screen_;
  ui::Context* context_ = nullptr;
};

} // namespace pp::dude::view
