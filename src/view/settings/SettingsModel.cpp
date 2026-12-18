#include "view/settings/SettingsModel.h"

#include "view/ContextMenuHost.h"
#include "view/DataEvent.h"
#include "view/QrDisplay.h"
#include "view/UiEditSession.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/RmlMount.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/Event.h>

#include <utility>

namespace pp::dude::view {

namespace {

constexpr const char* kModel = "settings";
constexpr const char* kSheetMount = "settings-section-mount-sheet";
constexpr const char* kPaneMount = "settings-section-mount-pane";

std::string EventValue(ui::Event& ev) {
  return ev.GetParameter<ui::String>("value", ui::String());
}

/** Under the right side of a settings choice row, where its value is: float menus line up with it. */
MenuAnchor ChoiceRowAnchor(ui::Event& ev) {
  ui::Element* target = ev.GetCurrentElement();
  if (!target) {
    target = ev.GetTargetElement();
  }
  if (!target) {
    return {0, 0};
  }
  ui::Element* anchor = target;
  const int child_count = target->GetNumChildren();
  for (int i = 0; i < child_count; ++i) {
    ui::Element* child = target->GetChild(i);
    if (child && child->IsClassSet("settings-choice-value")) {
      anchor = child;
      break;
    }
  }
  // Match .context-menu-panel min-width so the menu's right edge lines up with the value.
  const ui::Vector2i at = MenuPositionBelowRightAligned(anchor);
  return {at.x, at.y};
}

ui::Element* FindMount(ui::Context* context, const bool sheet) {
  if (!context || context->GetNumDocuments() == 0) {
    return nullptr;
  }
  ui::ElementDocument* doc = context->GetDocument(0);
  if (!doc) {
    return nullptr;
  }
  ui::Element* mount = doc->GetElementById(sheet ? kSheetMount : kPaneMount);
  if (!mount) {
    // Fallback: try the other mount if layout migration left only one present.
    mount = doc->GetElementById(sheet ? kPaneMount : kSheetMount);
  }
  return mount;
}

} // namespace

SettingsModel::SettingsModel(SettingsActions& actions) : actions_(actions) {}

bool SettingsModel::RegisterModel(ui::Context* context,
                                  const std::function<void(ui::DataModelConstructor&)>& bind_parts) {
  if (!context) {
    return false;
  }
  context_ = context;
  return DataModelHost::Instance().Register(context, kModel, [this, &bind_parts](ui::DataModelConstructor& ctor) {
    Bind(ctor);
    if (bind_parts) {
      bind_parts(ctor);
    }
  });
}

void SettingsModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto section_handle = ctor.RegisterStruct<SettingsSectionRow>()) {
    section_handle.RegisterMember("id", &SettingsSectionRow::id);
    section_handle.RegisterMember("title", &SettingsSectionRow::title);
    section_handle.RegisterMember("subtitle", &SettingsSectionRow::subtitle);
    section_handle.RegisterMember("group", &SettingsSectionRow::group);
  }
  if (auto mcp_handle = ctor.RegisterStruct<McpServerRow>()) {
    mcp_handle.RegisterMember("id", &McpServerRow::id);
    mcp_handle.RegisterMember("url", &McpServerRow::url);
    mcp_handle.RegisterMember("command", &McpServerRow::command);
    mcp_handle.RegisterMember("args_text", &McpServerRow::args_text);
    mcp_handle.RegisterMember("enabled", &McpServerRow::enabled);
  }
  if (auto option_handle = ctor.RegisterStruct<SettingsChoicePage::Option>()) {
    option_handle.RegisterMember("id", &SettingsChoicePage::Option::id);
    option_handle.RegisterMember("label", &SettingsChoicePage::Option::label);
    option_handle.RegisterMember("selected", &SettingsChoicePage::Option::selected);
  }
  ctor.RegisterArray<std::vector<SettingsChoicePage::Option>>();
  ctor.RegisterArray<std::vector<SettingsSectionRow>>();
  ctor.RegisterArray<std::vector<McpServerRow>>();
  if (auto look_handle = ctor.RegisterStruct<AiLookOption>()) {
    look_handle.RegisterMember("id", &AiLookOption::id);
    look_handle.RegisterMember("icon", &AiLookOption::icon);
    look_handle.RegisterMember("name", &AiLookOption::name);
  }
  ctor.RegisterArray<std::vector<AiLookOption>>();
  ctor.Bind("sections", &screen_.sections);
  ctor.Bind("selected_id", &screen_.selected_id);
  ctor.Bind("selected_title", &screen_.selected_title);
  ctor.Bind("show_detail", &screen_.show_detail);
  ctor.Bind("security_page", &screen_.security_page);
  ctor.Bind("security_page_title", &screen_.security_page_title);
  ctor.Bind("choice_options", &screen_.choice_page.Options());
  ctor.Bind("choice_foot", &screen_.choice_foot);
  ctor.Bind("choice_help_topic", &screen_.choice_help_topic);
  ctor.Bind("blocked_count", &screen_.blocked_count);
  ctor.Bind("llm_preset", &bindings_.llm_preset);
  ctor.Bind("llm_preset_label", &bindings_.llm_preset_label);
  ctor.Bind("llm_base_url", &bindings_.llm_base_url);
  ctor.Bind("llm_model", &bindings_.llm_model);
  ctor.Bind("llm_api_key", &bindings_.llm_api_key);
  ctor.Bind("llm_api_key_env", &bindings_.llm_api_key_env);
  ctor.Bind("promoted_mcp_url", &bindings_.promoted_mcp_url);
  ctor.Bind("search_provider", &bindings_.search_provider);
  ctor.Bind("mcp_servers", &bindings_.mcp_servers);
  ctor.Bind("relay_base_url", &bindings_.relay_base_url);
  ctor.Bind("directory_base_url", &bindings_.directory_base_url);
  ctor.Bind("registration_base_url", &bindings_.registration_base_url);
  ctor.Bind("service_account_locker", &bindings_.service_account_locker);
  ctor.Bind("service_client_compat", &bindings_.service_client_compat);
  ctor.Bind("service_llm_gateway", &bindings_.service_llm_gateway);
  ctor.Bind("service_llm_token", &bindings_.service_llm_token);
  ctor.Bind("service_crash_intake", &bindings_.service_crash_intake);
  ctor.Bind("service_mesh_nodes", &bindings_.service_mesh_nodes);
  ctor.Bind("service_promoted_mcp", &bindings_.service_promoted_mcp);
  ctor.Bind("backend_services_missing", &bindings_.backend_services_missing);
  ctor.Bind("node_enabled", &bindings_.node_enabled);
  ctor.Bind("show_node_toggle", &bindings_.show_node_toggle);
  ctor.Bind("amp_listen_multiaddr", &bindings_.amp_listen_multiaddr);
  ctor.Bind("mesh_status_message", &bindings_.mesh_status_message);
  ctor.Bind("reachability_status_label", &bindings_.reachability_status_label);
  ctor.Bind("reachability_summary", &bindings_.reachability_summary);
  ctor.Bind("reachability_help_kind", &bindings_.reachability_help_kind);
  ctor.Bind("show_connection_card", &bindings_.show_connection_card);
  ctor.Bind("show_reachability_help", &bindings_.show_reachability_help);
  ctor.Bind("circuit_relay_enabled", &bindings_.circuit_relay_enabled);
  ctor.Bind("show_circuit_relay_toggle", &bindings_.show_circuit_relay_toggle);
  ctor.Bind("media_relay_enabled", &bindings_.media_relay_enabled);
  ctor.Bind("show_media_relay_toggle", &bindings_.show_media_relay_toggle);
  ctor.Bind("dht_enabled", &bindings_.dht_enabled);
  ctor.Bind("show_dht_toggle", &bindings_.show_dht_toggle);
  ctor.Bind("prefer_contacts_for_routing", &bindings_.prefer_contacts_for_routing);
  ctor.Bind("show_backend_switch", &bindings_.show_backend_switch);
  ctor.Bind("backend_label", &bindings_.backend_label);
  ctor.Bind("backend_restart_pending", &bindings_.backend_restart_pending);
  ctor.Bind("backend_is_custom", &bindings_.backend_is_custom);
  ctor.Bind("relay_id_missing", &bindings_.relay_id_missing);
  ctor.Bind("registration_required", &bindings_.registration_required);
  ctor.Bind("direct_connections_label", &bindings_.direct_connections_label);
  ctor.Bind("trusted_relays_only", &bindings_.trusted_relays_only);
  ctor.Bind("reachable_without_relay", &bindings_.reachable_without_relay);
  ctor.Bind("show_prefer_contacts_toggle", &bindings_.show_prefer_contacts_toggle);
  ctor.Bind("profile_nickname", &bindings_.profile_nickname);
  ctor.Bind("profile_peer_id", &bindings_.profile_peer_id);
  ctor.Bind("profile_account_id", &bindings_.profile_account_id);
  ctor.Bind("profile_account_id_display", &bindings_.profile_account_id_display);
  ctor.Bind("profile_registered", &bindings_.profile_registered);
  ctor.Bind("profile_registration_status", &bindings_.profile_registration_status);
  ctor.Bind("profile_registration_expires", &bindings_.profile_registration_expires);
  ctor.Bind("profile_register_label", &bindings_.profile_register_label);
  ctor.Bind("profile_show_register", &bindings_.profile_show_register);
  ctor.Bind("profile_register_primary", &bindings_.profile_register_primary);
  ctor.Bind("profile_show_rotate", &bindings_.profile_show_rotate);
  ctor.Bind("profile_icon_src", &bindings_.profile_icon_src);
  ctor.Bind("profile_has_icon", &bindings_.profile_has_icon);
  ctor.Bind("profile_icon_uploading", &bindings_.profile_icon_uploading);
  ctor.Bind("profile_show_clear_icon", &bindings_.profile_show_clear_icon);
  ctor.Bind("profile_avatar_letter", &bindings_.profile_avatar_letter);
  ctor.Bind("profile_avatar_tone", &bindings_.profile_avatar_tone);
  ctor.Bind("auto_renew_registration", &bindings_.auto_renew_registration);
  ctor.Bind("show_notifications", &bindings_.show_notifications);
  ctor.Bind("show_notification_preview", &bindings_.show_notification_preview);
  ctor.Bind("stay_connected", &bindings_.stay_connected);
  ctor.Bind("lan_discovery", &bindings_.lan_discovery);
  ctor.Bind("stay_connected_available", &bindings_.stay_connected_available);
  ctor.Bind("call_banner_tip_available", &bindings_.call_banner_tip_available);
  ctor.Bind("tip_notifications_blocked", &bindings_.tip_notifications_blocked);
  ctor.Bind("tip_silenced", &bindings_.tip_silenced);
  ctor.Bind("tip_battery", &bindings_.tip_battery);
  ctor.Bind("tip_autostart", &bindings_.tip_autostart);
  ctor.Bind("stay_help_plain", &bindings_.stay_help_plain);
  ctor.Bind("stay_help_build", &bindings_.stay_help_build);
  ctor.Bind("stay_help_no_google", &bindings_.stay_help_no_google);
  ctor.Bind("dev_tools_available", &bindings_.dev_tools_available);
  ctor.Bind("brief_llm_key_masked", &bindings_.brief_llm_key_masked);
  ctor.Bind("appearance", &bindings_.appearance);
  ctor.Bind("appearance_label", &bindings_.appearance_label);
  ctor.Bind("language", &bindings_.language);
  ctor.Bind("language_label", &bindings_.language_label);
  ctor.Bind("reduce_transparency", &bindings_.reduce_transparency);
  ctor.Bind("call_diagnostics", &bindings_.call_diagnostics);
  ctor.Bind("home_show_dynamic", &bindings_.home_show_dynamic);
  ctor.Bind("home_animated_logo", &bindings_.home_animated_logo);
  ctor.Bind("show_advanced_settings", &bindings_.show_advanced_settings);
  ctor.Bind("advanced", &bindings_.advanced);
  ctor.Bind("show_tester_options", &bindings_.show_tester_options);
  ctor.Bind("tester", &bindings_.tester);
  ctor.Bind("close_action_label", &bindings_.close_action_label);
  ctor.Bind("close_action_available", &bindings_.close_action_available);
  ctor.Bind("can_quit", &bindings_.can_quit);
  ctor.Bind("profile_label", &bindings_.profile_label);
  ctor.Bind("config_dir", &bindings_.config_dir);
  ctor.Bind("data_dir", &bindings_.data_dir);
  ctor.Bind("profile_dir", &bindings_.profile_dir);
  ctor.Bind("attachment_download_policy", &bindings_.attachment_download_policy);
  ctor.Bind("attachment_download_policy_label", &bindings_.attachment_download_policy_label);
  ctor.Bind("attachment_auto_on_wifi", &bindings_.attachment_auto_on_wifi);
  ctor.Bind("attachment_auto_on_cellular", &bindings_.attachment_auto_on_cellular);
  ctor.Bind("attachment_auto_toggles_visible", &bindings_.attachment_auto_toggles_visible);
  ctor.Bind("pin_protection_status", &bindings_.pin_protection_status);
  ctor.Bind("pin_protection_is_default", &bindings_.pin_protection_is_default);
  ctor.Bind("pin_protection_not_setup", &bindings_.pin_protection_not_setup);
  ctor.Bind("security_can_change_pin", &bindings_.security_can_change_pin);
  ctor.Bind("security_can_export_link", &bindings_.security_can_export_link);
  ctor.Bind("security_has_recovery_phrase", &bindings_.security_has_recovery_phrase);
  ctor.Bind("unlock_grace_label", &bindings_.unlock_grace_label);
  ctor.Bind("pin_calls_note_shown", &bindings_.pin_calls_note_shown);
  ctor.Bind("security_grace_shown", &bindings_.security_grace_shown);
  ctor.Bind("security_biometric_shown", &bindings_.security_biometric_shown);
  ctor.Bind("security_biometric_on", &bindings_.security_biometric_on);
  ctor.Bind("security_biometric_label", &bindings_.security_biometric_label);
  ctor.Bind("security_screen_protection_shown", &bindings_.security_screen_protection_shown);
  ctor.Bind("security_screen_protection_on", &bindings_.security_screen_protection_on);
  ctor.Bind("security_screen_protection_hint", &bindings_.security_screen_protection_hint);
  ctor.Bind("group_invite_policy", &bindings_.group_invite_policy);
  ctor.Bind("group_invite_policy_label", &bindings_.group_invite_policy_label);
  ctor.Bind("call_invite_policy_label", &bindings_.call_invite_policy_label);
  ctor.Bind("tool_permissions_summary", &bindings_.tool_permissions_summary);
  ctor.Bind("tool_permissions_has_saved", &bindings_.tool_permissions_has_saved);
  ctor.Bind("app_name", &bindings_.app_name);
  ctor.Bind("app_version", &bindings_.app_version);
  ctor.Bind("app_build", &bindings_.app_build);
  ctor.Bind("tester_build_number", &bindings_.tester_build_number);
  ctor.Bind("support_visible", &bindings_.support_visible);
  ctor.Bind("support_display_name", &bindings_.support_display_name);
  ctor.Bind("support_subtitle", &bindings_.support_subtitle);
  ctor.Bind("status", &screen_.status);
  ctor.Bind("ai_dot_shown", &screen_.ai_dot_shown);
  ctor.Bind("ai_dot_look", &screen_.ai_dot_look);
  ctor.Bind("ai_look_options", &screen_.ai_look_options);
  ctor.Bind("ai_dot_size_label", &screen_.ai_dot_size_label);

  SettingsActions& a = actions_;
  const auto at_row = [](void (SettingsActions::*choose)(MenuAnchor), SettingsActions& owner) {
    return DataEventAt([choose, &owner](ui::Event& ev) { (owner.*choose)(ChoiceRowAnchor(ev)); });
  };
  ctor.BindEventCallback("select_section",
                         DataEvent<std::string>([&a](const std::string& id) { a.OnSelectSection(id); }));
  ctor.BindEventCallback("back_to_list", DataEvent<>([&a]() { a.OnBackToList(); }));
  ctor.BindEventCallback("open_security_page",
                         DataEvent<std::string>([&a](const std::string& page) { a.OpenSecurityPage(page); }));
  ctor.BindEventCallback("close_security_page", DataEvent<>([&a]() { a.OnCloseSecurityPage(); }));
  ctor.BindEventCallback("pick_choice", DataEvent<std::string>([&a](const std::string& id) { a.OnPickChoice(id); }));
  ctor.BindEventCallback("open_blocked_people", DataEvent<>([&a]() { a.OpenBlockedPeople(); }));
  ctor.BindEventCallback("reset_section",
                         DataEvent<std::string>([&a](const std::string& id) { a.OnResetSection(id); }));
  ctor.BindEventCallback("open_support_chat", DataEvent<>([&a]() { a.OnOpenSupportChat(); }));
  ctor.BindEventCallback("open_licence", DataEvent<int>([&a](const int index) { a.OpenLicence(index); }));
  ctor.BindEventCallback("ask_setting_help", [&a](ui::DataModelHandle, ui::Event& ev, const ui::VariantList& args) {
    ev.StopPropagation(); // the "?" can sit inside a row that opens a page or toggles a switch
    if (const auto key = data_event_detail::Arg<std::string>(args, 0)) {
      a.OnAskSettingHelp(*key);
    }
  });
  ctor.BindEventCallback("show_setting_note", [&a](ui::DataModelHandle, ui::Event& ev, const ui::VariantList& args) {
    ev.StopPropagation(); // like the "?" that asks: it can sit inside a row that toggles a switch
    const auto title_key = data_event_detail::Arg<std::string>(args, 0);
    const auto text_key = data_event_detail::Arg<std::string>(args, 1);
    if (title_key && text_key) {
      a.OnShowSettingNote(*title_key, *text_key);
    }
  });
  ctor.BindEventCallback("on_llm_field_changed", DataEvent<>([&a]() { a.OnLlmFieldChanged(); }));
  ctor.BindEventCallback("on_llm_preset_changed",
                         DataEventAt([&a](ui::Event& ev) { a.OnLlmPresetChanged(EventValue(ev)); }));
  ctor.BindEventCallback("on_choose_theme", at_row(&SettingsActions::OnChooseTheme, a));
  ctor.BindEventCallback("on_choose_ai_dot_size", at_row(&SettingsActions::OnChooseAiDotSize, a));
  ctor.BindEventCallback("on_choose_language", at_row(&SettingsActions::OnChooseLanguage, a));
  ctor.BindEventCallback("on_choose_group_invite_policy", at_row(&SettingsActions::OnChooseGroupInvitePolicy, a));
  ctor.BindEventCallback("on_choose_call_invite_policy", at_row(&SettingsActions::OnChooseCallInvitePolicy, a));
  ctor.BindEventCallback("on_choose_unlock_grace", at_row(&SettingsActions::OnChooseUnlockGrace, a));
  ctor.BindEventCallback("on_choose_llm_preset", at_row(&SettingsActions::OnChooseLlmPreset, a));
  ctor.BindEventCallback("on_choose_backend", at_row(&SettingsActions::OnChooseBackend, a));
  ctor.BindEventCallback("on_choose_direct_connections", at_row(&SettingsActions::OnChooseDirectConnections, a));
  ctor.BindEventCallback("toggle_attachment_auto_wifi", DataEvent<>([&a]() { a.ToggleAttachmentAutoNetwork(false); }));
  ctor.BindEventCallback("toggle_attachment_auto_cellular",
                         DataEvent<>([&a]() { a.ToggleAttachmentAutoNetwork(true); }));
  ctor.BindEventCallback("choose_attachment_download_policy", DataEvent<std::string>([&a](const std::string& policy) {
                           a.ApplyAttachmentDownloadPolicyChoice(policy);
                         }));
  ctor.BindEventCallback("toggle_show_notifications", DataEvent<>([&a]() { a.ToggleShowNotifications(); }));
  ctor.BindEventCallback("toggle_show_notification_preview",
                         DataEvent<>([&a]() { a.ToggleShowNotificationPreview(); }));
  ctor.BindEventCallback("toggle_stay_connected", DataEvent<>([&a]() { a.ToggleStayConnected(); }));
  ctor.BindEventCallback("toggle_lan_discovery", DataEvent<>([&a]() { a.ToggleLanDiscovery(); }));
  ctor.BindEventCallback("open_notification_settings", DataEvent<>([&a]() { a.OpenNotificationSettingsPage(); }));
  ctor.BindEventCallback("open_notification_fix",
                         DataEvent<std::string>([&a](const std::string& fix) { a.OpenNotificationFixPage(fix); }));
  ctor.BindEventCallback("toggle_transparency", DataEvent<>([&a]() { a.ToggleTransparency(); }));
  ctor.BindEventCallback("toggle_call_diagnostics", DataEvent<>([&a]() { a.ToggleCallDiagnostics(); }));
  ctor.BindEventCallback("show_ask_ai_intro_again", DataEvent<>([&a]() { a.ShowAskAiIntroAgain(); }));
  ctor.BindEventCallback("toggle_home_show_dynamic", DataEvent<>([&a]() { a.ToggleHomeShowDynamic(); }));
  ctor.BindEventCallback("toggle_home_animated_logo", DataEvent<>([&a]() { a.ToggleHomeAnimatedLogo(); }));
  ctor.BindEventCallback("open_ui_perf_test", DataEvent<>([&a]() { a.OpenUiPerfTest(); }));
  for (const char* state : {"offline", "connecting", "online"}) {
    ctor.BindEventCallback(std::string("simulate_chats_link_") + state,
                           DataEvent<>([&a, state]() { a.SimulateChatsLink(state); }));
  }
  ctor.BindEventCallback("open_home_edit", DataEvent<>([&a]() { a.OpenHomeEdit(); }));
  ctor.BindEventCallback("tap_version", DataEvent<>([&a]() { a.OnTapVersion(); }));
  ctor.BindEventCallback("toggle_advanced_settings", DataEvent<>([&a]() { a.ToggleShowAdvancedSettings(); }));
  ctor.BindEventCallback("on_choose_close_action", at_row(&SettingsActions::OnChooseCloseAction, a));
  ctor.BindEventCallback("quit_app", DataEvent<>([&a]() { a.QuitIfAllowed(); }));
  ctor.BindEventCallback("open_terms", DataEvent<>([]() { UserFeedback::Ok(ViewText("settings.help.coming_soon")); }));
  ctor.BindEventCallback("open_privacy_policy",
                         DataEvent<>([]() { UserFeedback::Ok(ViewText("settings.help.coming_soon")); }));
  ctor.BindEventCallback("toggle_ai_dot", DataEvent<>([&a]() { a.ToggleAiDot(); }));
  ctor.BindEventCallback("set_ai_dot_look",
                         DataEvent<std::string>([&a](const std::string& look) { a.SetAiDotLook(look); }));
  ctor.BindEventCallback("toggle_auto_renew_registration", DataEvent<>([&a]() { a.ToggleAutoRenewRegistration(); }));
  ctor.BindEventCallback("on_integrations_field_changed", DataEvent<>([&a]() { a.OnIntegrationsFieldChanged(); }));
  ctor.BindEventCallback("on_network_field_changed", DataEvent<>([&a]() { a.OnNetworkFieldChanged(); }));
  ctor.BindEventCallback("toggle_node_enabled", DataEvent<>([&a]() { a.ToggleNodeEnabled(); }));
  ctor.BindEventCallback("retest_reachability", DataEvent<>([&a]() { a.RetestReachability(); }));
  ctor.BindEventCallback("try_upnp_port", DataEvent<>([&a]() { a.TryUpnpPort(); }));
  ctor.BindEventCallback("show_reachability_help", DataEvent<>([&a]() { a.ShowReachabilityHelp(); }));
  ctor.BindEventCallback("dismiss_reachability_help", DataEvent<>([&a]() { a.DismissReachabilityHelp(); }));
  ctor.BindEventCallback("toggle_circuit_relay", DataEvent<>([&a]() { a.ToggleCircuitRelay(); }));
  ctor.BindEventCallback("toggle_media_relay", DataEvent<>([&a]() { a.ToggleMediaRelay(); }));
  ctor.BindEventCallback("toggle_dht", DataEvent<>([&a]() { a.ToggleDht(); }));
  ctor.BindEventCallback("toggle_prefer_contacts", DataEvent<>([&a]() { a.TogglePreferContacts(); }));
  ctor.BindEventCallback("toggle_trusted_relays", DataEvent<>([&a]() { a.ToggleTrustedRelays(); }));
  ctor.BindEventCallback("toggle_reachable_without_relay", DataEvent<>([&a]() { a.ToggleReachableWithoutRelay(); }));
  // Saved on blur only when the field differs from the nickname last loaded or saved.
  ctor.BindEventCallback("on_profile_nickname_commit", DataEvent<>([&a]() { a.OnProfileNicknameCommit(); }));
  ctor.BindEventCallback("edit_profile_nickname", DataEvent<>([&a]() { a.EditProfileNickname(); }));
  ctor.BindEventCallback("add_mcp_server", DataEvent<>([&a]() { a.OnAddMcpServer(); }));
  ctor.BindEventCallback("remove_mcp_server", DataEvent<int>([&a](const int index) { a.OnRemoveMcpServer(index); }));
}

