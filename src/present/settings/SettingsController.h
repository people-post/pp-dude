#pragma once

#include "config/SessionStore.h"
#include "present/settings/SettingsCommands.h"
#include "present/settings/SettingsSectionHandler.h"
#include "present/settings/SettingsSections.h"
#include "present/settings/SettingsUiState.h"
#include "present/settings/VersionTapCounter.h"
#include "present/settings/SettingsCasLibrary.h"
#include "view/settings/SettingsChoicePage.h"
#include "view/settings/SettingsModel.h"
#include "present/settings/SettingsHost.h"
#include "present/settings/LegalTexts.h"
#include "present/settings/SettingsLicences.h"
#include "present/settings/SettingsProfileActions.h"
#include "present/settings/SettingsMyRelays.h"
#include "present/settings/SettingsOwnDevices.h"
#include "present/settings/SettingsSecurityActions.h"
#include "present/settings/StorageManagerController.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "platform/PlatformNotificationSettings.h"
#include "platform/PlatformShare.h"
#include "view/shell/ShellNavigationPorts.h"
#include "present/PinPromptPorts.h"
#include "present/UnlockEnsurePorts.h"
#include "common/Error.h"
#include "common/Module.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "present/types/Names.h"

namespace ui {
class Context;
class DataModelConstructor;
} // namespace ui

namespace pp::dude::present {

/**
 * Tester row: the Ask AI privacy card shows again on the next open (clears `ai_panel_intro_seen`). Saved at once.
 */
Roe<void> ClearAskAiIntroSeen(SessionStore& store);

/** Me → Notifications shows the "set Banner Style to Persistent" row only for a banner that goes away by itself. */
inline bool ShowCallBannerTip(BannerStyle style) {
  return style == BannerStyle::Temporary;
}

/** Which tips Me → Notifications shows on Android, and which sentence sits under "Stay connected". */
struct NotificationTips {
  bool notifications_blocked = false;
  bool silenced = false;
  bool battery = false;
  bool autostart = false;
  PushGap stay_help = PushGap::None;
};

/**
 * What the Android tips show. A row appears only for what the system said is wrong (a default NotificationHealth shows
 * nothing); the exception is auto-start, which cannot be read: it shows on the makers that have the switch, and only
 * while "Stay connected" is on. Battery follows the same switch. With notifications off, total silence adds nothing.
 */
inline NotificationTips ComputeNotificationTips(const NotificationHealth& health, bool stay_connected_on) {
  NotificationTips tips;
  tips.notifications_blocked = health.notifications_blocked;
  tips.silenced = health.silenced && !health.notifications_blocked;
  tips.battery = stay_connected_on && health.battery_restricted;
  tips.autostart = stay_connected_on && health.autostart_vendor;
  tips.stay_help = health.push_gap;
  return tips;
}

class SettingsController : public Module, public SettingsHost, private SettingsActions {
public:
  using SectionListRow = ::pp::dude::view::SettingsSectionRow;
  using McpServerRow = ::pp::dude::view::McpServerRow;
  /** A look's button in Me → AI assistant → Look (after the fixed "Auto"): its id, picture and name. */
  using AiLookOption = ::pp::dude::view::AiLookOption;
  /** The look buttons: the pickable looks in use, in their order (MascotPack.h: built-in and downloaded; no holiday
   * looks). */
  static std::vector<AiLookOption> AiLookOptions();
  /** The button lit for the stored pref: its own, or Auto when no button has that id (the pref is not changed). */
  static std::string AiLookShown(const std::string& pref, const std::vector<AiLookOption>& options);

  SettingsController();
  ~SettingsController() override;

