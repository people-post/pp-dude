#pragma once

#include "core/base/Secret.h"

#include "ai/hub/AgentSessions.h"
#include "present/AccountSyncState.h"
#include "present/ChatsReceivingWatch.h"
#include "present/ChatStoreRecovery.h"
#include "app/ChatShellBridge.h"
#include "app/ContactsShellBridge.h"
#include "app/PeoplePickerShellBridge.h"
#include "app/Bootstrap.h"
#include "app/ConfigApplyBridge.h"
#include "config/SessionStore.h"
#include "core/net/ClientCompat.h"
#include "common/Error.h"
#include "common/Module.h"
#include "messaging/hub/ConversationsHub.h"
#include "product/ProductStack.h"
#include "core/runtime/AppLifecycle.h"
#include "platform/ui/TrayIcon.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include "common/PbrCompat.h"

class FontEngineInterfaceHarfBuzz;

namespace pp::dude::present {
class ChatController;
} // namespace pp::dude::present

namespace pp::dude::view {
class ShellHost;
} // namespace pp::dude::view

namespace pp::dude::present {
class UiPerfTestController;
} // namespace pp::dude::present

namespace pp::dude::present {
class CallController;
} // namespace pp::dude::present

namespace pp::dude::present {
class ContactsController;
} // namespace pp::dude::present

namespace pp::dude::present {
class PeoplePickerController;
class DocumentPages;
} // namespace pp::dude::present

namespace pp::dude::present {
class ClientCompatController;
} // namespace pp::dude::present

namespace pp::dude::present {
class PinGateController;
} // namespace pp::dude::present

namespace pp::dude::view {
class EmojiPicker;
struct NodeModels;
} // namespace pp::dude::view

namespace pp::dude::present {
class SettingsController;
class NodesController;
} // namespace pp::dude::present

namespace pp::dude::present {
class AccountGate;
} // namespace pp::dude::present

namespace pp::dude::present {
class DefaultPinMarker;
} // namespace pp::dude::present

namespace pp::dude::present {
class OnboardingController;
} // namespace pp::dude::present

namespace pp::dude::present {
class AvatarCropController;
class PictureViewerController;
} // namespace pp::dude::present

namespace pp::dude::present {
class QrScanController;
} // namespace pp::dude::present

namespace pp::dude::present {
struct SettingsToolPorts;
} // namespace pp::dude::present

namespace pp::dude::view {
class BadgeAggregator;
class FlowCoordinator;
class InputCoordinator;
class QrFullController;
} // namespace pp::dude::view

namespace pp::dude::storage {
class OperatorKeyStore;
} // namespace pp::dude::storage

namespace pp::dude::config {
class ConfigSecretsStore;
} // namespace pp::dude::config

namespace pp::calls {
class CallUiBackend;
} // namespace pp::calls

namespace pp::messaging {
class ConversationsFacade;
} // namespace pp::messaging

namespace ui {
class Context;
}

namespace pbr {

class MascotPackController;
class BackgroundRefreshTasks;
class RelayChangeWatchers;

class Application : public Module {
public:
  Application();
  ~Application();

  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;

  bool Initialize(const char* window_title);
  void Run();
  void Shutdown();

  ConversationsHub& Conversations();
  /** The profile session (Bootstrap opens the profile on it). */
  ProductStack& Product() { return *product_; }
  /** App-owned profile vault / DEK service (Bootstrap initializes it). */
  ProfileSecretsEngine& Secrets();
  SessionStore& Store() { return store_; }
  const SessionStore& Store() const { return store_; }

  /** Tear down messaging hub + profile secrets when initialized. */
  void ShutdownMessaging();
  /** Wipe active profile data dir and reinitialize secrets + hub (app-owned lifecycle). */
  Roe<void> ResetActiveProfile();
  /** The desktop title strip: `PP · <nickname>` while an account with a name is open, `PP` otherwise. */
  void RefreshWindowTitle();
  /**
   * Wipe the active profile's chat data ({profile}/threads/: chats, outbox, peer sessions) and
   * reinitialize the hub; the account, keys, contacts and settings stay, and the vault stays open.
   */
  Roe<void> ResetChatData();
  /** A chat store that did not open after unlock (D105): the start-up recovery, its Reset chats… action. */
  void OfferChatStoreRecovery(const ChatStoreRecoveryPrompt& prompt);