void SettingsModel::DirtyAll(const bool include_profile_nickname) {
  auto& host = DataModelHost::Instance();
  const bool push_nick = include_profile_nickname && UiEditSession::Instance().ShouldPushToView(
                                                         kUiFieldProfileNickname, bindings_.profile_nickname);
  if (push_nick) {
    host.Dirty(kModel, "profile_nickname");
  }
  for (const char* key : {"sections",
                          "selected_id",
                          "selected_title",
                          "show_detail",
                          "security_page",
                          "security_page_title",
                          "choice_options",
                          "choice_foot",
                          "choice_help_topic",
                          "llm_preset",
                          "llm_preset_label",
                          "llm_base_url",
                          "llm_model",
                          "llm_api_key",
                          "llm_api_key_env",
                          "promoted_mcp_url",
                          "search_provider",
                          "mcp_servers",
                          "relay_base_url",
                          "directory_base_url",
                          "registration_base_url",
                          "service_account_locker",
                          "service_client_compat",
                          "service_llm_gateway",
                          "service_llm_token",
                          "service_crash_intake",
                          "service_mesh_nodes",
                          "service_promoted_mcp",
                          "backend_services_missing",
                          "node_enabled",
                          "show_node_toggle",
                          "amp_listen_multiaddr",
                          "mesh_status_message",
                          "reachability_status_label",
                          "reachability_summary",
                          "reachability_help_kind",
                          "show_connection_card",
                          "show_reachability_help",
                          "circuit_relay_enabled",
                          "show_circuit_relay_toggle",
                          "media_relay_enabled",
                          "show_media_relay_toggle",
                          "dht_enabled",
                          "show_dht_toggle",
                          "prefer_contacts_for_routing",
                          "backend_label",
                          "backend_restart_pending",
                          "backend_is_custom",
                          "relay_id_missing",
                          "registration_required",
                          "direct_connections_label",
                          "trusted_relays_only",
                          "reachable_without_relay",
                          "show_prefer_contacts_toggle",
                          "profile_peer_id",
                          "profile_account_id",
                          "profile_account_id_display",
                          "profile_registered",
                          "profile_registration_status",
                          "profile_registration_expires",
                          "profile_register_label",
                          "profile_show_register",
                          "profile_register_primary",
                          "profile_show_rotate",
                          "profile_icon_src",
                          "profile_has_icon",
                          "profile_icon_uploading",
                          "profile_show_clear_icon",
                          "profile_avatar_letter",
                          "profile_avatar_tone",
                          "auto_renew_registration",
                          "show_notifications",
                          "show_notification_preview",
                          "stay_connected",
                          "lan_discovery",
                          "call_banner_tip_available",
                          "tip_notifications_blocked",
                          "tip_silenced",
                          "tip_battery",
                          "tip_autostart",
                          "stay_help_plain",
                          "stay_help_build",
                          "stay_help_no_google",
                          "brief_llm_key_masked",
                          "appearance",
                          "appearance_label",
                          "language",
                          "language_label",
                          "reduce_transparency",
                          "call_diagnostics",
                          "home_show_dynamic",
                          "home_animated_logo",
                          "show_advanced_settings",
                          "ai_dot_shown",
                          "ai_dot_look",
                          "ai_look_options",
                          "ai_dot_size_label",
                          "advanced",
                          "show_tester_options",
                          "tester",
                          "close_action_label",
                          "close_action_available",
                          "can_quit",
                          "profile_label",
                          "config_dir",
                          "data_dir",
                          "profile_dir",
                          "attachment_download_policy",
                          "attachment_download_policy_label",
                          "attachment_auto_on_wifi",
                          "attachment_auto_on_cellular",
                          "attachment_auto_toggles_visible",
                          "pin_protection_status",
                          "pin_protection_is_default",
                          "pin_protection_not_setup",
                          "security_can_change_pin",
                          "security_can_export_link",
                          "security_has_recovery_phrase",
                          "unlock_grace_label",
                          "pin_calls_note_shown",
                          "security_grace_shown",
                          "security_biometric_shown",
                          "security_biometric_on",
                          "security_biometric_label",
                          "security_screen_protection_shown",
                          "security_screen_protection_on",
                          "security_screen_protection_hint",
                          "group_invite_policy",
                          "group_invite_policy_label",
                          "call_invite_policy_label",
                          "tool_permissions_summary",
                          "tool_permissions_has_saved",
                          "app_name",
                          "app_version",
                          "app_build",
                          "tester_build_number",
                          "support_visible",
                          "support_display_name",
                          "support_subtitle",
                          "status"}) {
    host.Dirty(kModel, key);
  }
}