  /** App fills ports (session, messaging views, register, UPnP, …). Not a process singleton. */
  void BindCommands(SettingsCommands commands);
  /**
   * A "?" beside a hard setting: a small alert with the setting's name and this app's own answer (SettingHelpAnswer),
   * OK and "Ask PP Support". Only that button asks PP 客服: on phones in the half-screen panel, on the desktop in its
   * chat. A topic without an answer asks PP 客服 at once.
   */
  void OnAskSettingHelp(const std::string& label_key) override;
  /**
   * A "?" that explains a setting from this app's own text: a small alert with `title_key`'s text as its title and
   * `text_key`'s as its body (both `settings.*` locale keys) and one OK. Local only: no AI, no support chat, no network.
   */
  void OnShowSettingNote(const std::string& title_key, const std::string& text_key) override;
  /** Shell layout / navigation. Clear via BindShellNavigation({}). */
  void BindShellNavigation(ShellNavigationPorts ports);
  /** Toast / dialog feedback. Clear via BindShellFeedback({}). */
  void BindShellFeedback(ShellFeedbackPorts ports);
  /** Developer builds only: Settings -> About -> Engine test. Clear via BindOpenUiPerfTest({}). */
  void BindOpenUiPerfTest(std::function<void()> open);
  /** Developer builds only: Settings -> About -> "Simulate: offline / online" drives the Chats header's status line. */
  void BindSimulateChatsLink(std::function<void(const std::string& state)> simulate);
  /** Phones: Me -> Appearance -> Home widgets opens the Edit Home sheet (ChatController). */
  void BindOpenHomeEdit(std::function<void()> open);
  /**
   * Me → Nodes (node-screens ND001): `refresh` reads the node relays again when the section opens; `open_add` opens Add
   * a node… with a node's text (a link or a claim code scanned or pasted elsewhere) in its field (OfferNodeRelayLink).
   */
  void BindNodes(std::function<void()> refresh, std::function<void(const std::string& text)> open_add);
  /** The count beside section `id`'s row on Me (0: none). */
  void SetSectionBadge(const std::string& id, int count);
  void BindUnlockEnsure(UnlockEnsurePorts ports);
  /** B2: settings asks for the PIN on the PIN gate (Application fills from PinGateController). */
  void BindPinPrompt(PinPromptPorts ports);
  SettingsCommands& Commands();
  const SettingsCommands& Commands() const;
  /**
   * The settings model in `context`. `bind_more`: models others own whose views live in it too (the node screens',
   * UI's NodeModels), bound with its own parts.
   */
  bool RegisterModel(ui::Context* context, std::function<void(ui::DataModelConstructor&)> bind_more = {});
  /**
   * Me shown. `keep_place`: on phones the tab kept its stack (projects/nav-stacks NV002), so the section and page open
   * when it was left show again; otherwise it starts at the Settings home. Values are read again either way.
   */
  void OnNavTabActivated(bool keep_place = false);
  /** Persist nickname / dirty sections when leaving Me (tab or sheet). */
  void OnMeSurfaceClosed();
  /**
   * A call screen (a ring, an answer, a call, a failed page, or the phone's own call screen) has just come up. The
   * recovery phrase, masked or revealed, does not stay behind it: words and private copy go, the page closes, and seeing
   * it again takes the PIN. A reveal still being checked is void.
   */
  void OnCallUiShown();
  /** The app came back to the foreground: with the same-Wi-Fi switch on, the system's permission is checked once (silently). */
  void OnForegrounded();
  /** The open section's view goes back to the list (its page went, or the section closes another way). */
  void ApplyBackToListUi();
  /** A pushed page went (ShellHost::SetOnTransientPopped): a section, its page or a Storage step puts the view back. */
  void OnShellPagePopped(const std::string& key, int page_id);
  /** Re-reads the "Blocked" row's count (the blocked list closed, or a person was blocked or unblocked). */
  void RefreshBlockedCount();
  /**
   * The stack bar's title for a settings page (ShellHost::SetEntryTitles, projects/nav-stacks NV004): the section's,
   * the page's over it, a Storage step's; "" for a view that is not Settings'.
   */
  std::string PageTitle(const std::string& key) const;
  /** The pushed pages' views: an open section, and the page a row in it pushes (one at a time). */
  static constexpr const char* kSectionPageKey = "settings_section";
  static constexpr const char* kSettingsPageKey = "settings_page";
  /** The open section's mount was emptied by a shell remount (a page pushed over it and popped). */
  bool SectionMountEmpty() const;
  /**
   * Account & security (or one of its pages) is on screen: the phone's open section, or the wide right pane on the Me
   * tab showing it - not a chat that replaced the pane. Feeds the secret-page protection (Application: SetSecretPage).
   */
  bool ShowsSecuritySection() const;
  /** Me → Account & security shows the recovery phrase now (it can be read, not only typed). */
  bool ShowsRecoveryPhrase() const { return ShowsSecuritySection() && security_actions_.RecoveryPhraseShown(); }
  void OnShellLayoutSynced();
  void Tick();
  /**
   * How long until Tick has timed work (the picked choice page going back), for the loop's idle wake; empty = none.
   * Tick runs on the Me tab only, so the app asks this there only.
   */
  std::optional<int64_t> MsUntilTick() const;
  /** The looks in use changed since the look buttons were made (a pack applied or dropped): made again, true. */
  bool RefreshAiLooksIfChanged();
  /** The look buttons and the lit one now (tests). */
  const std::vector<AiLookOption>& AiLookOptionsShown() const { return screen().ai_look_options; }
  std::string AiLookLit() const { return screen().ai_dot_look.c_str(); }
  /** Rebuild localized section titles / bindings after UI language changes. */
  void RefreshLocalizedChrome();
  /** The vault has opened: the profile (name, picture) is readable now. The Chats bar and the AI drawer read it from
   *  this model, which was filled while it was still locked. */
  void OnProfileUnlocked();
  /** Our own photo changed (fetched from another device of the account): the Me page and the Chats bar redraw it. */
  void OnOwnIconChanged();
  /** The unlock gate found face / fingerprint unlock gone (its pieces deleted): Security's switch reads off. */
  void OnBiometricLost();
  /** Refresh PP Support Me-row from client-compat discovery (via SettingsCommands). */
  void SyncSupportDiscovery();
  /** Deep-link: select Me (if needed) and open the Network section. */
  void OpenNetworkSettings();
  /** Me → `section_id` from elsewhere in the app (Home's Security widget opens "security"). */
  void OpenSection(const std::string& section_id);
  /**
   * Text scanned or pasted elsewhere (the Scan beside Me, My relays' field), offered here first (node-screens ND002): a
   * node's link or a new node's claim code opens Me → Nodes → Add a node… with it in the field, for the person to add.
   * False for any other text, or when the node screens are not bound.
   */
  bool OfferNodeRelayLink(const std::string& text);
  /**
   * Me → Storage → Reset my profile from elsewhere (the Chats page's "this device is no longer on your account"
   * notice): the same confirm, then the same reset.
   */
  void StartResetProfile() { security_actions_.ResetProfile(); }
  /**
   * The chats list's "reconnect" row or alert (B216): register again, as Me → Profile's button does, without its
   * "renewed" line ("Reconnected" comes when a poll gets through). `done(registered)` when it ends
   * (SettingsProfileActions::Register).
   */
  void ReconnectAccount(std::function<void(bool ok)> done = {});
  /** A registration waits for the automatic renewal in flight (ChatController::RunWhenRegistrationIdle). */
  void BindRunWhenRegistrationIdle(std::function<void(SettingsProfileActions::RegistrationSlotRun)> run);
  /** Messaging was torn down (profile reset): the update button and the callers waiting for a registration let go. */
  void OnMessagingTornDown();
  /**
   * Reset my profile succeeded: nothing of the old account stays on the Me card (name, ids, picture, registration) —
   * the fields go back to a fresh install's, before the first-run page shows over them.
   */
  void OnProfileReset();
  /** The Me card's "QR code" button opens the full-page My QR code. */
  void BindShowMyQr(std::function<void()> show);
  /** The rows "Service" offers now (prod, custom, and staging / dev only with that address in the build and the tester options on); `OnChooseBackend` shows exactly these. */
  std::vector<SettingsChoicePage::Option> BackendChoiceOptions() const;
  /** Test seam: what the Service chooser does for a picked row id (a public forwarder; tests must not widen access with `#define private public`, which breaks the MSVC link). */
  void ChooseBackendForTest(const std::string& id) { ApplyBackendChoice(id); }
  /** Test seam: replaces the platform's quit (`can_quit` false = the platform has none: a "reopen the app" note instead). */
  /** Test seam: the clock the choice page's beat runs on (milliseconds; default SDL_GetTicks). */
  void SetClockForTest(std::function<uint64_t()> now_ms) { clock_for_test_ = std::move(now_ms); }
  void SetQuitForTest(bool can_quit, std::function<void()> quit) {
    quit_override_ = QuitOverride{can_quit, std::move(quit)};
  }
  /** Test seam: the security actions (the recovery phrase's bound words and private copy). */
  SettingsSecurityActions& SecurityActionsForTest() { return security_actions_; }
  /** Test seam: the phone's Preset chooser, by preset id (as `ShowChoice` would call it). */
  void ChooseLlmPresetForTest(const std::string& id) { ApplyLlmPresetChoice(id); }
  /** Test seam: how many times the preset was applied (each pick must apply once). */
  size_t LlmPresetAppliesForTest() const { return llm_preset_applies_; }
  /** Refresh reachability Connection card via SettingsCommands ports. */
  void SyncReachability();
  /** Persist skip/ack for the Me → Network reachability nudge (condition-keyed). */
  void AckReachabilityNudge(const std::string& status_key);

private:
  // Data-model events with more to them than one call.
  void OnLlmPresetChanged(const std::string& value) override;
  /** The phone's "Preset" row: the chooser page lists the same four presets as the desktop `<select>`. */
  void OnChooseLlmPreset(MenuAnchor at) override;
  /** What a pick in either control does once the bound `llm_preset` holds the new value (defaults, save). */
  void ApplyLlmPreset();
  /** The preset the phone chooser applied last: change events echoing it from the hidden <select> are ignored. */
  std::string llm_preset_chosen_;
  size_t llm_preset_applies_ = 0;
  void ToggleNodeEnabled() override;
  void RetestReachability() override;
  void TryUpnpPort() override;
  void ShowReachabilityHelp() override;
  void DismissReachabilityHelp() override;
  void ToggleCircuitRelay() override;
  void ToggleMediaRelay() override;
  void ToggleDht() override;
  void TogglePreferContacts() override;
  void ToggleReachableWithoutRelay() override;
  void ToggleTrustedRelays() override;
  void ToggleShowNotifications() override;
  void ToggleShowNotificationPreview() override;
  void ToggleStayConnected() override;
  void ToggleLanDiscovery() override;
  /**
   * Asks the system whether the same-Wi-Fi switch can work (Local Network permission). Denied: the switch goes back to
   * off, saved, and `explain` shows the dialog that leads to the system Settings. Unknown and Granted change nothing.
   */
  void CheckLocalNetworkAccess(bool explain);
  void ExplainLocalNetworkOff();
  /** Reads PP's notification banner style again (Me → Notifications entered, app back in the foreground). */
  void RefreshBannerTip();
  /** Reads the phone's notification settings again (Android); the page opened, the app back in the foreground. */
  void RefreshNotificationTips();
  /** Shows the tips for `last_health_` (the "Stay connected" switch changes two of them without a new read). */
  void ApplyNotificationTips();
  /** Me → Appearance → Transparency: flips the reduce_transparency pref (the switch shows it inverted). */
  void ToggleTransparency() override;
  void ToggleCallDiagnostics() override;
  void ToggleHomeShowDynamic() override;
  void ToggleShowAdvancedSettings() override;
  void ToggleShowTesterOptions();
  void OnChooseCloseAction(MenuAnchor at) override;
  void ApplyCloseActionChoice(const std::string& action);
  void OnTapVersion() override;
  /** Me → AI assistant: the AI dot's switch, look (`a`–`d`) and size (`s` / `m` / `l`), saved to the profile prefs at once. */
  void ToggleHomeAnimatedLogo() override;
  void ShowAskAiIntroAgain() override;
  void ToggleAiDot() override;
  void SetAiDotLook(const std::string& look) override;
  /** "Assistant size": the pushed choice page (phones) with small / medium / large. */
  void OnChooseAiDotSize(MenuAnchor at) override;
  void SaveAiDot(bool shown, const std::string& look, const std::string& size);
  void ToggleAutoRenewRegistration() override;