  static std::string AssetsPath(const std::string& relative);

private:
  bool InitializeUiHost(const char* window_title, int window_width, int window_height, const BootstrapResult& bootstrap,
                        ui::Context*& context);
  SettingsToolPorts WireSettings(ui::Context* context);
  void WireShellPresenters(const SettingsToolPorts& settings_tool_ports);
  /** The first sync after "I already have an account" (AccountSyncState). All on the UI thread. */
  void PersistAccountSyncPending(bool pending);
  void ApplyAccountSyncView();
  void ArmAccountSyncTimeout();
  void OnAccountSyncResult(AccountSyncResult result);
  /** The Chats list's status line says "Receiving messages…" while chats_receiving_ is on (UI thread). */
  void SyncChatsReceiving();
  /** iOS: the system's background refresh tasks (BackgroundRefresh) to bg_refresh_; nothing where unavailable. */
  void WireBackgroundRefresh();
  /** One info line per new call-alert tap: when it was recorded against the first presented frame. Any thread. */
  void LogCallTapTiming();
  /**
   * A notification tap was recorded (UI thread). A message tap that brought the app up arms the shell's tap cover
   * (NotificationTapCover::ShouldArm), so the page left behind never shows before the tapped chat; a call tap drops
   * it (its ring shows). Only while that tap (`tap_seq`, PendingNotificationTap::TapSeq) is still waiting: one already
   * routed or taken, or superseded, arms nothing. `app_was_shown`: the screen was up and drawn when tapped, read on the tapping thread.
   */
  void OnNotificationTapRecorded(uint64_t tap_seq, bool app_was_shown);
  void WireCalls();
  void WireUnlockPinAndFlow();
  void WireAgentAndConfig();
  bool MountPresenters(ui::Context* context);
  void WireHubLifecycle(ui::Context* context, const BootstrapResult& bootstrap);
  /** The title-bar close choice (stored in machine.json) and, on Windows / Linux, the tray icon. */
  void WireCloseChoice();
  /** The hub's event callbacks; its Shutdown clears them, so a reset sets them again. */
  void WireHubCallbacks();
  /** UI demo app: write the fixed sample data once, then refresh lists and badges. */
  void SeedAndRefreshUiDemo();
  /**
   * Stop messaging behind the teardown quiesce, as quit does, but the process lives on. With
   * `with_secrets`, the profile secrets stop too (a profile reset re-creates them).
   */
  Roe<void> StopMessagingForReset(bool with_secrets);

  // --- PIN grace window (#21 phase 1, DEV/PLAN-pin-grace.md) ---
  /** The window the user chose, in minutes (0 = off). */
  int GraceMinutes() const;
  /** Gives secrets_ its grace entry for the current profile (after every secrets_->Initialize). */
  void AttachGrace();
  /**
   * The window's end moves to now + GraceMinutes(): only while the vault is open and only from the foreground's
   * paths (entering / leaving it, its timer, quit) — a push wake or a background sync never extends it.
   */
  void TouchGrace();
  /** While in the foreground (the app may be killed without a background event): every half window, 1–5 minutes. */
  void StartGraceTimer();
  void StopGraceTimer();
  /** The PIN switched between the app default and a custom one (settings change, first "Just continue"). */
  void OnPinModeChanged(bool is_default);
  /**
   * DEV/DESIGN-register-later.md: the mesh and the relay inbox polls run only for a registered identity (held while
   * it is not; released when an account is made, restored or linked). Any thread.
   */
  void ApplyAccountNetworkGates(bool registered);
  /**
   * Messaging is ready (whichever path made it so): the identity is read, the network gates follow it and the pages'
   * account state is decided. Idempotent; UI thread.
   */
  void RefreshAccountState();
  /**
   * The one step after any successful registration (the name page, Me → Profile, the AI's register_user): setup is
   * marked done, the mesh and the inbox start, the push devices bind, the account state is read. UI thread.
   */
  void AfterRegistration();
  /** After an in-app profile reset: the carried anonymous AI key goes into the new unregistered identity, or is dropped. */
  void StoreCarriedGuestKey();
  /** The account card's ports (AccountGate, DEV/DESIGN-register-later.md § 2). */
  void WireAccountGate(ConversationsFacade& facade);
  /** Both pieces deleted, the timer stopped (the engine's ForgetGrace cannot stop the app's timer). */
  void ForgetGrace();
  /** Gives secrets_ its face / fingerprint unlock entry (at-rest A014), beside AttachGrace. */
  void AttachBiometric();
  /** "face" / "touch" / "fingerprint" when this device can unlock with it here; "" otherwise. */
  std::string BiometricKind() const;