void SettingsModel::Dirty(const char* key) {
  DataModelHost::Instance().Dirty(kModel, key);
}

void SettingsModel::Update() {
  if (context_) {
    context_->Update();
  }
}

bool SettingsModel::HasSectionMount(const bool sheet) const {
  return FindMount(context_, sheet) != nullptr;
}

void SettingsModel::MountSection(const bool sheet, const std::string& body) {
  if (ui::Element* mount = FindMount(context_, sheet)) {
    RmlMount::MountInner(mount, body);
  }
}

bool SettingsModel::SheetMountEmpty() const {
  if (!context_ || context_->GetNumDocuments() == 0) {
    return false;
  }
  ui::Element* mount = context_->GetDocument(0)->GetElementById(kSheetMount);
  return mount && mount->GetNumChildren() == 0;
}

void SettingsModel::ScrollLicenceToTop() {
  if (!context_) {
    return;
  }
  if (ui::ElementDocument* doc = context_->GetDocument(0)) {
    if (ui::Element* top = doc->GetElementById("licence-top")) {
      top->ScrollIntoView(true);
    }
  }
}

std::string SettingsModel::LinkQrSide(const bool compact) const {
  return LinkQrDisplayFor(compact, context_, kLinkQrDesktopSettingsReservedWidthDp).css;
}

} // namespace pp::dude::view