  void InitSections();
  SettingsSectionHandler* FindHandler(const std::string& section_id);
  const SettingsSectionHandler* FindHandler(const std::string& section_id) const;
  void PullBindingsToUiState();
  void PushUiStateToBindings();
  void ReloadFromDisk();
  void SyncBindingsFromSession();
  void ApplyReachability();
  void ApplySupportDiscovery();
  // SettingsHost
  SessionStore& Store() override;
  void ShowStatus(const std::string& status) override;
  void Resync(bool include_profile_nickname) override;
  SettingsUiState& UiState() override;
  void PullFromView() override;
  void PushToView(bool include_profile_nickname) override;
  void SaveProfileNickname() override;
  void RequestSyncLayout(const char* reason) override;
  Roe<void> ForgetToolPermissions() override;
  void OpenChangePin() override;
  std::string LinkQrSide() const override;
  bool RecoveryOnOwnPage() const override { return true; }
  void OpenRecoveryPage() override;
  void CloseRecoveryPage() override;
  void FinishPaneResync();
  /** Mount selected section RML into #settings-section-mount (one section at a time). */
  void MountSelectedSettingsSection();
  void OnSelectSection(const std::string& section_id) override;
  void OnBackToList() override;
  /**
   * Pushes the settings page over the section (settings_page.rml): "pin" on Security (the rows that start the PIN
   * gate's steps, B2), "transfer" on Devices, the Advanced pages.
   */
  void OpenSecurityPage(const std::string& page) override;
  /**
   * The page that shows (or would show) the recovery phrase is going off screen: the words go with their page, or a
   * reveal still on the PIN gate is void. A call screen, a tab switch, the wide pane replaced.
   */
  void CloseRecoveryPhraseOrVoidReveal();
  /** From another tab: Me shows at its first page, a section about to open over it (ShellHost::SelectNavTabToOpen). */
  void SelectMeToOpen();
  void OnCloseSecurityPage() override;
  /**
   * Help → Open-source licences: row `index` opens that component's text on a document page of its own (open_document),
   * titled with its name; its back and swipe are the stack's.
   */
  void OpenLicence(int index) override;
  void OpenLegalText(const std::string& name) override;
  /** Drops the open security page (state only; its pushed page is the caller's). */
  void ApplyCloseSecurityPage();
  /** Closes the security page and its pushed page with no notice back here (the detail is going away). */
  void ResetSecurityPage();
  /** Pushes the settings page (settings_page.rml) unless it is already on a stack. */
  void PushSettingsPage();
  /** Pushed page `page_id` is still on a tab's stack. */
  bool ShellPageOpen(int page_id) const;
  /** Closes pushed page `page_id` (and the pages over it) and forgets it first: its notice is not taken for a back. */
  void CloseShellPage(int& page_id);
  void OnResetSection(const std::string& section_id) override;
  void PerformResetSection(const std::string& section_id);
  /** `show_toast=false` for switches: the knob moving is the feedback (Kenneth 2026-10-14). */
  void MarkSectionDirty(const std::string& section_id, bool show_toast = true);
  void OnNetworkFieldChanged() override;
  void FlushPending();
  void FlushAllDirty();
  bool FlushSection(const std::string& section_id, bool show_toast = true);
  /** Blur / leave-Me: flush nickname only when it differs from last loaded/saved. */
  void CommitProfileNickname(bool show_toast = false);
  /** Phone profile page: the nickname row opens the rename dialog (`show_prompt`); nothing without that port. */
  void EditProfileNickname() override;
  /** The dialog's OK: saves through FlushSection; the page shows the new name only once it was saved. */
  void ApplyProfileNicknameFromDialog(const std::string& value);
  void MaybeShowSaveToast(const std::string& section_id);
  void ReportFailure(const Error& err) override;
  void ReportFailure(const std::string& technical_message);
  /** The choice page's clock: SDL_GetTicks, or the test's. */
  uint64_t NowMs() const;
  /** Sends a settings "?" question to PP 客服: the half-screen panel on phones, the support chat on the desktop. */
  void AskSupportAbout(const std::string& question);
  void DirtyAll(bool include_profile_nickname = true);
  void OnOpenSupportChat() override;
  void OnAddMcpServer() override;
  void OnRemoveMcpServer(int index) override;
  /**
   * A row that picks one value: on a phone the choice page (SettingsChoicePage, pushed like Security's pages), on the
   * desktop the float menu under the row as before. `apply` is the same path for both.
   */
  void ShowChoice(MenuAnchor at, const std::string& kind, const std::string& title, const std::string& foot,
                  const std::string& help_topic, std::vector<SettingsChoicePage::Option> options,
                  std::function<void(const std::string&)> apply);
  void OnPickChoice(const std::string& id) override;
  void OnChooseTheme(MenuAnchor at) override;
  void ApplyThemeChoice(const std::string& appearance_pref);
  void OnChooseLanguage(MenuAnchor at) override;
  void ApplyLanguageChoice(const std::string& language_pref);
  void OnChooseGroupInvitePolicy(MenuAnchor at) override;
  void OnChooseBackend(MenuAnchor at) override;
  void OnChooseDirectConnections(MenuAnchor at) override;
  void OnChooseCallInvitePolicy(MenuAnchor at) override;
  void ApplyCallInvitePolicyChoice(const std::string& policy);
  /** Me → Security → "Ask for PIN again after": every time / 5 / 15 / 60 minutes (#21). */
  void OnChooseUnlockGrace(MenuAnchor at) override;
  void ApplyUnlockGraceChoice(const std::string& minutes_id);
  void ApplyBackendChoice(const std::string& env);
  /** Persists `env` as the saved service (Me → Network). */
  void SaveBackendChoice(const std::string& env);
  void ApplyLlmPresetChoice(const std::string& preset);
  void ApplyDirectConnectionsChoice(const std::string& audience);
  void ApplyGroupInvitePolicyChoice(const std::string& policy);
  void ApplyAttachmentDownloadPolicyChoice(const std::string& policy) override;
  void ToggleAttachmentAutoNetwork(bool cellular) override;
  // SettingsActions with nothing more to them than one call.
  void OpenBlockedPeople() override;
  void OnLlmFieldChanged() override;
  void OnIntegrationsFieldChanged() override;
  void OnProfileNicknameCommit() override;
  void OpenNotificationSettingsPage() override;
  void OpenNotificationFixPage(const std::string& fix) override;
  void OpenUiPerfTest() override;
  void SimulateChatsLink(const std::string& state) override;
  void OpenHomeEdit() override;
  void QuitIfAllowed() override;