  bool initialized_ = false;
  /**
   * Shutdown has run (main's call, or the destructor's when main never got there): a second call does nothing. After
   * a quit whose quiesce timed out the stack is leaked on purpose, because work still running may touch it; the
   * destructor's call must not then shut the leaked hub or the profile's secrets down under that work.
   */
  bool shutdown_run_ = false;
  uint64_t grace_timer_ = 0;
  AppLifecycle::ListenerId grace_foreground_listener_ = 0;
  AppLifecycle::ListenerId grace_background_listener_ = 0;
  /** Phone foreground / desktop restore or focus regained: the open chat is read, the icon number re-sent. */
  AppLifecycle::ListenerId attentive_listener_ = 0;
  /** iOS: a push arrived and may have set the icon number itself. */
  AppLifecycle::ListenerId remote_notification_listener_ = 0;
  /** When the Chats list says "Receiving messages…" (UI thread), and what feeds it: the phone's background edges
   * (PlatformLifecycleEvents ids) and stored messages (an InboxArrivals id). */
  ChatsReceivingWatch chats_receiving_;
  uint64_t receiving_background_listener_ = 0;
  uint64_t receiving_foreground_listener_ = 0;
  uint64_t receiving_active_listener_ = 0;
  uint64_t receiving_arrivals_listener_ = 0;
  /** iOS: the system's background refresh tasks (null where unavailable), and the background edge that asks for the
   * next one (a PlatformLifecycleEvents id). */
  std::shared_ptr<BackgroundRefreshTasks> bg_refresh_;
  uint64_t bg_refresh_background_listener_ = 0;
  SessionStore store_;
  /** The chat-store recovery is on screen (OfferChatStoreRecovery): not asked twice at once. */
  bool chat_store_recovery_up_ = false;
  std::unique_ptr<ProfileSecretsEngine> secrets_;
  /** Typed API keys under the profile DEK (PB-034); registered with secrets_, serves store_. */
  std::unique_ptr<ConfigSecretsStore> config_secrets_;
  /** The account's relay operator key under the profile DEK (own-node-screens ON008); registered with secrets_. */
  std::unique_ptr<OperatorKeyStore> operator_keys_;
  /** The hub with calls and broadcast riding it (feature-level composition). */
  std::unique_ptr<ProductStack> product_;
  /** product_'s hub (non-owning; null once the stack is gone). */
  ConversationsHub* messaging_ = nullptr;
  std::unique_ptr<ConversationsFacade> messaging_facade_;
  /** The parts of messaging the pages call (the stack's, for its life), handed out with the facade (one bundle). */
  pp::dude::product::MessagingParts messaging_parts_;
  std::unique_ptr<ConfigApplyBridge> config_apply_;
  std::unique_ptr<ClientCompatController> client_compat_;
  /** Downloaded looks for the mascot (docs/contracts/MASCOT_PACKS.md). */
  std::unique_ptr<MascotPackController> mascot_packs_;
  std::optional<ClientCompatSupport> support_discovery_;
  std::unique_ptr<BadgeAggregator> badges_;
  std::unique_ptr<InputCoordinator> input_;
  std::unique_ptr<FlowCoordinator> flow_;
  std::unique_ptr<ShellHost> shell_;
  std::unique_ptr<ChatController> chat_;
  std::atomic<bool> peer_icons_refresh_posted_{false}; // a peer-icon refresh is queued on the UI thread
  std::atomic<bool> contacts_sync_posted_{false};      // a contact-list rebuild is queued on the UI thread
  AccountSyncState account_sync_{[this](const bool pending) { PersistAccountSyncPending(pending); }};
  int account_sync_retries_ = 0;
  /** Milliseconds from StartupEpoch to the first presented frame; -1 until it is up. */
  std::atomic<int64_t> first_present_ms_{-1};
  std::atomic<uint64_t> logged_call_tap_seq_{0};
  /** PP_DEBUG_CALL_TAP: -1 off; 0 record a call tap before the first frame; N record it N ms after it. */
  int64_t debug_call_tap_delay_ms_ = -1;
  std::unique_ptr<CallController> call_;
  std::unique_ptr<CallUiBackend> call_ui_;
  std::unique_ptr<SettingsController> settings_;
  /** The engine's one relay-change callback, fanned out to My relays and the node screens. */
  std::shared_ptr<RelayChangeWatchers> relay_watchers_;
  /** The owner's claim of a new node (NodeClaimFlow): the link it added. Set with the settings commands. */
  std::function<Roe<std::string>(const std::string& text)> node_claim_;
  /** Me → Nodes and the node pages (projects/node-screens); made with the shell's presenters. */
  std::unique_ptr<NodesController> nodes_;
  /** Their models (view/nodes), made once and bound into the settings model; their actions go to nodes_. */
  std::unique_ptr<pp::dude::view::NodeModels> node_models_;
  std::unique_ptr<ContactsController> contacts_;
  std::unique_ptr<QrScanController> qr_scan_;
  std::unique_ptr<AvatarCropController> avatar_crop_;
  /** A chat's picture read in the app (projects/in-app-reader ir3). */
  std::unique_ptr<PictureViewerController> picture_viewer_;
  /** A link code full screen (the new device's offer, the main device's reply). */
  std::unique_ptr<QrFullController> qr_full_;
  std::unique_ptr<ContactsShellBridge> contacts_shell_bridge_;
  std::unique_ptr<ChatShellBridge> chat_shell_bridge_;
  std::unique_ptr<PeoplePickerShellBridge> people_picker_shell_bridge_;
  std::unique_ptr<PeoplePickerController> people_picker_;
  /** A file on a page of its own (Help → Open-source licences opens each licence on one). */
  std::unique_ptr<DocumentPages> documents_;
  std::unique_ptr<EmojiPicker> emoji_picker_;
  /** Developer builds only (kDevToolsBuild); null otherwise. */
  std::unique_ptr<UiPerfTestController> ui_perf_;
  std::unique_ptr<ProfileUnlockGate> unlock_gate_;
  std::unique_ptr<PinGateController> pin_gate_;
  std::unique_ptr<OnboardingController> onboarding_;
  /** Whether this profile has an account, and the "New account / I already have an account" card. */
  std::unique_ptr<AccountGate> account_gate_;
  std::unique_ptr<TrayIcon> tray_;
  /** `pin_is_default` written before a default-PIN vault is made, undone if none was made (item of register-later). */
  std::unique_ptr<DefaultPinMarker> default_pin_marker_;
  /** The anonymous AI guest key read before a profile reset; memory only, never logged (gui/GuestKeyCarry.h). */
  std::optional<SecretText> carried_guest_key_;
  /** "New account" on the fork over old data: the name page opens once the new vault is (gate's dismiss). */
  bool open_name_page_after_unlock_ = false;
  std::optional<AgentSessions> agent_sessions_;
  std::unique_ptr<FontEngineInterfaceHarfBuzz> harfbuzz_font_engine_;
};

} // namespace pbr