  ShellChromeSnapshot ChromeSnapshot() const;

  std::vector<std::unique_ptr<SettingsSectionHandler>> section_handlers_;
  std::unordered_map<std::string, SettingsSectionHandler*> section_handlers_by_id_;
  /** Five quick taps on Help's version row toggle the advanced flag. */
  VersionTapCounter version_taps_;
  /** When a pick's choice page goes back (NowMs; 0 = none): Tick does it then. A choice page opening clears it. */
  uint64_t choice_pop_at_ms_ = 0;
  std::function<uint64_t()> clock_for_test_;
  /** Me → AI assistant (phones): the AI dot's stored look pref, saved back as it is with the switch and the size. */
  std::string ai_dot_look_pref_ = "auto";
  uint64_t ai_look_generation_ = UINT64_MAX; ///< ActiveMascotPackGeneration when the look buttons were made (none yet)
  std::string ai_dot_size_ = "m";
  SettingsUiState ui_state_;
  /** Me's screen as the settings model shows it (the parts below bind theirs into the same model). */
  SettingsModel model_{*this};
  SettingsBindings& bindings() { return model_.bindings(); }
  const SettingsBindings& bindings() const { return model_.bindings(); }
  SettingsScreen& screen() { return model_.screen(); }
  const SettingsScreen& screen() const { return model_.screen(); }
  /** Pane hydrate gate; also mirrored into UiEditSession remount depth. */
  bool suppress_auto_save_ = false;
  std::unordered_set<std::string> dirty_sections_;
  /** Dirty sections whose next flush must not toast (switch toggles). */
  std::unordered_set<std::string> quiet_sections_;
  uint64_t debounce_deadline_ms_ = 0;
  /** Bumped by every probe and by turning the switch off: a late answer of an older one does nothing. */
  uint64_t lan_probe_generation_ = 0;
  /** The app-foreground listener (AppLifecycle) that re-reads the banner style. */
  uint64_t foreground_listener_ = 0;
  NotificationHealth last_health_;
  /** Cleared when this controller goes: a banner-style answer or a chooser's pop still in flight then does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::optional<std::string> last_toast_section_;
  uint64_t last_toast_at_ms_ = 0;
  SettingsCommands commands_;
  ShellNavigationPorts shell_navigation_;
  /** The pushed pages: the open section's and the page over it (-1 none). */
  int section_page_id_ = -1;
  int settings_page_id_ = -1;
  ShellFeedbackPorts shell_feedback_;
  struct QuitOverride {
    bool can_quit = true;
    std::function<void()> quit;
  };
  std::optional<QuitOverride> quit_override_;
  /** Mobile has no sanctioned programmatic quit: a confirmed environment switch asks the user to reopen the app. */
  bool CanQuit() const;
  void QuitApp();
  /** The restart banner while a backend switch awaits a restart (BackendSwitchPending); dismissed once it does not. */
  void ShowRestartBanner(bool pending);
  bool restart_banner_shown_ = false;
  std::function<void()> open_ui_perf_test_;
  std::function<void(const std::string& state)> simulate_chats_link_; // "online" / "connecting" / "offline"
  std::function<void()> open_home_edit_;
  std::function<void()> refresh_nodes_;
  std::function<void(const std::string& text)> open_node_add_;
  /** Each row's badge by section id, kept across InitSections. */
  std::map<std::string, int> section_badges_;
  UnlockEnsurePorts unlock_ensure_;
  PinPromptPorts pin_prompt_;
  SettingsCasLibrary cas_library_{commands_, shell_feedback_, unlock_ensure_,
                                  [this](const Error& err) { ReportFailure(err); }};
  SettingsSecurityActions security_actions_{*this, commands_, shell_feedback_, unlock_ensure_, pin_prompt_};
  SettingsOwnDevices own_devices_{commands_, shell_feedback_, [this](const Error& err) { ReportFailure(err); }};
  SettingsMyRelays my_relays_{commands_, shell_feedback_, [this](const Error& err) { ReportFailure(err); },
                              [this](const std::string& text) { return OfferNodeRelayLink(text); }};
  SettingsLicences licences_;
  LegalTexts legal_texts_;
  SettingsProfileActions profile_actions_{*this, commands_, unlock_ensure_};
  StorageManagerController storage_manager_{commands_, shell_navigation_, shell_feedback_, [this]() {
                                              const ShellChromeSnapshot chrome = ChromeSnapshot();
                                              return screen().selected_id == "storage" && chrome.nav_tab == NavTab::Me;
                                            }};
};

/**
 * What a "?" beside a setting asks PP 客服: "What does “<label>” do?" in the UI language. `label_key` is the
 * setting's own label key (a "settings." key); anything else asks nothing ("").
 */
std::string SettingHelpQuestion(const std::string& label_key);

/**
 * This app's own answer to a settings "?" in the UI language: a few sentences, shown on the device (no AI, no network).
 * `label_key` is the key the "?" passes; "" for a topic without an answer.
 */
std::string SettingHelpAnswer(const std::string& label_key);

/** The label keys whose "?" has a local answer (SettingHelpAnswer), for tests and docs. */
std::vector<std::string> SettingHelpTopics();

} // namespace pp::dude::present
