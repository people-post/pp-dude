#include "app/Application.h"
#include "present/NodeUsers.h"
#include "present/ErrorText.h"
#include "platform/ui/PlatformNavigation.h"
#include "platform/CallSystemUi.h"
#include "platform/PendingNotificationTap.h"
#include "common/ValueJson.h"
#include <map>
#include "app/BackgroundRefreshRun.h"
#include "core/runtime/BackgroundSyncScheduler.h"
#include "platform/BackgroundRefresh.h"
#include "platform/InboxArrivals.h"
#include "platform/PlatformLifecycleEvents.h"
#include "platform/IncomingLink.h"
#include "core/product/os/OsThreadName.h"
#include "app/ConfigApplyBridge.h"
#include "product/DemoDataSeeder.h"
#include "product/HubSettingsProjection.h"
#include "config/LlmPreset.h"
#include "core/product/DeploymentProfile.h"
#include "platform/ProfileIconImagePrep.h"
#include "platform/PlatformAppBadge.h"
#include "platform/PlatformUserHints.h"
#include "core/types/Localized.h"
#include "core/net/BackendGuestLlmClient.h"
#include "core/people/AccountKeyResolver.h"
#include "core/net/HttpClient.h"
#include "core/net/BackendLlmKeyRenewal.h"

#include "config/ConfigSecretsStore.h"
#include "storage/OperatorKeyStore.h"
#include "core/crypto/CryptoUtil.h"
#include "core/crypto/TypedBlob.h"
#include "present/onboarding/OnboardingController.h"
#include "present/AccountGate.h"
#include "present/DefaultPinMarker.h"
#include "present/GuestKeyCarry.h"
#include "core/net/BackendLlmKeyRenewal.h"
#include "platform/os/OsThreadStackDump.h"
#include "platform/PlatformShare.h"
#include "platform/PlatformShareImage.h"
#include <atomic>
#include <condition_variable>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <cstdlib>
#include <thread>
#include <unordered_map>
#include <utility>
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/crypto/ProfileUnlockGate.h"
#include "core/crypto/PinRules.h"
#include "core/product/AppPaths.h"
#include "core/product/ProfileRegistry.h"
#include "platform/OsSecureBlobStore.h"
#include "platform/os/OsProtectedData.h"
#include "platform/os/OsDebugFlag.h"
#include "platform/os/OsAppState.h"
#include "core/crypto/GraceUnlock.h"
#include "core/crypto/BiometricUnlock.h"
#include "platform/os/OsBiometry.h"
#include "core/base/Diag.h"
#include "config/SessionStore.h"
#include "core/error/AppError.h"
#include "common/Error.h"
#include "i18n/LocalizationService.h"
#include "media/MediaDeviceArbiter.h"
#include "delivery/ChatPayloadValidator.h"
#include "delivery/types/IPeerSessionStore.h"
#include "storage/SqliteCallSessionStore.h"
#include "present/ChatStoreRecovery.h"
#include "storage/SqliteChatDbLadders.h"
#include "storage/SqliteChatStoreGate.h"
#include "storage/ProfileStorage.h"
#include "storage/ProfileAccountFiles.h"
#include "storage/SqliteThreadSchema.h"
#include "delivery/types/MessagingLimits.h"
#include "core/runtime/AppLifecycle.h"
#include "platform/ProductBranding.h"
#include "view/InputCoordinator.h"
#include "view/ContextMenuHost.h"
#include "view/ViewCatalog.h"
#include "present/chat/ChatController.h"
#include "product/MessagingTools.h"
#include "present/settings/AboutSettingsSection.h"
#include "present/settings/SettingsTools.h"
#include "platform/PlatformOpenUrl.h"
#include "present/settings/SupportThread.h"
#include "common/runtime/AppRuntime.h"
#include "product/ProductOwners.h"
#include "platform/IAssetLocator.h"
#include "platform/ILocalNotifier.h"
#include "core/product/IPathProvider.h"
#include "core/product/Platform.h"
#include "platform/PlatformHooks.h"
#include "platform/AppEventHooks.h"
#include "platform/MobileWindowSizing.h"
#include "platform/NativeFileDialog.h"
#include "platform/ui/FrameDrawPolicy.h"
#include "platform/ui/SdlAppEvents.h"
#include "platform/StayConnectedService.h"
#include "platform/WindowIcon.h"
#include "ai/hub/AgentUiPorts.h"
#include "messaging/hub/AgentInboundPorts.h"
#include "product/MakeCallFunctionalPorts.h"
#include "calls/hub/CallFunctionalPorts.h"
#include "calls/hub/CallUiBackend.h"
#include "messaging/hub/ConversationsFacade.h"
#include "messaging/hub/ConversationsHub.h"
#include "present/settings/MyRelays.h"
#include "present/settings/NodeClaim.h"
#include "app/NodesWiring.h"
#include "present/nodes/NodesController.h"
#include "view/nodes/NodeModels.h"
#include "present/settings/NodeRelays.h"
#include "present/settings/OwnDevices.h"
#include "present/settings/RelayPayment.h"
#include "present/settings/CasLibraryCommands.h"
#include "present/settings/SettingsCommands.h"
#include "present/BadgeNotifyPorts.h"
#include "view/UiFrameStats.h"
#include "present/CallActionsPorts.h"
#include "present/ChatSessionPorts.h"
#include "app/ChatShellBridge.h"
#include "app/ContactsShellBridge.h"
#include "app/PeoplePickerShellBridge.h"
#include "present/contacts/ContactsController.h"
#include "present/avatar/AvatarCropController.h"
#include "present/picture/PictureViewerController.h"
#include "view/QrFullController.h"
#include "view/avatar/ElementAvatarCrop.h"
#include "view/picture/ElementPictureViewer.h"
#include "view/ElementEmojiGrid.h"
#include "present/scan/QrScanController.h"
#include "view/scan/ElementScanPreview.h"
#include "present/contacts/ContactsNotifyPorts.h"
#include "present/contacts/ContactsTickGate.h"
#include "present/ChatSurfaceNotifyPorts.h"
#include "view/FlowCoordinatorPorts.h"
#include "present/contacts/PeoplePickerSurfaceNotifyPorts.h"
#include "view/pin/PinGateActionPorts.h"
#include "view/shell/ShellChromeApplyPorts.h"
#include "present/CallController.h"
#include "view/BadgeAggregator.h"
#include "present/ClientCompatController.h"
#include "gui/MascotPackController.h"
#include "gui/MascotPackHttpSource.h"
#include "core/product/BackendTable.h"
#include "present/SupportDiscoveryPorts.h"
#include "view/shell/DataModelHost.h"
#include "present/shell/DeferredStartup.h"
#include "view/shell/MascotFigure.h"
#include "view/shell/WindowTitle.h"
#include "view/FlowCoordinator.h"
#include "present/PinGateController.h"
#include "present/UnlockEnsurePorts.h"
#include "present/UnlockGateCompletePorts.h"
#include "present/LinkDeviceText.h"
#include "view/QrSvg.h"
#include "present/contacts/PeoplePickerController.h"
#include "present/document/DocumentPages.h"
#include "present/ContactCardShare.h"
#include "present/ChatPresenter.h" // FacadeContactCardPorts
#include "view/NameIndex.h"
#include "present/contacts/PeoplePickerNotifyPorts.h"
#include "view/EmojiPicker.h"
#include "present/EmojiRecents.h"
#include "present/settings/UiPerfTestController.h"
#include "core/product/DevTools.h"
#include "present/EmojiPickerNotifyPorts.h"
#include "present/settings/SettingsController.h"
#include "app/StorageManagerBridge.h"
#include "view/shell/ShellFeedback.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellHost.h"
#include "view/shell/ShellSetupPorts.h"
#include "view/shell/ShellHostPorts.h"
#include "view/Clipboard.h"
#include "view/UserFeedback.h"
#include "core/people/ContactTypes.h"
#include "core/people/PeerDisplayLabel.h"
#include "core/people/SupportContact.h"
#include "common/Utilities.h"
#include "messaging/hub/MessagingCompatPorts.h"
#include "messaging/hub/MessagingContactsPorts.h"
#include "messaging/hub/MessagingShellPorts.h"
#include "present/shell/StatusbarText.h"
#include "product/MessagingPeoplePickerPorts.h"
#include "messaging/hub/MessagingUiPorts.h"
#include "view/shell/ShellCallChromePorts.h"
#include "view/shell/ShellPinGatePorts.h"
#include "ElementCallVideoTile.h"
#include "view/Theme.h"
#include "core/base/StartupTiming.h"
#include "core/base/Metrics.h"
#include "mesh/reachability/Reachability.h"
#include "amp/link/IoLaneMutex.h"
#include "platform/SdlEventWatchScope.h"

#include <ui/dom/Context.h>
#include <ui/Core.h>
#include <ui/dom/ElementDocument.h>
#include <ui/base/Input.h>
#include <ui/base/TextLoupe.h>

#include "platform/ui/DesktopWindowChrome.h"
#include "platform/ui/RmlUi_Backend.h"
#include "platform/ui/TrayIcon.h"
#include <ui/render/Renderer_GL3.h>
#include "TextLoupeRenderer.h"
#include "FontEngineInterfaceHarfBuzz.h"

#ifdef PP_ENABLE_DEBUGGER
#include <ui/Debugger.h>
#endif

#include <algorithm>
#include <filesystem>
#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pbr {

namespace {

/** The Brief key store over the facade: every write is one modify under the identity store's lock. */
BackendLlmKeyStore MakeBriefLlmKeyStore(ConversationsFacade& facade, BriefLlmTokenRenewal& token) {
  return BackendLlmKeyStore{
      .get = [&facade]() { return facade.GetIdentity(); },
      .modify = [&facade](const std::function<bool(LocalIdentity&)>& change) -> Roe<void> {
        if (auto changed = facade.ModifyLocalIdentity(change); !changed) {
          return changed.error();
        }
        return {};
      },
      .mint = [](const std::string& llm_base_url) { return MintBackendGuestLlmKey(llm_base_url); },
      .renew_token = [&facade, &token]() -> Roe<std::string> {
        if (auto renewed = token.Renew(); !renewed) {
          return renewed.error();
        }
        const std::optional<LocalIdentity> identity = facade.GetIdentity();
        return identity ? identity->backend_llm_api_key.Reveal() : std::string();
      },
  };
}

} // namespace

namespace {

/** A saved copy of the account: a sealed snapshot (at most 1 MiB + 256 bytes) as base64 inside JSON. */
constexpr size_t kMaxSavedAccountCopyBytes = 2 * 1024 * 1024;

/** Runtime teardown quiesce budgets (THREADING.md § Teardown quiesce). Quit must stay inside
 * AppRuntime::kShutdownDeadlineBudget (3 s watchdog); reset can wait for a slow relay call. */
constexpr std::chrono::milliseconds kQuitQuiesceBudget{2000};
constexpr std::chrono::milliseconds kQuitMediaDevicesBudget{1000};
constexpr std::chrono::milliseconds kProfileResetQuiesceBudget{10000};

InputCoordinator* g_input_coordinator = nullptr;

/** Ctrl+Q quits on Windows and Linux (macOS has Cmd+Q from the app menu). */
void RegisterQuitShortcut(InputCoordinator& input) {
  if (!CloseChoiceApplies(Platform::IsDesktop(), std::strcmp(Platform::OsName(), "macos") == 0)) {
    return;
  }
  KeyBinding binding;
  binding.key = ui::Input::KI_Q;
  binding.required_modifiers = ui::Input::KM_CTRL;
  binding.forbidden_modifiers = ui::Input::KM_SHIFT | ui::Input::KM_ALT | ui::Input::KM_META;
  binding.action = []() {
    DesktopWindowChrome::Quit();
    return false; // taken: the key does not go on
  };
  binding.priority = 90;
  binding.skip_repeat = true;
  input.Register(std::move(binding));
}

int64_t MsSinceStartup() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - StartupEpoch())
      .count();
}

/** CMake PP_DEV_MASCOT_DATE (test builds only, docs/ops/BUILD.md): the mascot's baked-in date override, or empty. */
#ifdef PP_DEV_MASCOT_DATE
constexpr const char* kDevMascotDate = PP_DEV_MASCOT_DATE;
#else
constexpr const char* kDevMascotDate = "";
#endif
/** CMake PP_DEV_MASCOT_PACK (test builds only): a local mascot look pack to preview, or empty. */
#ifdef PP_DEV_MASCOT_PACK
constexpr const char* kDevMascotPack = PP_DEV_MASCOT_PACK;
#else
constexpr const char* kDevMascotPack = "";
#endif

/** PP_DEBUG_CALL_TAP / PP_DEBUG_MASCOT_ACT (development aids, see CONFIGURATION.md): the delay in ms, or -1 when unset /
 * not a number. */
int64_t DebugDelayMs(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || value[0] == '\0') {
    return -1;
  }
  char* end = nullptr;
  const long long ms = std::strtoll(value, &end, 10);
  return (end == value || *end != '\0' || ms < 0) ? -1 : static_cast<int64_t>(ms);
}

/** What a tapped call alert records, without a push: for the iPhone USB build, which gets no pushes. */
void RecordDebugCallTap() {
  PendingNotificationTap::Instance().Record({}, /*call_wake=*/true, {}, PendingNotificationTap::Clock::now());
}

void WireShellPresentationEvents(ShellHost& shell, BadgeAggregator* badges, SettingsController& settings,
                                 ContactsController& contacts, PeoplePickerController& people_picker,
                                 DocumentPages& documents, ChatController& chat, UiPerfTestController* ui_perf,
                                 QrFullController& qr_full) {
  shell.SetOnNavTabChanged([badges, &shell, &settings, &contacts, &chat](NavTab tab) {
    static NavTab previous = NavTab::Home;
    chat.CancelVoice(); // a recording is not carried to another tab, and a clip stops
    if (previous == NavTab::Me && tab != NavTab::Me) {
      settings.OnMeSurfaceClosed();
    }
    // A tab shown again with its chat on its stack (projects/nav-stacks NV002, adaptive-layout AL002): the chat is what
    // shows, so Home / Chats are not reset to their lists.
    const bool back_to_open_chat = ShellLayout::Stack(shell.State()).HasChat();
    if (tab == NavTab::Home && !back_to_open_chat) {
      chat.OnHomeTabActivated();
    }
    if (tab == NavTab::Sessions && !back_to_open_chat) {
      chat.OnSessionsTabActivated();
    }
    chat.SyncDraftOwner(); // every tab change: the composer shows that place's own unsent text
    if (tab == NavTab::Contacts) {
      contacts.OnNavTabActivated();
    }
    if (tab == NavTab::Me) {
      // Phones keep the tab's stack (projects/nav-stacks NV002): a section left open shows again.
      settings.OnNavTabActivated(/*keep_place=*/!ShellLayout::StackOf(shell.State(), NavTab::Me).Empty());
    }
    previous = tab;
    if (badges) {
      badges->Refresh();
    }
    shell.DirtyNavChrome();
  });

  shell.SetOnCompactChatShownAgain([&chat](const std::string& thread_id) { chat.OnCompactChatShownAgain(thread_id); });

  // The Chats list marks the rows of the chats a ring / a call belongs to (the wide layout).
  shell.SetOnCallRowsChanged([&chat]() { chat.OnCallRowsChanged(); });
  shell.SetOnCallClockChanged([&chat]() { chat.OnCallClockChanged(); });

  shell.SetOnLayoutChanged([&shell, &contacts, &chat](ColumnLayout mode) {
    contacts.OnLayoutChanged();
    const ShellChromeSnapshot chrome = ProjectShellChromeSnapshot(shell.State());
    // The phone's Home has its widgets: filled when it shows them (not while Home's chat is on top).
    if (mode == ColumnLayout::Stacked && chrome.nav_tab == NavTab::Home &&
        !ShellLayout::Stack(shell.State()).HasChat()) {
      chat.OnHomeTabActivated();
    }
  });

  shell.SetOnLayoutSynced([&settings, &chat, &qr_full]() {
    settings.OnShellLayoutSynced();
    chat.OnShellLayoutSynced();
    qr_full.OnShellLayoutSynced(); // a code shown full screen does not stay when the window turns or goes wide
  });

  shell.SetOnViewportResized([&contacts, &chat]() {
    contacts.OnViewportResized();
    chat.OnViewportResized();
  });

  shell.SetOnSyncLayoutMeasured([&chat](int64_t ms) { chat.OnSyncLayoutMeasured(ms); });

  shell.SetOnSessionSwipeAction([&chat](const std::string& thread_id, SessionSwipeAction action) {
    chat.OnSessionSwipeAction(thread_id, action);
  });

  shell.SetOnNewChatSwipeAction([&contacts](const std::string& contact_id, const std::string& action) {
    contacts.OnNewChatSwipeAction(contact_id, action);
  });

  shell.SetOnTransientMounted([ui_perf](const std::string& key) {
    if (ui_perf && key == "ui_perf_test") {
      ui_perf->OnMounted();
    }
  });
  shell.SetOnTransientPopped(
      [&settings, &contacts, &people_picker, &documents, ui_perf](const std::string& key, const int page_id) {
        if (ui_perf && key == "ui_perf_test") {
          ui_perf->OnClosed();
        }
        if (key == DocumentPages::kKey) {
          documents.OnPagePopped(page_id);
        }
        if (key == "contact_detail") {
          contacts.OnDetailPagePopped(page_id);
        }
        if (key == "people_picker") {
          people_picker.OnPagePopped(page_id); // a group's member list or its Add members
        }
        if (key == "new_chat") {
          contacts.OnNewChatDismissed();
        }
        if (key == "add_contact") {
          contacts.OnAddContactDismissed();
        }
        if (key == "blocked_people") {
          contacts.OnBlockedPeopleDismissed();
          settings.RefreshBlockedCount();
        }
        if (key == "group_list") {
          contacts.OnGroupListDismissed(page_id);
        }
        if (key == "contacts") {
          contacts.OnContactsPagePopped(page_id);
        }
        settings.OnShellPagePopped(key, page_id); // a section, its page, a Storage step
      });
  // The stack bar's titles (projects/nav-stacks NV004): each entry's owner names it from what it keeps for it.
  shell.SetEntryTitles([&settings, &contacts, &people_picker, &documents, &chat](const NavEntry& entry) -> std::string {
    if (entry.kind != NavEntryKind::Page) {
      return {}; // the chat's centre is its own header
    }
    const std::string& key = entry.page.spec.key;
    if (key == "people_picker") {
      return people_picker.PageTitle(entry.page.id);
    }
    if (key == "group_info") {
      return chat.GroupInfoTitle(entry.page.id);
    }
    if (key == DocumentPages::kKey) {
      return documents.PageTitle(entry.page.id);
    }
    if (std::string title = settings.PageTitle(key); !title.empty()) {
      return title;
    }
    return contacts.PageTitle(key, entry.page.id);
  });
  // One view, one model: a page that is the top-most of its view again shows what it showed (projects/nav-stacks).
  shell.SetOnPageShown([&contacts, &people_picker, &documents](const std::string& key, const int page_id) {
    if (key == "contact_detail") {
      contacts.OnDetailPageShown(page_id);
    }
    if (key == "people_picker") {
      people_picker.OnPageShown(page_id);
    }
    if (key == "contacts") {
      contacts.OnContactsPageShown(page_id); // a layout change pushed the list (the phone has no Contacts tab)
    }
    if (key == DocumentPages::kKey) {
      documents.OnPageShown(page_id);
    }
  });
}

bool ProcessKeyDown(ui::Context* context, ui::Input::KeyIdentifier key, int key_modifier, float /*native_dp_ratio*/,
                    bool priority) {
  if (!g_input_coordinator) {
    return true;
  }
  return g_input_coordinator->ProcessKeyDown(context, key, key_modifier, priority, KeyDownIsRepeat());
}

void ApplyUiDocumentLanguage(ui::Context* context) {
  if (!context || context->GetNumDocuments() == 0) {
    return;
  }
  ui::ElementDocument* document = context->GetDocument(0);
  if (!document) {
    return;
  }
  document->SetAttribute("lang", LocalizationService::Instance().ResolvedLanguage().c_str());
}

/**
 * Runs `task` on the UI thread and waits for its result: assistant tools run on the worker pool, while shell
 * navigation and support_discovery_ are UI-thread state. A UI thread that does not get to it in time (busy,
 * shutting down) reads as "unavailable".
 */
Roe<void> RunOnUiAndWait(const std::function<Roe<void>()>& task) {
  if (!task) {
    return Error("unavailable");
  }
  if (AppRuntime::CurrentlyOnUI()) {
    return task();
  }
  struct Slot {
    std::mutex mu;
    std::condition_variable cv;
    std::optional<Roe<void>> result;
  };
  auto slot = std::make_shared<Slot>();
  AppRuntime::PostUI([slot, task]() {
    Roe<void> result = task();
    {
      std::lock_guard lock(slot->mu);
      slot->result.emplace(std::move(result));
    }
    slot->cv.notify_all();
  });
  std::unique_lock lock(slot->mu);
  if (!slot->cv.wait_for(lock, std::chrono::seconds(5), [&]() { return slot->result.has_value(); })) {
    return Error("UI thread did not run the task in time");
  }
  return std::move(*slot->result);
}

/**
 * My relays' claim of a new node (own-node-screens on5, ON007): the account and its key from the hub, the operator key
 * of the node derived from its recovery seed and the node's PeerId, or the profile's sealed one for an account with
 * none (ON008, ON009), the node added as a pasted link is. Only the main device claims (My relays' `editable`).
 * The node is reached over Amp by pp-cpp-comms' `NodeClaimTransport`, on the code's address hints. Returns the claim for
 * the node screens too (the link it added).
 */
std::function<Roe<std::string>(const std::string&)> WireNodeClaimCommand(SettingsCommands& commands,
                                                                         ConversationsFacade& facade,
                                                                         OperatorKeyStore& operator_keys) {
  NodeClaimPorts ports;
  ports.main_device = [&facade]() {
    const auto ours = facade.OurRelays();
    return ours && ours->editable;
  };
  ports.account = [&facade]() -> Roe<NodeClaimAccount> {
    if (!facade.IsMessagingReady()) {
      return Error("Messaging is not ready");
    }
    auto identity = facade.GetLocalIdentity();
    if (!identity) {
      return identity.error();
    }
    const auto raw = Base64Decode(identity->account_signing_public_key_b64);
    const auto typed = raw ? TypedSigningPublicKey(*raw) : Roe<ByteVector>(Error("no account key"));
    if (identity->account_id.empty() || !typed) {
      return Error("no account yet");
    }
    return NodeClaimAccount{.account_id = identity->account_id,
                            .public_key_b64 = Base64Encode(*typed),
                            .sign = [&facade](const std::vector<uint8_t>& bytes) -> Roe<std::string> {
                              if (!facade.IsMessagingReady()) {
                                return Error("Messaging is not ready");
                              }
                              return facade.Hub().Identity().SignBytes(bytes);
                            }};
  };
  // ON009: the node's own key, derived from the account's recovery seed and the node's PeerId (never written); an
  // account with none keeps a sealed random key per node.
  ports.operator_key = [&facade, &operator_keys](const std::string& account_id,
                                                 const std::string& peer_id) -> Roe<OperatorKey> {
    if (!facade.IsMessagingReady()) {
      return Error("Messaging is not ready");
    }
    auto seed = facade.Hub().Identity().RecoverySeed();
    if (!seed) {
      return seed.error();
    }
    return operator_keys.ForNode(account_id, peer_id, std::move(*seed)); // it wipes the seed
  };
  ports.transport = [&facade](const NodeClaimCode& code) { return facade.NodeClaimTransport(code); };
  ports.add_node_relay = [&facade](const std::string& link) { return facade.AddNodeRelay(link); };
  ports.listed = [&facade](const NodeRelayLink& link) {
    const std::vector<NodeRelayStatus> listed = facade.NodeRelays();
    return std::any_of(listed.begin(), listed.end(), [&link](const NodeRelayStatus& relay) {
      return relay.relay_id == link.relay_id && relay.peer_id == link.peer_id;
    });
  };
  auto flow = std::make_shared<NodeClaimFlow>(std::move(ports));
  commands.claim_node = [flow](const std::string& text) -> Roe<void> {
    auto claimed = flow->Claim(text);
    if (!claimed) {
      return claimed.error();
    }
    return {};
  };
  return [flow](const std::string& text) { return flow->Claim(text); };
}

/** Me → My relays (multi-relay R3): the facade's relays, as the page shows them. */
void WireMyRelaysCommands(SettingsCommands& commands, ConversationsFacade& facade,
                          const std::shared_ptr<RelayChangeWatchers>& watchers) {
  commands.my_relays = [&facade]() -> Roe<MyRelaysView> {
    auto status = facade.OurRelays();
    if (!status) {
      return status.error();
    }
    std::vector<MyRelayFacts> relays;
    for (const OurRelayStatus& relay : status->relays) {
      relays.push_back(MyRelayFacts{.origin = relay.origin,
                                    .registration = relay.registration,
                                    .reach = relay.reach == OurRelayStatus::Reach::Ok ? MyRelayFacts::Reach::Ok
                                             : relay.reach == OurRelayStatus::Reach::Failed
                                                 ? MyRelayFacts::Reach::Failed
                                                 : MyRelayFacts::Reach::Unknown,
                                    .reach_at_ms = relay.reach_at_ms,
                                    .relay_id = relay.relay_id,
                                    .identity_mismatch = relay.identity_mismatch});
    }
    return MyRelaysViewFor(relays, status->editable, status->org_identity_mismatch);
  };
  commands.add_my_relay = [&facade](const std::string& typed) {
    // a bare origin, plain http:// and local addresses: developer builds (HubSettings)
    return facade.AddOurRelay(typed);
  };
  commands.remove_my_relay = [&facade](const std::string& origin) { return facade.RemoveOurRelay(origin); };
  commands.make_relay_preferred = [&facade](const std::string& origin) { return facade.MakeOurRelayPreferred(origin); };
  commands.watch_my_relays = WatchRelayChanges(facade, watchers, "my_relays");
  // Your nodes (own-node-screens on1): the node relays, by the names this device shows; only the main device changes
  // them, as the https relays.
  commands.node_relays = [&facade]() -> Roe<NodeRelaysView> {
    auto ours = facade.OurRelays();
    if (!ours) {
      return ours.error();
    }
    const auto name_of = [&facade](const std::string& account_id) -> std::string {
      auto found = facade.FindContactByIdentity(account_id, mesh::ContactIdKind::Account);
      return found && found->has_value() ? FormatContactTitle(**found) : std::string();
    };
    std::vector<NodeRelayFacts> relays;
    for (const NodeRelayStatus& status : facade.NodeRelays()) {
      const std::vector<IssuedInvite> issued =
          status.ours ? facade.RelayInvitesIssued(status.relay_id) : std::vector<IssuedInvite>{};
      relays.push_back(NodeRelayFactsFor(status, issued, name_of));
    }
    NodeRelaysView view = NodeRelaysViewFor(relays, facade.Delivery() == DeliveryMode::All, ours->editable);
    // The main device of an account with no recovery seed claims with random node keys (ON008, ON009): no backup,
    // said so.
    if (ours->editable && facade.IsMessagingReady()) {
      const auto seed = facade.Hub().Identity().RecoverySeed();
      view.key_without_backup = seed && !seed->has_value();
    }
    std::vector<PendingRelayInviteFacts> pending;
    for (const ReceivedInvite& received : facade.PendingRelayInvites()) {
      pending.push_back(PendingRelayInviteFacts{.relay_id = received.invite.relay_id,
                                                .from_account_id = received.invite.provider,
                                                .from_name = name_of(received.invite.provider),
                                                .expires_at_ms = received.invite.expires_at});
    }
    view.pending = PendingRelayInvitesViewFor(pending);
    return view;
  };
  commands.add_node_relay = [&facade](const std::string& text) { return facade.AddNodeRelay(text); };
  commands.remove_node_relay = [&facade](const std::string& relay_id) -> Roe<void> {
    const std::optional<RelayId> id = RelayId::Parse(relay_id);
    if (!id) {
      return Error("relay_not_listed");
    }
    return facade.RemoveNodeRelay(*id);
  };
  commands.set_relay_delivery_all = [&facade](const bool all) {
    return facade.SetDelivery(all ? DeliveryMode::All : DeliveryMode::First);
  };
  commands.revoke_relay_invites = [&facade](const std::string& account_id, const bool delete_mail) {
    return facade.RevokeRelayInvites(account_id, delete_mail);
  };
  // own-node-screens on4: the invite and the join, each by the relay id the page names.
  const auto with_relay = [](const std::string& relay_id, const std::function<Roe<void>(const RelayId&)>& call) {
    const std::optional<RelayId> id = RelayId::Parse(relay_id);
    return id ? call(*id) : Roe<void>(Error("relay_not_listed"));
  };
  commands.invite_to_node_relay = [&facade, with_relay](const std::string& account_id, const std::string& relay_id) {
    return with_relay(relay_id, [&](const RelayId& id) { return facade.InviteToMyRelay(account_id, id); });
  };
  commands.accept_relay_invite = [&facade, with_relay](const std::string& relay_id) {
    return with_relay(relay_id, [&](const RelayId& id) { return facade.AcceptRelayInvite(id); });
  };
  commands.decline_relay_invite = [&facade, with_relay](const std::string& relay_id) {
    return with_relay(relay_id, [&](const RelayId& id) { return facade.DeclineRelayInvite(id); });
  };
  // first-loop FL003, FL011: the price friends pay, and what to pay on a friend's relay.
  commands.node_relay_offers = [&facade](const std::string& relay_id) -> Roe<RelayOffersAnswer> {
    const std::optional<RelayId> id = RelayId::Parse(relay_id);
    return id ? facade.NodeRelayOffersAnswer(*id) : Roe<RelayOffersAnswer>(Error("relay_not_listed"));
  };
  commands.set_node_relay_offer = [&facade](const std::string& relay_id, const RelayOffer& terms,
                                            const std::optional<RelayPayTo>& pay_to) -> Roe<RelayOfferSetResult> {
    const std::optional<RelayId> id = RelayId::Parse(relay_id);
    return id ? facade.SetNodeRelayOfferResult(*id, terms, pay_to)
              : Roe<RelayOfferSetResult>(Error("relay_not_listed"));
  };
  commands.node_relay_pay = [&facade](const std::string& relay_id, const uint64_t periods) -> Roe<NodeRelayPayment> {
    const std::optional<RelayId> id = RelayId::Parse(relay_id);
    if (!id) {
      return Error("relay_not_listed");
    }
    return periods == 0 ? facade.NodeRelayPayStatus(*id) : facade.NodeRelayPayQuote(*id, periods);
  };
}

/**
 * Invite… on a node of ours (own-node-screens on4): the people picker's choose mode over the saved contacts a contact
 * card could go to (ContactCardCandidates: an Account ID, not blocked, not us or PP support), in the contacts page's
 * order; the ticked ones go back as Account IDs.
 */
using RelayInviteeChooser =
    std::function<bool(const std::string& title, const std::string& button, const std::string& limit, size_t max,
                       std::function<void(std::vector<std::string> account_ids)> done)>;

RelayInviteeChooser RelayInviteePicker(ConversationsFacade& facade, PeoplePickerController& picker) {
  return [&facade, &picker](const std::string& title, const std::string& button, const std::string& limit,
                            const size_t max, std::function<void(std::vector<std::string>)> done) {
    const auto people = [&facade]() {
      std::vector<ForwardTarget> found = ContactCardCandidates(FacadeContactCardPorts(&facade), std::string());
      std::stable_sort(found.begin(), found.end(),
                       [](const ForwardTarget& a, const ForwardTarget& b) { return NameIndexLess(a.title, b.title); });
      return found;
    };
    if (people().empty()) {
      return false;
    }
    PeoplePickerChooseOptions options;
    options.title = title;
    options.send_label = button;
    options.limit_message = limit;
    options.max_targets = max;
    options.list = people;
    picker.OpenForResult(std::move(options), [&facade, done = std::move(done)](std::vector<ForwardTarget> chosen) {
      std::vector<std::string> accounts;
      for (const ForwardTarget& target : chosen) {
        auto contact = facade.GetContact(target.contact_id);
        const std::string account = contact && contact->has_value() ? AccountOfContact(**contact) : std::string();
        if (!account.empty()) {
          accounts.push_back(account);
        }
      }
      done(std::move(accounts));
    });
    return true;
  };
}

/**
 * Me → Nodes and the node pages (projects/node-screens) over the shell: pages pushed by their view keys, a person's
 * chat, the people picker, the in-app scan, the clipboard and the shell's pills and questions. Share node link waits
 * for pp-cpp-comms' link text, and Pay's wallet link for nd5: neither is offered yet.
 */
NodesAppPorts NodesAppPortsFor(const ShellNavigationPorts& navigation, const ShellFeedbackPorts& feedback,
                               ConversationsFacade& facade, PeoplePickerController& picker, QrScanController& scan,
                               ContactsController& contacts) {
  NodesAppPorts app;
  app.push_page = [push = navigation.push_page](const char* key) { return push(PaneSpec{.key = key}); };
  app.page_open = navigation.has_transient;
  app.close_page = navigation.close_transient;
  app.message = [&facade, &contacts](const std::string& account_id) {
    auto found = facade.FindContactByIdentity(account_id, mesh::ContactIdKind::Account);
    if (!found || !found->has_value()) {
      UserFeedback::Fail(ViewText("nodes.message.not_a_contact"));
      return;
    }
    contacts.MessageContact((*found)->id);
  };
  app.choose_people = RelayInviteePicker(facade, picker);
  app.scan = [&scan](std::function<void(std::string)> done) { scan.Open(std::move(done)); };
  app.copy = CopyToClipboard;
  app.ok = UserFeedback::Ok;
  app.failed = UserFeedback::Fail;
  app.confirm = [confirm = feedback.show_confirm](const std::string& title, const std::string& message,
                                                  const std::string& ok_label, std::function<void(bool)> on_result) {
    confirm(title, message, std::move(on_result), ok_label);
  };
  app.confirm_with_checkbox = [confirm = feedback.show_confirm_with_checkbox](
                                  const std::string& title, const std::string& message, const std::string& checkbox,
                                  const std::string& ok_label, std::function<void(bool, bool)> on_result) {
    confirm(title, message, checkbox, false, std::move(on_result), ok_label);
  };
  return app;
}

/**
 * The io lane's lock taken inside an SDL event watch (#816): SDL holds its watch lock there and the lane posts to the
 * UI, which needs it, so the wait can deadlock. A Debug build stops at the call (the stack names it); a release says so
 * once and goes on.
 */
void ReportIoLockInSdlWatch() {
#if !defined(NDEBUG)
  logging::getLogger("Mesh.Lane").error << "the io lane's lock taken inside an SDL event watch: this can deadlock "
                                           "against the lane posting to the UI (#816). Post to the lane instead.";
  std::abort();
#else
  static std::atomic<bool> told{false};
  if (!told.exchange(true)) {
    logging::getLogger("Mesh.Lane").warning << "the io lane's lock taken inside an SDL event watch (#816; once)";
  }
#endif
}

#if !defined(NDEBUG)
/**
 * Debug builds: each place a thread off the mesh's io lane still waits for its turn (#816, step 5), logged the first
 * time and then at each power of two, with its count. Setup and teardown calls are marked and not told; this lists
 * what is left. A call inside Amp names no site: its top frames do (where the platform has a backtrace). Runs before
 * the lock is taken, on any thread: it takes no lock but its own.
 */
void ReportOffLaneLock(const pp::amp::IoLaneMutex::CallSite where) {
  static std::mutex mu;
  static std::unordered_map<std::string, uint64_t> seen;
  std::string site;
  if (where.file != nullptr) {
    site = std::string(where.file) + ":" + std::to_string(where.line);
  } else {
    site = "a call inside Amp";
    constexpr std::size_t kFrames = 8; // past the lock's own frames, to the caller that waits
    for (const std::string& frame : os::CurrentThreadStack(/*skip=*/1, kFrames)) {
      site += "\n    " + frame;
    }
  }
  uint64_t count = 0;
  {
    std::lock_guard lock(mu);
    count = ++seen[site];
  }
  if ((count & (count - 1)) == 0) {
    logging::getLogger("Mesh.Lane").warning << "off-lane io lock (" << count << "x): " << site
                                            << " waits for the lane's turn (#816)";
  }
}
#endif

} // namespace

Application::Application() {
  redirectLogger("Application");
  AppRuntimeConfig runtime = ProductRuntimeConfig();
  runtime.name_thread = os::SetCurrentThreadName;
  AppRuntime::Initialize(runtime);
  // #816: nothing inside SDL's event watches may wait for the mesh's io lane.
  pp::amp::IoLaneMutex::SetLockProbe(&SdlEventWatchScope::Inside, &ReportIoLockInSdlWatch);
#if !defined(NDEBUG)
  pp::amp::IoLaneMutex::SetOffLaneReporter(&ReportOffLaneLock); // what still waits for the lane (#816 step 5)
#endif
  secrets_ = std::make_unique<ProfileSecretsEngine>();
  // Registered before Bootstrap so a PIN-from-environment unlock reaches it too; main() applies the
  // secrets once the SessionStore exists, and the callback covers every later unlock.
  config_secrets_ = std::make_unique<ConfigSecretsStore>(*secrets_);
  secrets_->RegisterDekConsumer(config_secrets_.get());
  operator_keys_ = std::make_unique<OperatorKeyStore>(*secrets_);
  secrets_->RegisterDekConsumer(operator_keys_.get());
  store_.SetConfigSecrets(config_secrets_.get());
  config_secrets_->SetOnReady([this] {
    if (!store_.IsInitialized()) {
      return;
    }
    if (auto applied = store_.ApplyConfigSecrets(); !applied) {
      log().warning << "config secrets not applied: " << applied.error().message;
    }
  });
  product_ = std::make_unique<ProductStack>(ProductStack::LanDiscoveryStart::Closed);
  messaging_ = &product_->Hub();
  product_->BindSecrets(*secrets_);
  messaging_facade_ = std::make_unique<ConversationsFacade>(*messaging_);
  product_->BindFacade(*messaging_facade_);
  config_apply_ = std::make_unique<ConfigApplyBridge>();
  client_compat_ = std::make_unique<ClientCompatController>();
  mascot_packs_ = std::make_unique<MascotPackController>();
  badges_ = std::make_unique<BadgeAggregator>();
  input_ = std::make_unique<InputCoordinator>();
  flow_ = std::make_unique<FlowCoordinator>();
  shell_ = std::make_unique<ShellHost>();
  call_ = std::make_unique<CallController>();
  // PIN locked = the vault is not open (the PIN gate is up): a ring on the phone's call screen stays there meanwhile.
  call_->BindPinLocked([this]() { return !secrets_ || !secrets_->IsUnlocked(); });
  // A call screen coming up closes the recovery phrase page (Settings does not know the call internals; only this fact
  // crosses).
  call_->BindCallUiShown([this]() {
    if (settings_) {
      settings_->OnCallUiShown();
    }
    // A link code shown full screen never covers a ring or a call (its hang-up and answer controls stay in view).
    if (qr_full_) {
      qr_full_->CloseAndNotify();
    }
  });
  if constexpr (kDevToolsBuild) {
    // Android merge check for the mic rebuild: `adb shell setprop debug.pp.skip_route_reorder 1` makes the next
    // speaker tap change the route the old way (before the mic closes); set it back to 0 before arming it again.
    call_->SetDevRouteReorderSkip([armed = std::make_shared<bool>(true)]() {
      if (!os::DebugFlagSet("debug.pp.skip_route_reorder")) {
        *armed = true;
        return false;
      }
      return std::exchange(*armed, false);
    });
    // DEV/PLAN-call-ui-never-detached.md 6 (Android): `adb shell setprop debug.pp.fail_call_read 1` makes reading this
    // device's call from profile.db fail (the call screen must stay); `debug.pp.detach_call_ui 1` makes the screen drop
    // its call id after each refresh (the guard must hang the call up). Set back to 0 after.
    product_->Calls().Stack().SetDevFailCallRead([]() { return os::DebugFlagSet("debug.pp.fail_call_read"); });
    call_->SetDevDetachUi([]() { return os::DebugFlagSet("debug.pp.detach_call_ui"); });
  }
  call_ui_ = std::make_unique<CallUiBackend>(product_->Calls().Stack());
  // MC002 3: a group's roster changed (a catch-up landed): its call on screen relabels its people.
  product_->Calls().SetOnGroupRosterChanged([this](const std::string& group_id) {
    if (call_) {
      call_->OnGroupRosterChanged(group_id);
    }
  });
  settings_ = std::make_unique<SettingsController>();
  contacts_ = std::make_unique<ContactsController>();
  qr_scan_ = std::make_unique<QrScanController>(MediaDeviceArbiter::Default());
  avatar_crop_ = std::make_unique<AvatarCropController>();
  picture_viewer_ = std::make_unique<PictureViewerController>();
  qr_full_ = std::make_unique<QrFullController>();
  ContactsController::InstallInstance(*contacts_);
  contacts_shell_bridge_ = std::make_unique<ContactsShellBridge>();
  chat_shell_bridge_ = std::make_unique<ChatShellBridge>();
  people_picker_shell_bridge_ = std::make_unique<PeoplePickerShellBridge>();
  people_picker_ = std::make_unique<PeoplePickerController>();
  PeoplePickerController::InstallInstance(*people_picker_);
  documents_ = std::make_unique<DocumentPages>();
  emoji_picker_ = std::make_unique<EmojiPicker>();
  EmojiPicker::InstallInstance(*emoji_picker_);
  if constexpr (kDevToolsBuild) {
    ui_perf_ = std::make_unique<UiPerfTestController>();
  }
  chat_ = std::make_unique<ChatController>();
  unlock_gate_ = std::make_unique<ProfileUnlockGate>();
  pin_gate_ = std::make_unique<PinGateController>();
  onboarding_ = std::make_unique<OnboardingController>();
  account_gate_ = std::make_unique<AccountGate>();
  AccountGate::Install(account_gate_.get());
  default_pin_marker_ = std::make_unique<DefaultPinMarker>();
  RegisterQuitShortcut(*input_);
  g_input_coordinator = input_.get();
}

Application::~Application() {
  pp::amp::IoLaneMutex::SetLockProbe(nullptr, nullptr);
  pp::amp::IoLaneMutex::SetOffLaneReporter(nullptr);
  PendingNotificationTap::Instance().SetRecordedHandler(nullptr);
  AccountGate::Install(nullptr);
  EmojiPicker::ClearInstance();
  PeoplePickerController::ClearInstance();
  ContactsController::ClearInstance();
  Shutdown();
  messaging_facade_.reset();
  messaging_ = nullptr;
  product_.reset();
}

ConversationsHub& Application::Conversations() {
  return *messaging_;
}

ProfileSecretsEngine& Application::Secrets() {
  return *secrets_;
}

void Application::ShutdownMessaging() {
  if (!messaging_ || !messaging_->IsInitialized()) {
    if (secrets_ && secrets_->IsInitialized()) {
      StartupPhase phase("Shutdown::ProfileSecrets");
      secrets_->Shutdown();
    }
    return;
  }
  InboxArrivals::Instance().SetMessagingReady(false);
  chats_receiving_.MessagingStopped();
  SyncChatsReceiving();
  {
    StartupPhase phase("Shutdown::ConversationsHub");
    if (!product_) {
      // The stack was leaked at a quit whose quiesce timed out: work still running may touch it, so it is left as it is
      // until exit — the hub, the profile's stores and the secrets alike (Shutdown runs once, shutdown_run_).
      return;
    }
    product_->CloseProfile(); // the hub's Shutdown, then the profile's stores close
  }
  // Torn down for good: a registration reply the teardown dropped never comes, so what waited for it lets go now (the
  // update button, the renewal slot), whether or not the re-initialization below succeeds.
  if (settings_) {
    settings_->OnMessagingTornDown();
  }
  if (chat_) {
    chat_->OnMessagingTornDownForRegistration();
  }
  if (secrets_ && secrets_->IsInitialized()) {
    StartupPhase phase("Shutdown::ProfileSecrets");
    secrets_->Shutdown();
  }
}

Roe<void> Application::ResetActiveProfile() {
  const BootstrapResult& bootstrap = store_.Snapshot();
  const std::string profile_dir = bootstrap.profile_data_dir;
  const AppConfig config = bootstrap.config;

  if (profile_dir.empty()) {
    return AppError::Storage(Err::Storage::Unavailable, "Profile path unavailable");
  }

  log().info << "Resetting profile data at " << profile_dir;

  // #328: take the registration off the directory before the local wipe, so the name does not
  // linger in search until it expires — only on the account's last device; a linked one drops its push bindings only
  // (LeaveRelaysOnReset). Best effort — a reset must still work offline.
  if (messaging_facade_ && messaging_facade_->IsInitialized() && messaging_facade_->IsMessagingReady()) {
    if (auto left = messaging_facade_->LeaveRelaysOnReset(); !left) {
      log().warning << "Leaving the relays failed, continuing with the local reset: " << left.error().message;
    }
  }

  // The anonymous AI key is a quota token (5 mints an hour per address): read it before the wipe, keep it in memory, and
  // put it into the new profile's identity if that stays an unregistered one (StoreCarriedGuestKey).
  carried_guest_key_.reset();
  if (messaging_facade_ && messaging_facade_->IsInitialized() && messaging_facade_->IsMessagingReady()) {
    carried_guest_key_ = GuestKeyToCarry(messaging_facade_->GetIdentity());
  }

  if (auto stopped = StopMessagingForReset(/*with_secrets=*/true); !stopped) {
    return stopped.error();
  }

  // The PIN grace window's keychain entry outlives the profile directory: deleted right before the wipe, so a reset
  // that stopped short above keeps the window. The face / fingerprint entry too (the DEK goes with the profile).
  ForgetGrace();
  if (secrets_) {
    secrets_->DisableBiometric();
  }

  std::error_code ec;
  std::filesystem::remove_all(profile_dir, ec);
  if (ec) {
    log().error << "remove_all(" << profile_dir << "): " << ec.message();
    return AppError::Storage(Err::Storage::Failed, "Failed to delete profile data: " + ec.message());
  }

  // A new profile (a new id) takes the old one's place for this backend (profile-model PM003): nothing rewrites a
  // manifest, and nothing is left for another build to claim. Stopping between the removal above and this leaves the
  // backend's pointer at a folder that is gone: the next start makes the new profile then.
  ProfileRegistry& registry = store_.Mutable().profile_registry;
  if (auto replaced = registry.ReplaceActiveProfile(); !replaced) {
    return AppError::Storage(Err::Storage::Failed, "Failed to make a new profile: " + replaced.error().message);
  }
  const std::string new_profile_dir = registry.ActiveProfileDataDir();
  store_.Mutable().profile_data_dir = new_profile_dir;
  store_.Mutable().backend_data_dir =
      (std::filesystem::path(new_profile_dir) / "backends" / registry.ActiveBackendId()).string();
  log().info << "New profile " << registry.ActiveProfileId() << " for backend " << registry.ActiveBackendId();
  AppPaths::EnsureDirs(new_profile_dir);

  if (auto secrets = secrets_->Initialize(new_profile_dir); !secrets) {
    return secrets.error();
  }
  AttachGrace();
  AttachBiometric();
  secrets_->RegisterDekConsumer(config_secrets_.get()); // Shutdown above dropped every consumer
  secrets_->RegisterDekConsumer(operator_keys_.get());

  // The new profile has no registered identity: no mesh, no mesh directory, until an account is made or brought here.
  product_->MeshPart().SetMeshAllowed(false);
  product_->SetLanDiscoveryEnabled(false); // the old profile's switch goes with it; the next unlock reads the new one
  if (auto hub = product_->OpenProfile(HubSettingsFor(config, new_profile_dir), new_profile_dir); !hub) {
    return hub.error();
  }
  WireHubCallbacks();

  if (auto prefs = store_.ReloadProfilePrefs(); !prefs) {
    return prefs.error();
  }
  // The old profile's own service choices (services.json) went with it: the config runs on the backend's again.
  if (auto reloaded = store_.ReloadConfig(); !reloaded) {
    return reloaded.error();
  }

  // The old account's pending first sync is gone with its preferences: a new account starts with none.
  // Timers armed for the old account (the 60-second "still syncing", a retry) are stale from here on.
  account_sync_.ResetForNewProfile();
  account_sync_retries_ = 0;
  ApplyAccountSyncView();
  chat_->OnProfileDataReset();
  contacts_->Refresh();
  // A clean slate behind the first-run page, as a fresh install's first frame has it: the home tab with nothing open
  // over it, and nothing of the old account on the Me card (the lists read the empty stores above).
  // The old account's Me card, open contact and unsaved edits go first, so leaving the Me tab below flushes nothing of
  // them into the new profile (the desktop's name field is edited in place).
  settings_->OnProfileReset();
  contacts_->OnProfileReset();
  shell_->SelectNavTab(NavTab::Home);
  shell_->ClearTabContext();
  shell_->CloseAllLayers();
  RefreshWindowTitle(); // no account any more: plain PP until the new one has a name
  if (account_gate_) {
    account_gate_->CloseCard();
    account_gate_->Refresh(); // nothing decided until the new vault is open: the pages wait
  }
  // No account any more: the "I'm new / I already have an account" page comes up now, over every screen the old account
  // left, as on a fresh install's first frame — not at the next relaunch or the next action that needs messaging (that
  // decision, BeginDeferredUnlockAfterFirstPresent, runs once per process).
  unlock_gate_->EnsureUnlocked(nullptr);
  return {};
}

void Application::WireBackgroundRefresh() {
  if (!BackgroundRefresh::Available()) {
    return; // not iOS, or the system refused the task handler at launch (the platform logged it)
  }
  BackgroundRefreshPorts ports;
  ports.now = []() { return BackgroundRefreshPorts::Clock::now(); };
  ports.messaging_ready = []() { return InboxArrivals::Instance().MessagingReady(); };
  ports.request_wake_sync = []() { BackgroundSyncScheduler::Instance().RequestWakeSync(); };
  ports.keep_awake = [](const std::chrono::milliseconds window) { AppLifecycle::OpenWakeWindow(window); };
  ports.run_on_ui_after = [](const std::chrono::milliseconds delay, std::function<void()> fn) {
    AppRuntime::ScheduleCoordinatorOneShot(delay,
                                           [fn = std::move(fn)]() mutable { AppRuntime::PostUI(std::move(fn)); });
  };
  ports.run_on_ui = [](std::function<void()> fn) { AppRuntime::PostUI(std::move(fn)); };
  ports.add_arrival_listener = [](std::function<void()> fn) {
    return InboxArrivals::Instance().AddListener(std::move(fn));
  };
  ports.remove_arrival_listener = [](const uint64_t id) { InboxArrivals::Instance().RemoveListener(id); };
  ports.finish = [](const uint64_t task, const bool success) { BackgroundRefresh::Finish(task, success); };
  // An account here: its vault exists (made at the account's first unlock, gone with a reset).
  ports.has_account = [this]() { return secrets_ && secrets_->IsInitialized() && secrets_->HasVault(); };
  ports.submit = [](const std::chrono::seconds earliest) { return BackgroundRefresh::Submit(earliest); };
  ports.log_line = [](const std::string& line) {
    static logging::Logger refresh_log = logging::getLogger("BackgroundRefresh");
    refresh_log.info << line;
  };
  bg_refresh_ = std::make_shared<BackgroundRefreshTasks>(std::move(ports));
  const std::weak_ptr<BackgroundRefreshTasks> weak = bg_refresh_;
  // The system's threads; a task begun before this (a launch into the background) is handed over now.
  BackgroundRefresh::SetHandlers(
      [weak](const uint64_t task) {
        if (auto tasks = weak.lock()) {
          tasks->OnBegin(task);
        } else {
          BackgroundRefresh::Finish(task, false);
        }
      },
      [weak](const uint64_t task) {
        if (auto tasks = weak.lock()) {
          tasks->OnExpired(task);
        } else {
          BackgroundRefresh::Finish(task, false);
        }
      });
  // The next one is asked for on a real entry into the background when none of ours is waiting (and after each run).
  bg_refresh_background_listener_ = PlatformLifecycleEvents::AddEnteredBackgroundListener([this]() {
    if (bg_refresh_) {
      bg_refresh_->OnEnteredBackground();
    }
  });
}

void Application::SyncChatsReceiving() {
  if (shell_) {
    shell_->SetChatsReceiving(chats_receiving_.Receiving()); // shown only on the online line (ShellHost)
  }
}

void Application::RefreshWindowTitle() {
  if (!shell_) {
    return;
  }
  std::string nickname;
  if (messaging_facade_ && messaging_facade_->IsInitialized() && messaging_facade_->IsMessagingReady()) {
    const ProfileIdentityView view = messaging_facade_->LoadProfileIdentityView();
    if (view.ready) {
      nickname = view.nickname;
    }
  }
  shell_->SetWindowTitle(WindowTitleFor(Tr("app.name"), nickname));
}

Roe<void> Application::ResetChatData() {
  const BootstrapResult& bootstrap = store_.Snapshot();
  const std::string profile_dir = bootstrap.profile_data_dir;
  const AppConfig config = bootstrap.config;

  if (profile_dir.empty()) {
    return AppError::Storage(Err::Storage::Unavailable, "Profile path unavailable");
  }

  const std::string chats_dir = SqliteThreadsRoot(profile_dir);
  log().info << "Resetting chat data at " << chats_dir;

  // Public sessions outlive a chat reset (SessionsAChatResetKeeps, D014, #378).
  std::vector<PeerSessionRecord> kept_sessions;
  if (messaging_ && messaging_->IsInitialized()) {
    if (IPeerSessionStore* psk = messaging_->PeerSessions()) {
      if (auto listed = psk->List()) {
        kept_sessions = SessionsAChatResetKeeps(std::move(*listed));
      } else {
        log().warning << "chat reset: public sessions not kept: " << listed.error().message;
      }
    }
  }

  if (auto stopped = StopMessagingForReset(/*with_secrets=*/false); !stopped) {
    return stopped.error();
  }

  // profile.db (catalog, outbox, peer sessions, group rosters) and one thread.db per chat; the
  // account (identity.enc, vault.bin), contacts.json and the preferences live beside threads/.
  std::error_code ec;
  std::filesystem::remove_all(chats_dir, ec);
  if (ec) {
    log().error << "remove_all(" << chats_dir << "): " << ec.message();
    return AppError::Storage(Err::Storage::Failed, "Failed to delete chat data: " + ec.message());
  }

  if (auto hub = product_->OpenProfile(HubSettingsFor(config, profile_dir), profile_dir); !hub) {
    return hub.error();
  }
  WireHubCallbacks();

  chat_->OnProfileDataReset();
  contacts_->Refresh();
  // The vault is still open: bring messaging back now rather than at the next send — then put the kept
  // sessions back (the stores encrypt them under the DEK they get at unlock), each pair marked to restart.
  unlock_gate_->EnsureUnlocked([this, kept = std::move(kept_sessions)](const bool unlocked) {
    IPeerSessionStore* psk = messaging_ ? messaging_->PeerSessions() : nullptr;
    if (!unlocked || !psk) {
      return;
    }
    for (const PeerSessionRecord& record : kept) {
      if (auto saved = psk->Save(record); !saved) {
        log().warning << "chat reset: a public session not kept: " << saved.error().message;
      }
    }
  });
  return {};
}

void Application::OfferChatStoreRecovery(const ChatStoreRecoveryPrompt& prompt) {
  if (chat_store_recovery_up_) {
    return; // already asking
  }
  chat_store_recovery_up_ = true;
  log().warning << "Chat store needs recovery: " << prompt.title_key;
  ShowChatStoreRecovery(
      prompt,
      [this]() {
        chat_store_recovery_up_ = false;
        // Reset chats as Me → Storage does; start-up then goes on (the hub comes back with a fresh chat store).
        if (auto reset = ResetChatData(); !reset) {
          UserFeedback::Fail(FailWithError(reset.error()));
          return;
        }
        UserFeedback::Ok(Tr("settings.storage.chats_reset"));
      },
      // Declined: the next unlock attempt (any send or open of a chat) asks again.
      [this]() { chat_store_recovery_up_ = false; });
}

Roe<void> Application::StopMessagingForReset(const bool with_secrets) {
  // AI turns run on threads of their own, which the runtime's quiesce does not wait for, and read the thread store.
  if (agent_sessions_ && !agent_sessions_->StopTurnsAndWait(kProfileResetQuiesceBudget)) {
    return AppError::Storage(Err::Storage::Unavailable, "Background work is still running — try again");
  }
  qr_scan_->Close();
  avatar_crop_->Close();
  picture_viewer_->Close(); // a profile photo or a chat picture on screen
  qr_full_->Close();        // a link code on screen is not kept across a profile reset or a sign-out
  if (product_) {
    product_->RequestShutdown(); // the session: messaging's flag, its participants unblocked, the mesh stopping
  }
  // Same teardown quiesce as quit, but the process lives on: reopen before re-initializing.
  if (!AppRuntime::QuiesceForTeardown(kProfileResetQuiesceBudget)) {
    AppRuntime::ReopenAfterTeardown();
    if (product_) {
      product_->CancelShutdownRequest(); // nothing was freed
    }
    return AppError::Storage(Err::Storage::Unavailable, "Background work is still running — try again");
  }
  InboxArrivals::Instance().SetMessagingReady(false); // set again at the next messaging-ready
  chats_receiving_.MessagingStopped();
  SyncChatsReceiving();
  if (with_secrets) {
    ShutdownMessaging();
  } else if (messaging_ && messaging_->IsInitialized()) {
    StartupPhase phase("Shutdown::ConversationsHub");
    product_->CloseProfile(); // the hub's Shutdown, then the profile's stores close (before the chats' files go)
  }
  // Torn down for good: a registration reply the teardown dropped never comes, so what waited for it lets go now (the
  // update button, the renewal slot), whether or not the re-initialization below succeeds.
  if (settings_) {
    settings_->OnMessagingTornDown();
  }
  if (chat_) {
    chat_->OnMessagingTornDownForRegistration();
  }
  // The data is gone (both variants): the new inbox starts empty and its first Refresh() sends the true value.
  // Not in ShutdownMessaging: a normal quit keeps the icon number while the messages are still unread.
  if (badges_) {
    badges_->ClearAppBadge();
  }
  AppRuntime::ReopenAfterTeardown();
  return {};
}

int Application::GraceMinutes() const {
  // merged from kenneth/pin-grace-settings: Me → Security's choice (0 / 5 / 15 / 60 / -1 = always, default 15).
  return store_.IsInitialized() ? store_.Snapshot().profile_prefs.unlock_grace_minutes : 0;
}

void Application::AttachGrace() {
  if (!secrets_ || !secrets_->IsInitialized()) {
    return;
  }
  secrets_->AttachGrace(
      std::make_unique<GraceUnlock>(OsSecureBlobStore(), secrets_->ProfileDataDir(), secrets_->ProfileId()),
      &os::GraceClockNow);
}

void Application::AttachBiometric() {
  if (!secrets_ || !secrets_->IsInitialized()) {
    return;
  }
  secrets_->AttachBiometric(
      std::make_unique<BiometricUnlock>(OsSecureBlobStore(), secrets_->ProfileDataDir(), secrets_->ProfileId()));
}

std::string Application::BiometricKind() const {
  if (!secrets_ || !secrets_->IsInitialized() || !secrets_->BiometricSupported()) {
    return {};
  }
  switch (os::BiometryKind()) {
    case os::Biometry::Face:
      return "face";
    case os::Biometry::Touch:
      return "touch";
    case os::Biometry::Fingerprint:
      return "fingerprint";
    case os::Biometry::None:
      break;
  }
  return {};
}

void Application::TouchGrace() {
  if (!secrets_ || !secrets_->IsInitialized() || !secrets_->IsUnlocked() || !secrets_->GraceSupported()) {
    return; // a locked vault's entry is the gate's to read (an expired one must not be renewed)
  }
  const int minutes = GraceMinutes();
  if (!GraceIsOn(minutes) || GraceIsAlways(minutes)) { // off, or "until restart": nothing to touch
    return; // off, or "Always" (kUnlockGraceAlways): that entry never runs out, nothing to extend
  }
  if (auto touched = secrets_->TouchGrace(minutes); !touched) {
    log().warning << "Grace window not extended: " << touched.error().message;
    DiagLine("unlock.grace").Add("result", "write_failed").Fail("error", touched.error()).Emit();
  }
}

void Application::StartGraceTimer() {
  if (grace_timer_ != 0 || !secrets_ || !secrets_->GraceSupported() || !GraceIsOn(GraceMinutes()) ||
      GraceIsAlways(GraceMinutes())) {
    return; // the window's length is read at each tick (TouchGrace): 0 extends nothing, "Always" needs no ticks
  }
  // A kill without a background event may cost up to one interval of the window, so the interval stays at most half
  // the window chosen (5 → 2 minutes) and at most 5 minutes (15 / 60): no keychain write every minute for nothing.
  const int every_minutes = std::clamp(GraceMinutes() / 2, 1, 5);
  grace_timer_ = AppRuntime::ScheduleCoordinatorRepeating(std::chrono::minutes(every_minutes), [this]() {
    AppRuntime::PostUI([this]() {
      if (grace_timer_ != 0 && AppLifecycle::IsForeground()) {
        TouchGrace();
      }
    });
  });
}

void Application::ApplyAccountNetworkGates(const bool registered) {
  if (product_) {
    // The user's "connect directly on the same Wi-Fi" switch is read here, where every path that makes messaging
    // ready ends up (the PIN page, the silent start, a startup unlock by --pin / PP_PIN / the UI demo, a
    // reset). LAN discovery (the first multicast use raises iOS's local-network alert) opens only for a registered
    // account whose switch is on; both calls are idempotent.
    product_->SetLanDiscoveryEnabled(store_.IsInitialized() && store_.Snapshot().profile_prefs.lan_discovery_enabled);
    product_->ApplyAccountNetworkGates(registered);
  }
}

void Application::OnPinModeChanged(const bool is_default) {
  // The default PIN gets VoIP/CallKit calls, a custom one alerts (P020): bind the matching push devices.
  (void)is_default; // read back from the saved preference by SyncPushDevices
  // An identity that is not registered has no push devices to bind (and no relay to bind them at): registering does it
  // (AfterRegistration).
  const std::optional<LocalIdentity> identity = messaging_facade_ ? messaging_facade_->GetIdentity() : std::nullopt;
  if (chat_ && identity && identity->registered) {
    chat_->SyncPushDevices();
  }
}

void Application::StoreCarriedGuestKey() {
  if (!carried_guest_key_) {
    return;
  }
  const SecretText key = std::move(*carried_guest_key_);
  carried_guest_key_.reset(); // once: a restore or link (a registered identity) just drops it
  if (!messaging_facade_) {
    return;
  }
  ConversationsFacade& facade = *messaging_facade_;
  const std::optional<LocalIdentity> identity = facade.GetIdentity();
  if (!CarriedKeyFitsIdentity(identity)) {
    return;
  }
  const BackendLlmKeyStore store{
      .get = [&facade]() { return facade.GetIdentity(); },
      .modify = [&facade](const std::function<bool(LocalIdentity&)>& change) -> Roe<void> {
        if (auto changed = facade.ModifyLocalIdentity(change); !changed) {
          return changed.error();
        }
        return {};
      },
  };
  if (auto stored = StoreBackendGuestKeyIfNone(store, key, identity->account_id); !stored) {
    log().warning << "The AI key kept across the reset was not stored" << " (category " << stored.error().category
                  << ", code " << stored.error().code << ")";
  } else {
    log().info << "The AI key was kept across the reset";
  }
}

void Application::RefreshAccountState() {
  if (!messaging_facade_ || !messaging_ || !messaging_->IsMessagingReady()) {
    return;
  }
  // The one place the account's state follows messaging: every path that makes messaging ready (the PIN page, the
  // silent first start, a dev / bootstrap unlock, a reset, "reset chats") comes through here. All idempotent.
  if (const std::optional<LocalIdentity> identity = messaging_facade_->GetIdentity()) {
    ApplyAccountNetworkGates(identity->registered);
    if (identity->registered && onboarding_) {
      onboarding_->MarkDoneIfRegistered(); // an account that exists needs no wizard
    }
  }
  if (account_gate_) {
    account_gate_->Refresh();
  }
}

void Application::AfterRegistration() {
  // The one step every successful registration runs, whichever path made it (the name page, Me → Profile, the AI's
  // register_user): setup is done, the network starts for the account in this process (the mesh, the inbox polls), the
  // push devices bind, the pages read the new state.
  if (onboarding_) {
    onboarding_->MarkDoneIfRegistered();
  }
  ApplyAccountNetworkGates(true);
  if (chat_) {
    chat_->SyncPushDevices();
  }
  if (account_gate_) {
    account_gate_->Refresh();
  }
}

void Application::StopGraceTimer() {
  if (grace_timer_ == 0) {
    return;
  }
  AppRuntime::CancelCoordinatorTimer(grace_timer_);
  grace_timer_ = 0;
}

void Application::ForgetGrace() {
  StopGraceTimer();
  if (secrets_) {
    secrets_->ForgetGrace();
  }
}

std::string Application::AssetsPath(const std::string& relative) {
  return IAssetLocator::Instance().Resolve(relative);
}

bool Application::InitializeUiHost(const char* window_title, int window_width, int window_height,
                                   const BootstrapResult& bootstrap, ui::Context*& context) {
  AppRuntime::InitializeUI();
  // A blocking HTTP request on the UI thread holds every frame until it is answered: leave a net.ui_block line.
  HttpClient::SetUiThreadProbe([] { return AppRuntime::CurrentlyOnUI(); });

  if (![&] {
        StartupPhase phase("Backend::Initialize");
        return Backend::Initialize(window_title, window_width, window_height, true, !Platform::IsMobile());
      }()) {
    log().error << "Backend::Initialize failed (SDL/OpenGL window could not be created)";
    return false;
  }
  // PostUI must imply RequestForceFrame: skip idle wait and Present soon (THREADING.md
  // UI delivery). WakeEventLoop alone is not enough on platforms where WaitEventTimeout lied.
  AppRuntime::SetUIWakeCallback([]() { Backend::RequestForceFrame(); });

#if UI_SDL_VERSION_MAJOR >= 3
  if (!Platform::IsMobile()) {
    if (auto* window = Backend::GetWindow()) {
      if (!SetWindowIconFromAsset(window, kAppIconAsset)) {
        log().warning << "Failed to load window icon from " << kAppIconAsset;
      }
    }
  }
#endif

  ui::SetSystemInterface(Backend::GetSystemInterface());
  ui::SetRenderInterface(Backend::GetRenderInterface());

  if (ui::FileInterface* packaged_files = PlatformHooks::PackagedFileInterface()) {
    ui::SetFileInterface(packaged_files);
  }

  harfbuzz_font_engine_ = std::make_unique<FontEngineInterfaceHarfBuzz>();
  harfbuzz_font_engine_->RegisterLanguage("en", "Latn", TextFlowDirection::LeftToRight);
  harfbuzz_font_engine_->RegisterLanguage("zh-Hans", "Hans", TextFlowDirection::LeftToRight);
  harfbuzz_font_engine_->RegisterLanguage("zh-Hant", "Hant", TextFlowDirection::LeftToRight);
  harfbuzz_font_engine_->RegisterLanguage("ja", "Jpan", TextFlowDirection::LeftToRight);
  harfbuzz_font_engine_->RegisterLanguage("ko", "Kore", TextFlowDirection::LeftToRight);
  ui::SetFontEngineInterface(harfbuzz_font_engine_.get());

  if (![&] {
        StartupPhase phase("ui::Initialise");
        return ui::Initialise();
      }()) {
    log().error << "ui::Initialise failed";
    Backend::Shutdown();
    return false;
  }
  RegisterCallVideoTileElement();
  RegisterScanPreviewElement();
  RegisterAvatarCropElement();
  RegisterPictureViewerElement();
  RegisterEmojiGridElement();

#ifdef PP_ENABLE_DEBUGGER
  ui::Debugger::Initialise(ui::CreateContext("debugger", ui::Vector2i(0, 0)));
#endif

  const std::string theme_path = AssetsPath(bootstrap.profile_prefs.theme);
  Theme::LoadBase(theme_path);
  {
    StartupPhase phase("LoadFontFace:LatoLatin");
    ui::LoadFontFace(AssetsPath("fonts/LatoLatin-Regular.ttf"));
  }
  {
    // Family "Inter" in four weights (each file's own weight); RCSS opts in with font-family: Inter.
    StartupPhase phase("LoadFontFace:Inter");
    for (const char* file :
         {"fonts/Inter-Regular.ttf", "fonts/Inter-Medium.ttf", "fonts/Inter-SemiBold.ttf", "fonts/Inter-Bold.ttf"}) {
      ui::LoadFontFace(AssetsPath(file));
    }
  }

  {
    StartupPhase phase("Localization::LoadFromAssets");
    // The platform's own network tip for the key capabilities use (common/Localized.h).
    LocalizationService::Instance().SetKeyAlias(kPlatformNetworkHintKey,
                                                std::string(PlatformUserHints::P2pNetworkHintKey()));
    if (auto loaded = LocalizationService::Instance().LoadFromAssets(IPathProvider::Instance().BundleAssetsDir());
        !loaded) {
      log().warning << "Localization catalogs failed to load: " << loaded.error().message;
    }
    // Release 1 ships in English only (temporary, Hongwei 2026-11-25): the UI is English whatever the stored choice or the
    // system language says. The stored preference is left as it is. To bring the choice back, apply
    // bootstrap.profile_prefs.language here again (and in ConfigApplyBridge::OnProfilePrefs, the Appearance page,
    // available_locales below).
    LocalizationService::Instance().SetPreferredLanguage("en");
  }

  context = ui::CreateContext("main", ui::Vector2i(window_width, window_height));
  if (!context) {
    log().error << "ui::CreateContext failed";
    ui::Shutdown();
    Backend::Shutdown();
    return false;
  }

  context->SetTextLoupeRenderCallback(
      [context](ui::TextLoupePhase phase, const ui::TextLoupeState& state, ui::RenderManager&) {
        TextLoupeRenderer::Render(phase, state, static_cast<RenderInterface_GL3&>(*Backend::GetRenderInterface()),
                                  context->GetDensityIndependentPixelRatio());
      });

  Backend::SyncContext(context);

  const AppearanceMode appearance = Theme::ParseAppearance(bootstrap.profile_prefs.appearance);
  Theme::ApplyAppearance(context, appearance);

  SetAppEventHooks(AppEventHooks{
      .on_sync_system_theme = [](ui::Context* ctx) { Theme::SyncSystemTheme(ctx); },
      .on_context_pointer = [](ui::Context* ctx, int x,
                               int y) { return ContextMenuHost::Instance().OnContextPointer(ctx, x, y); },
      .on_drop_hover = [this](std::optional<DropUiPoint> point) { chat_->OnDropHover(point); },
      .on_files_dropped =
          [this](std::vector<std::string> paths, std::optional<DropUiPoint> position) {
            chat_->OnFilesDropped(std::move(paths), position);
          },
  });
  SdlAppEvents::Install();
  InstallStayConnectedService(); // P011: Android's foreground service follows the setting

  ContextMenuHost::Instance().Install(context);
  return true;
}

SettingsToolPorts Application::WireSettings(ui::Context* context) {
  ConversationsFacade& facade = *messaging_facade_;
  SettingsCommands settings_commands;
  settings_commands.load_profile_identity = [&facade]() { return facade.LoadProfileIdentityView(); };
  settings_commands.save_profile_nickname = [this, &facade](const std::string& nickname) {
    auto saved = facade.SaveProfileNickname(nickname);
    if (saved) {
      RefreshWindowTitle();
    }
    return saved;
  };
  settings_commands.pick_profile_icon_image = [](std::function<void(std::vector<std::string> paths)> on_picked) {
    // iOS: a large photo takes seconds to copy out of the library; the pill says so until the crop page is opened
    // (on_picked opens it), and is taken down first so it never sits over that page. Cancelled: no pill, nothing to take down.
    auto preparing_shown = std::make_shared<bool>(false);
    ShowOpenImageFileDialog(
        Backend::GetWindow(),
        [on_picked = std::move(on_picked), preparing_shown](std::vector<std::string> paths) {
          AppRuntime::PostUI([on_picked = std::move(on_picked), preparing_shown, paths = std::move(paths)]() mutable {
            if (*preparing_shown) {
              UserFeedback::DismissToast();
            }
            on_picked(std::move(paths));
          });
        },
        /*include_heic=*/false,
        [preparing_shown](const std::string&) {
          AppRuntime::PostUI([preparing_shown]() {
            *preparing_shown = true;
            UserFeedback::Note(Tr("settings.profile.photo_preparing"));
          });
        });
  };
  settings_commands.open_avatar_crop = [this](std::shared_ptr<PickedFileLease> file, AvatarCropCommit commit) {
    avatar_crop_->Open(std::move(file), std::move(commit));
  };
  settings_commands.open_profile_photo = [this](const std::string& path, const std::string& name) {
    picture_viewer_->OpenPhoto(path, name);
  };
  settings_commands.upload_profile_icon_file = [&facade](const std::string& path,
                                                         std::optional<ProfileIconCrop> crop) -> Roe<void> {
    // The image is the app's to decode and size; the hub uploads what comes out.
    auto encoded = PrepareProfileIconFromFile(path, 512u * 1024u, 512, std::nullopt, crop);
    if (!encoded) {
      return encoded.error();
    }
    PreparedProfileIcon prepared;
    prepared.bytes = std::move(encoded->bytes);
    prepared.content_type = std::move(encoded->content_type);
    prepared.kind = std::move(encoded->kind);
    prepared.file_extension = std::move(encoded->file_extension);
    return facade.UploadProfileIcon(prepared);
  };
  settings_commands.clear_profile_icon = [&facade]() { return facade.ClearProfileIcon(); };
  settings_commands.plan_relay_quota_recovery = [&facade](const Error& quota_error) {
    return facade.PlanRelayQuotaRecovery(quota_error);
  };
  settings_commands.delete_relay_file = [&facade](const std::string& blob_id) {
    return facade.DeleteRelayFileById(blob_id);
  };
  // Me → Storage works on the hub's content store: open from messaging's Initialize to its teardown.
  const auto content_store = [this]() -> std::shared_ptr<CasStore> {
    return messaging_ != nullptr ? messaging_->Content() : nullptr;
  };
  settings_commands.list_cas_library = [content_store](std::string filter) -> Roe<std::vector<CasLibraryItemView>> {
    const auto content = content_store();
    if (!content) {
      return Error("Messaging is not ready");
    }
    return ListCasLibraryForSettings(*content, std::move(filter));
  };
  settings_commands.share_cas_publicly = [this, content_store](const std::string& private_content_id_hex) -> Roe<void> {
    const auto content = content_store();
    if (!content) {
      return Error("Messaging is not ready");
    }
    if (!secrets_ || !secrets_->IsUnlocked()) {
      return Error("Unlock your profile to share publicly");
    }
    DataKeyVault* vault = secrets_->Vault();
    if (vault == nullptr) {
      return Error("Vault unavailable");
    }
    auto dek = vault->Dek();
    if (!dek) {
      return dek.error();
    }
    return ShareCasPubliclyForSettings(*content, *dek, private_content_id_hex);
  };
  settings_commands.unpublish_cas = [content_store](const std::string& public_content_id_hex) -> Roe<void> {
    const auto content = content_store();
    if (!content) {
      return Error("Messaging is not ready");
    }
    return UnpublishCasForSettings(*content, public_content_id_hex);
  };

  settings_commands.fetch_cas_public_tip = [this](const std::string& tip, const std::string& peer_account_id,
                                                  std::function<void(Roe<void>)> on_done) {
    if (!secrets_ || !secrets_->IsInitialized()) {
      on_done(Error("Profile secrets are not ready"));
      return;
    }
    if (!messaging_ || !messaging_->IsInitialized()) {
      on_done(Error("Messaging is not ready"));
      return;
    }
    auto* blob = messaging_->MeshMessaging().PeerBlobClient();
    if (blob == nullptr) {
      on_done(Error("Peer blob client is not available"));
      return;
    }
    auto local = messaging_->Identity().Get();
    if (!local) {
      on_done(local.error());
      return;
    }
    // The fetch rides the mesh (never parks UI); its answer comes back to UI.
    FetchCasPublicTipForSettingsAsync(messaging_->Content(), *blob, local->account_id, tip, peer_account_id,
                                      [on_done = std::move(on_done)](Roe<void> fetched) {
                                        AppRuntime::PostUI([on_done, fetched]() { on_done(fetched); });
                                      });
  };
  // The two requests run on a worker; what reads or writes the hub and the UI's state (Begin, Finish, the agent config)
  // stays on the UI thread. `done` always comes back unless a teardown drops the worker task (the settings page's
  // OnMessagingTornDown covers that).
  settings_commands.register_identity = [this, &facade](const RegisterIdentityArgs& args,
                                                        std::function<void(Roe<void>)> done) {
    auto job = facade.BeginRegistration(args.nickname);
    if (!job) {
      done(job.error());
      return;
    }
    const std::string account_id = job->account_id;
    auto work = [job = std::move(*job)]() -> Roe<RegistrationResult> {
      try {
        return ConversationsFacade::RunRegistration(job);
      } catch (const std::exception& e) {
        return Error(std::string("Registration threw: ") + e.what());
      } catch (...) {
        return Error("Registration threw");
      }
    };
    auto reply = [this, &facade, account_id, done = std::move(done)](Roe<RegistrationResult> result) {
      Roe<void> finished = result ? facade.FinishRegistration(*result, account_id) : Roe<void>(result.error());
      if (finished && chat_) {
        chat_->ReloadAgentConfig();
      }
      if (finished) {
        AfterRegistration(); // Me → Profile's "register" / renew: the same step as the name page
      }
      done(std::move(finished));
    };
    AppRuntime::PostWorkerAndReplyOnUI<Roe<RegistrationResult>>(WorkerLane::Normal, std::move(work), std::move(reply));
  };
  settings_commands.rotate_brief_llm_key = [&token = product_->BriefLlmToken()]() {
    return token.Renew(); // the assistant takes the new token (BriefLlmTokenRenewal::SetOnRenewed)
  };
  settings_commands.clear_undelivered_older_than = [&facade](int days) -> Roe<void> {
    if (!facade.IsInitialized() || !facade.IsMessagingReady()) {
      return Error("Messaging is not ready");
    }
    if (auto cleared = facade.ClearUndeliveredOlderThan(days); !cleared) {
      return cleared.error();
    }
    return {};
  };
  settings_commands.run_reachability_probe = [&facade](bool try_upnp) { facade.RunReachabilityProbe(try_upnp); };
  settings_commands.try_upnp_port_mapping = [&facade]() { facade.TryUpnpPortMapping(); };
  settings_commands.reset_active_profile = [this]() { return ResetActiveProfile(); };
  // Me -> Advanced -> "Connect directly on the same Wi-Fi": saved now, and LAN discovery opens or closes at once (the
  // system's local-network prompt appears because the user asked for it). Only a registered account can turn it on
  // (the row is greyed otherwise), so a stored "on" always comes from a registered user. False: nothing was applied
  // (not saved, or not registered) and the switch stays as it was.
  settings_commands.set_lan_discovery = [this](const bool enabled) -> bool {
    if (!store_.IsInitialized()) {
      return false;
    }
    if (enabled) {
      const std::optional<LocalIdentity> identity = messaging_facade_ ? messaging_facade_->GetIdentity() : std::nullopt;
      if (!identity || !identity->registered) {
        return false;
      }
    }
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    if (prefs.lan_discovery_enabled != enabled) {
      prefs.lan_discovery_enabled = enabled;
      prefs.schema_version = ProfilePreferences::kSchemaVersion;
      if (auto saved = store_.SaveProfilePrefs(prefs); !saved) {
        log().warning << "The same-Wi-Fi switch was not saved (category " << saved.error().category << ", code "
                      << saved.error().code << ")";
        return false;
      }
    }
    log().info << "The same-Wi-Fi switch turned " << (enabled ? "on" : "off");
    if (product_) {
      product_->SetLanDiscoveryEnabled(enabled);
    }
    return true;
  };
  // iOS asks the system for its Local Network permission (the switch falls back to off when it is refused); elsewhere
  // the answer is always "granted".
  settings_commands.probe_local_network = [](std::function<void(LocalNetworkAccess)> done) {
    ProbeLocalNetworkAccess(std::move(done));
  };
  settings_commands.open_app_settings = []() { return OpenAppSettingsPage(); };
  settings_commands.set_backend_switch_pending = [&facade](const bool pending) {
    facade.SetBackendSwitchPending(pending);
  };
  settings_commands.reset_chat_data = [this]() { return ResetChatData(); };
  settings_commands.language_display_label = [](const std::string& pref) {
    return LocalizationService::Instance().LanguageDisplayLabel(pref);
  };
  // Release 1 ships in English only (temporary, Hongwei 2026-11-25): the AI's list_locales / set_language offer English alone.
  settings_commands.available_locales = []() {
    std::vector<LocaleInfo> english;
    for (const LocaleInfo& info : LocalizationService::Instance().AvailableLocales()) {
      if (info.tag == "en") {
        english.push_back(info);
      }
    }
    return english;
  };
  settings_commands.apply_appearance = [](const std::string& appearance_pref) {
    // Settings tools run on the worker pool; RmlUi theme activation is UI-thread only.
    AppRuntime::PostUI([appearance_pref]() {
      if (auto* ctx = ui::GetContext("main")) {
        Theme::ApplyAppearance(ctx, Theme::ParseAppearance(appearance_pref));
      }
    });
  };
  settings_commands.session_store = [this]() -> SessionStore& { return store_; };
  settings_commands.reload_from_disk = [this]() { return store_.ReloadFromDisk(); };
  settings_commands.messaging_ready = [&facade]() { return facade.IsInitialized() && facade.IsMessagingReady(); };
  settings_commands.mesh_ready = [&facade]() { return facade.IsInitialized() && facade.IsMeshReady(); };
  settings_commands.last_mesh_error = [&facade]() -> std::string {
    if (!facade.IsInitialized()) {
      return {};
    }
    return facade.LastMeshError();
  };
  settings_commands.amp_listen_multiaddr = [&facade]() -> std::string {
    if (!facade.IsInitialized()) {
      return {};
    }
    // What the mesh advertises (pp-specs mesh-node-boundary MB002): the configured addresses, then the usable observed
    // ones, dial-worthy; never a wildcard bind, so nothing while there is nothing to dial.
    if (const mesh::MeshHost* mesh = facade.Hub().Mesh()) {
      const std::vector<std::string> advertised = mesh->AdvertisedAddresses();
      return advertised.empty() ? std::string() : advertised.front();
    }
    return {};
  };
  settings_commands.load_reachability = [&facade]() {
    SettingsReachabilityView view;
    if (!facade.IsInitialized()) {
      return view;
    }
    const mesh::ReachabilitySnapshot snap = facade.Reachability();
    switch (snap.status) {
      case mesh::ReachabilityStatus::Checking:
        view.status = SettingsReachabilityView::Status::Checking;
        break;
      case mesh::ReachabilityStatus::Reachable:
        view.status = SettingsReachabilityView::Status::Reachable;
        break;
      case mesh::ReachabilityStatus::OutboundOnly:
        view.status = SettingsReachabilityView::Status::OutboundOnly;
        break;
      case mesh::ReachabilityStatus::Blocked:
        view.status = SettingsReachabilityView::Status::Blocked;
        break;
      case mesh::ReachabilityStatus::Unknown:
      default:
        view.status = SettingsReachabilityView::Status::Unknown;
        break;
    }
    view.has_global_ipv6 = snap.signals.has_global_ipv6;
    view.dial_back_ok = snap.signals.dial_back_ok;
    view.upnp_mapped = snap.signals.upnp_mapped;
    view.help_kind = mesh::ReachabilityHelpKey(snap.status);
    return view;
  };
  settings_commands.load_pin_protection = [this]() {
    PinProtectionView view;
    ProfileSecretsEngine& secrets = *secrets_;
    view.ready = secrets.IsInitialized() && secrets.HasVault();
    view.unlocked = view.ready && secrets.IsUnlocked();
    return view;
  };
  settings_commands.change_pin = [this](const SecretText& current_pin, const SecretText& new_pin) -> Roe<void> {
    if (secrets_->Vault() == nullptr) {
      return AppError::Pin(Err::Pin::VaultUnavailable, "Vault unavailable");
    }
    // The engine's ChangePin forgets the PIN grace window on success: the next cold start asks for the new PIN.
    if (auto changed = secrets_->ChangePin(current_pin.Reveal(), new_pin.Reveal()); !changed) {
      return changed.error();
    }
    StopGraceTimer();
    return {};
  };
  settings_commands.on_pin_mode_changed = [this](const bool is_default) { OnPinModeChanged(is_default); };
  // Linking a device (multi-device M027): the new device's code read here, its digits checked, the reply sealed.
  settings_commands.link_offer_code = [&facade](const std::string& offer) { return facade.LinkOfferCode(offer); };
  settings_commands.seal_link_reply = [&facade](const std::string& offer) -> Roe<std::vector<uint8_t>> {
    return facade.SealLinkReply(offer);
  };
  settings_commands.scan_link_offer = [this](std::function<void(std::string)> done) {
    qr_scan_->Open(std::move(done)); // the in-app scan (SCANNING.md): binary, as the code shows it
  };
  settings_commands.can_scan_link_offer = [this]() { return qr_scan_->CanScan(); };
  settings_commands.open_qr_full = [this](const std::string& svg, const std::string& digits,
                                          std::function<void()> on_closed) {
    qr_full_->Open(svg, digits, std::move(on_closed), QrFullController::Owner::Settings);
  };
  settings_commands.close_qr_full = [this]() { qr_full_->Close(QrFullController::Owner::Settings); };
  // merged from kenneth/pin-grace-settings: Me → Security's "PIN again after" row (PIN grace window, at-rest A013).
  settings_commands.grace_supported = [this]() { return secrets_->GraceSupported(); };
  settings_commands.set_grace_minutes = [this](const int minutes) {
    if (minutes == 0) {
      ForgetGrace(); // both pieces and the foreground timer
      return;
    }
    // The new length at once (a 15-minute window becomes 5), and an entry when none existed yet ("Until restart"
    // chosen after "Immediately"), written from the unlocked vault.
    if (secrets_->IsUnlocked()) {
      if (auto touched = secrets_->ApplyGraceWindow(minutes); !touched) {
        log().warning << "Grace window not changed: " << touched.error().message;
        DiagLine("unlock.grace").Add("result", "write_failed").Fail("error", touched.error()).Emit();
      }
    }
    if (AppLifecycle::IsForeground()) {
      StopGraceTimer();  // its interval follows the window's length
      StartGraceTimer(); // kept running, or back after "Immediately"; not started for "Always"
    }
  };
  // Face / fingerprint unlock (at-rest A014): Me → Security's switch. Enabling runs Argon2 (the caller is a worker).
  settings_commands.biometric_kind = [this]() { return BiometricKind(); };
  settings_commands.biometric_enabled = [this]() { return secrets_ && secrets_->BiometricEnabled(); };
  settings_commands.enable_biometric = [this](const SecretText& pin) -> Roe<void> {
    if (!secrets_) {
      return AppError::Pin(Err::Pin::VaultUnavailable, "Profile secrets unavailable");
    }
    return secrets_->EnableBiometric(pin.Reveal());
  };
  settings_commands.disable_biometric = [this]() {
    if (secrets_) {
      secrets_->DisableBiometric();
    }
  };
  settings_commands.recovery_phrase = [&facade](const SecretText& pin) { return facade.RecoveryPhrase(pin); };
  settings_commands.verify_pin = [this](const SecretText& pin) { return secrets_->VerifyPin(pin.Reveal()); };
  settings_commands.has_recovery_phrase = [&facade]() { return facade.HasRecoveryPhrase(); };
  settings_commands.export_account_copy = [&facade]() { return facade.ExportAccountCopy(); };
  settings_commands.own_devices = [&facade]() -> Roe<OwnDevicesView> {
    auto list = facade.OwnDevices();
    if (!list) {
      return list.error();
    }
    std::vector<std::string> peer_ids;
    peer_ids.reserve(list->devices.size());
    for (const AccountCardDevice& device : list->devices) {
      peer_ids.push_back(device.peer_id);
    }
    std::map<std::string, std::string> names;
    for (const DeviceNameEntry& entry : facade.OwnDeviceNames()) {
      if (!entry.removed) { // a removal tombstone is no name
        names[entry.peer_id] = entry.name;
      }
    }
    const OwnListPending pending = list->recovery == OwnCardRecovery::NotFound  ? OwnListPending::NotFound
                                   : list->recovery == OwnCardRecovery::Getting ? OwnListPending::Getting
                                                                                : OwnListPending::None;
    return OwnDevicesViewFor(peer_ids, list->self_peer_id, list->signed_out, names, StartupSystemDeviceName(), pending);
  };
  settings_commands.start_new_device_list = [&facade]() { return facade.StartNewDeviceList(); };
  settings_commands.watch_own_devices = [&facade](std::function<void()> changed) {
    facade.SetOnOwnDevicesChanged(std::move(changed));
  };
  settings_commands.rename_device = [&facade](const std::string& peer_id, const std::string& name) {
    return facade.RenameOwnDevice(peer_id, name);
  };
  settings_commands.remove_own_device = [&facade](const std::string& peer_id) {
    return facade.RemoveOwnDevice(peer_id);
  };
  settings_commands.make_main_device = [&facade](const std::string& peer_id) { return facade.MakeMainDevice(peer_id); };
  if (!relay_watchers_) {
    relay_watchers_ = std::make_shared<RelayChangeWatchers>();
  }
  WireMyRelaysCommands(settings_commands, facade, relay_watchers_);
  node_claim_ = WireNodeClaimCommand(settings_commands, facade, *operator_keys_);
  settings_commands.choose_relay_invitees = RelayInviteePicker(facade, *people_picker_);
  settings_commands.scan_relay_link = [this](std::function<void(std::string)> done) {
    qr_scan_->Open(std::move(done)); // the in-app scan (SCANNING.md); the page reads the text as a pasted link
  };
  settings_commands.load_support_discovery = [this]() -> std::optional<ClientCompatSupport> {
    return support_discovery_;
  };
  settings_commands.blocked_count = [this]() { return contacts_ ? contacts_->BlockedCount() : 0; };
  settings_commands.open_blocked_people = [this]() {
    if (contacts_) {
      contacts_->OpenBlockedPeople();
    }
  };
  settings_commands.open_document = [this](Document document) {
    if (documents_) {
      documents_->Open(std::move(document));
    }
  };
  // The PP 客服 chat, found or made, not opened: the page under it stays (the settings "?" panel shows it there).
  // PP Support is a person at the relay: nothing is sent, no support thread is made, without an account. The card opens
  // (nothing waits); unknown state waits, as everywhere.
  const auto needs_account = []() {
    AccountGate* gate = AccountGate::Installed();
    return gate != nullptr && gate->OfferCardIfNoAccount();
  };
  const auto ensure_support_thread = [this, &facade]() -> Roe<std::string> {
    if (!AccountRegistered()) {
      return Error("An account is needed to reach PP Support"); // every entry asks for the card first
    }
    if (auto configured = CheckSupportConfigured(support_discovery_); !configured) {
      return configured.error();
    }
    if (!facade.IsInitialized()) {
      return WithSupportWords(Error("Messaging is not ready"));
    }

    const std::string account_id = support_discovery_->account_id;
    // The contact is named in the user's language ("PP 客服" / "PP Support"), not by the server's English display
    // name (Kenneth 2026-11-09); the discovery name is only the fallback when the locale has no title.
    std::string display_name = Tr("support.entry.title");
    if (display_name.empty()) {
      display_name = support_discovery_->display_name;
    }

    auto found = facade.FindContactByIdentity(account_id, mesh::ContactIdKind::Account);
    if (!found) {
      return WithSupportWords(found.error());
    }

    std::string contact_id;
    if (found->has_value()) {
      Contact contact = **found;
      if (ApplySupportTitle(contact, display_name)) {
        auto saved = Conversations().Contacts().Upsert(contact);
        if (!saved) {
          return WithSupportWords(saved.error());
        }
        contact_id = saved->id;
      } else {
        contact_id = (*found)->id;
      }
    } else {
      Contact contact = MakeSupportContact(util::GenerateUuid(), account_id, display_name);
      auto saved = Conversations().Contacts().Upsert(contact);
      if (!saved) {
        return WithSupportWords(saved.error());
      }
      contact_id = saved->id;
    }

    auto threads = facade.ListThreads();
    if (!threads) {
      return WithSupportWords(threads.error());
    }
    if (std::optional<std::string> existing = FindSupportThread(*threads, contact_id)) {
      return *existing;
    }
    // Made the first time. FindOrCreateDirectThread also opens it: the chat open before is put back.
    const std::string open_before = facade.ActiveThreadId();
    auto thread = facade.FindOrCreateDirectThread(contact_id, ThreadChannel::E2ePublic);
    if (!thread) {
      return WithSupportWords(thread.error());
    }
    if (open_before.empty()) {
      facade.ClearActiveThread();
    } else if (open_before != thread->id) {
      (void)facade.OpenThread(open_before);
    }
    return thread->id;
  };
  settings_commands.open_support_chat = [this, &facade, ensure_support_thread,
                                         needs_account](const std::string& prefilled_text) -> Roe<void> {
    if (needs_account()) {
      return {};
    }
    auto thread_id = ensure_support_thread();
    if (!thread_id) {
      return thread_id.error();
    }
    if (auto opened = facade.OpenThread(*thread_id); !opened) {
      return WithSupportWords(opened.error());
    }

    if (chat_) {
      chat_->RouteToHeldChat(*thread_id); // on Chats, in every layout
      chat_->FinalizeThreadDisplay();
      chat_->PrefillDraft(prefilled_text);
    }
    return {};
  };
  settings_commands.ask_support = [this, open = settings_commands.open_support_chat,
                                   needs_account](const std::string& question) -> Roe<void> {
    if (needs_account()) {
      return {}; // the card is up; nothing is typed into whatever chat is open
    }
    if (auto opened = open({}); !opened) {
      return opened;
    }
    if (chat_) {
      chat_->SendTypedText(question);
    }
    return {};
  };
  settings_commands.ask_support_panel = [this, needs_account](const std::string& question) {
    if (needs_account()) {
      return true; // handled: the card
    }
    return chat_ && chat_->AskSupportPanel(question);
  };
  if (chat_) {
    chat_->BindEnsureSupport(ensure_support_thread); // the sheet's PP 客服 mode (a settings "?")
  }
  settings_commands.storage = MakeStorageManagerPorts(facade, [this]() { return store_.Snapshot().profile_data_dir; });
  // Copy ports before BindCommands moves the command bag.
  SettingsToolPorts settings_tool_ports = SettingsToolPortsFromCommands(settings_commands);
  settings_tool_ports.open_support_chat = [open = settings_commands.open_support_chat, needs_account]() {
    return RunOnUiAndWait([open, needs_account]() -> Roe<void> {
      if (needs_account()) {
        return Error("An account is needed to reach PP Support"); // the card is up for the person
      }
      return open({});
    });
  };
  settings_->BindCommands(std::move(settings_commands));
  // SettingsController is constructed before locale catalogs load; rebuild Tr()-backed
  // preference row titles/subtitles (and other localized labels) now that catalogs exist.
  settings_->RefreshLocalizedChrome();
  return settings_tool_ports;
}

void Application::LogCallTapTiming() {
  const uint64_t seq = PendingNotificationTap::Instance().CallTapSeq();
  if (seq == logged_call_tap_seq_.exchange(seq)) {
    return; // not a call tap
  }
  const int64_t now_ms = MsSinceStartup();
  const int64_t first_ms = first_present_ms_.load();
  if (first_ms < 0) {
    log().info << "Call tap recorded before the first frame (" << now_ms << " ms after launch)";
  } else {
    log().info << "Call tap recorded " << (now_ms - first_ms) << " ms after the first frame";
  }
}

void Application::OnNotificationTapRecorded(const uint64_t tap_seq, const bool app_was_shown) {
  PendingNotificationTap& tap = PendingNotificationTap::Instance();
  const auto now = PendingNotificationTap::Clock::now();
  if (tap.PeekCallRoute(now)) {
    shell_->ReleaseTapCover(); // a call alert's tap: its ring is what shows
    return;
  }
  // This tap, still waiting: one the chat already opened for (an inbound message took its hint before this ran) or a
  // later tap's is not held behind a cover nothing would release.
  if (!tap.MessageTapPending(tap_seq, now)) {
    return;
  }
  TapCoverFacts facts;
  facts.message_tap = true;
  facts.app_was_shown = app_was_shown;
  facts.call_shown = shell_->State().call_ring.active || shell_->State().call_in_progress.active;
  facts.os_modal_up = PlatformSystemModalUp(Backend::GetWindow()); // a share sheet, the Files export: the OS owns it
  if (NotificationTapCover::ShouldArm(facts)) {
    shell_->ArmTapCover();
  }
  chat_->RouteSyncedTap(); // its message may have synced already (a wake window, an earlier poll)
}

void Application::WireShellPresenters(const SettingsToolPorts& settings_tool_ports) {
  ConversationsHub& messaging = Conversations();
  ConversationsFacade& facade = *messaging_facade_;
  ShellHost& shell = *shell_;
  const ShellNavigationPorts shell_navigation = MakeShellNavigationPorts(shell);
  const ShellFeedbackPorts shared_feedback = BindSharedShellFeedback(shell);
  settings_->BindShellFeedback(shared_feedback);
  settings_->BindShellNavigation(shell_navigation);

  chat_->BindSessionStore(store_);
  contacts_->BindSessionStore(&store_);

  contacts_->BindShellNavigation(shell_navigation);
  contacts_->BindShellFeedback(shared_feedback);
  // A profile photo (the user's own, a contact's) opens in the picture viewer, as a chat's pictures do.
  contacts_->BindProfilePhotoViewer(
      [this](const std::string& path, const std::string& name) { picture_viewer_->OpenPhoto(path, name); });
  qr_scan_->BindShellNavigation(shell_navigation);
  avatar_crop_->BindShellNavigation(shell_navigation);
  picture_viewer_->BindShellNavigation(shell_navigation);
  // A dialog over the viewer (the "Open in another app" question) gets the fingers, not the picture under it.
  picture_viewer_->BindCovered(shared_feedback.dialog_active);
  picture_viewer_->BindPhotoPorts(ProfilePhotoPorts{
      .post_worker = [](std::function<void()> task) { AppRuntime::PostWorkerNormal(std::move(task)); },
      .post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); },
      .read_file = ReadFileWithin,
      .decode = DecodeViewerPicture,
  });
  qr_full_->BindShellNavigation(shell_navigation);
  qr_scan_->BindShowMyQr([this]() { contacts_->OpenMyQr(); });
  contacts_->BindScanPorts(ScanPorts{
      .scan_qr = [this](QrScanResultCallback done) { qr_scan_->Open(std::move(done)); },
  });
  contacts_->BindAccountPorts(ContactsAccountPorts{
      .load_identity = [&facade]() { return facade.LoadProfileIdentityView(); },
      .own_card_file = [&facade]() { return facade.OwnContactCardFile(); },
      .share_image = PlatformCanShareImage() ? std::function<bool(const std::vector<uint8_t>&, ShareAnchor)>(
                                                   [](const std::vector<uint8_t>& png, const ShareAnchor at) {
                                                     return PlatformShareImage(Backend::GetWindow(), png, at);
                                                   })
                                             : std::function<bool(const std::vector<uint8_t>&, ShareAnchor)>(),
      .save_image_kind = PlatformImageSaveKind(),
      .save_image =
          [](const std::string& name, std::vector<uint8_t> png, std::function<void(ImageSaveResult)> done) {
            PlatformSaveImage(Backend::GetWindow(), name, std::move(png), std::move(done));
          },
  });
  shell.BindScanAction([this]() { contacts_->OnScanQr(); });
  contacts_shell_bridge_->BindApply(MakeShellChromeApplyPorts(shell, "contacts_chrome"));
  contacts_->BindSurfaceNotify(ContactsSurfaceNotifyPorts{
      .push_surface = [this](const ContactsSurfaceSnapshot& snap) { contacts_shell_bridge_->OnSurface(snap); },
  });

  chat_->BindShellNavigation(shell_navigation);
  chat_->BindShellFeedback(shared_feedback);
  settings_->BindShowMyQr([this]() { contacts_->OpenMyQr(); });
  settings_->BindOpenHomeEdit([this]() { chat_->OpenHomeEdit(); });
  // Me → Nodes (node-screens): the count on its row from what Nodes read; the views are UI's models (BindView).
  if (!node_models_) {
    node_models_ = NodeModelsFor([this]() { return nodes_.get(); });
  }
  nodes_.reset();
  nodes_ = std::make_unique<NodesController>(
      NodesCommandsFor(facade, relay_watchers_, node_claim_),
      NodesAppPortsFor(shell_navigation, shared_feedback, facade, *people_picker_, *qr_scan_, *contacts_),
      NodesViewPortsFor(*node_models_, [this](const int count) { settings_->SetSectionBadge("nodes", count); }));
  settings_->BindNodes([this]() { nodes_->Refresh(); }, [this](const std::string& text) { nodes_->OpenAdd(text); });
  chat_->BindOpenSettingsSection([this](const std::string& section_id) { settings_->OpenSection(section_id); });
  // B216: the chats list's reconnect row and alert register through Me → Profile's action; a registration the user
  // asks for never overlaps the automatic renewal (it waits for the one in flight).
  chat_->BindReconnectAccount(
      [this](std::function<void(bool ok)> done) { settings_->ReconnectAccount(std::move(done)); });
  settings_->BindRunWhenRegistrationIdle([this](std::function<void(std::function<void()> release)> run) {
    chat_->RunWhenRegistrationIdle(std::move(run));
  });
  chat_shell_bridge_->BindApply(MakeShellChromeApplyPorts(shell, "chat_chrome"));
  chat_->BindSurfaceNotify(ChatSurfaceNotifyPorts{
      .push_surface = [this](const ChatSurfaceSnapshot& snap) { chat_shell_bridge_->OnSurface(snap); },
  });
  chat_->BindShellSetup(MakeShellSetupPorts(shell));
  chat_->BindDropHint(
      [this](const std::string& text, const std::optional<NameWords>& words) { shell_->SetDropHint(text, words); });
  shell.BindDropHintWake([]() { return SdlAppEvents::MsUntilDropHintHide(); });
  // Settings' timed work (a picked choice page going back) wakes the idle loop; Tick runs it on the Me tab only.
  shell.AddIdleWake([this]() -> std::optional<int64_t> {
    return settings_ && shell_->State().nav_tab == NavTab::Me ? settings_->MsUntilTick() : std::nullopt;
  });
  chat_->BindConversationsFacade(messaging_facade_.get());
  chat_->BindRegisterMessagingTools([this, settings_tool_ports](ToolRegistry& tools) {
    // The tool runs on a worker: the post-registration step is UI-thread work.
    RegisterMessagingTools(tools, *messaging_facade_,
                           [this]() { AppRuntime::PostUI([this]() { AfterRegistration(); }); });
    RegisterSettingsTools(tools, settings_tool_ports);
  });
  MessagingUiPorts messaging_ui;
  messaging_ui.snapshot = [&messaging]() { return ProjectMessagingView(messaging); };
  chat_->BindMessagingUi(std::move(messaging_ui));

  contacts_->BindContactsPorts(MakeMessagingContactsPorts(messaging));
  // The avatar mark of someone who receives on a node: from the cards this device keeps, read through the session (its
  // resolver is there only while the profile is open). One memo per bring-up, so a profile switch starts afresh.
  auto node_users = std::make_shared<NodeUsers>([this](const std::string& account_id) -> std::optional<PeerCardRecord> {
    AccountKeyResolver* account_keys = product_ ? product_->Runtimes().account_keys.get() : nullptr;
    if (account_keys == nullptr) {
      return std::nullopt;
    }
    auto kept = account_keys->Kept(account_id);
    return kept ? std::move(*kept) : std::nullopt;
  });
  const auto uses_node = [node_users](const std::string& account_id) { return node_users->UsesNode(account_id); };
  contacts_->BindNodeUsers(uses_node);
  chat_->BindNodeUsers(uses_node);
  // A failed message's "update their card" is the contact page's refresh (the same hub call).
  chat_->BindRefreshContact(MakeMessagingContactsPorts(messaging).refresh_contact);
  call_->BindCallPorts(MakeCallFunctionalPorts(*call_ui_, messaging, store_.IsInitialized() ? &store_ : nullptr));
  {
    // A stranger's ring that ran out here or that we declined leaves one display-only line in its chat, which makes
    // and lists the chat; a ring alone (hung up, answered elsewhere) makes nothing.
    StrangerCallPorts stranger;
    stranger.ring_timed_out = [this](const std::string& call_id) -> std::function<bool()> {
      // Prepared here on the UI thread, run on a worker: the call store's own row for us, on its own handle on
      // profile.db (as the Calls widget's read).
      ConversationsHub& hub = Conversations();
      const std::optional<LocalIdentity> identity = messaging_facade_ ? messaging_facade_->GetIdentity() : std::nullopt;
      if (!hub.IsInitialized() || hub.ProfileDataDir().empty() || !identity || identity->account_id.empty()) {
        return {};
      }
      return [db_path = SqliteProfileDbPath(hub.ProfileDataDir()), local = identity->account_id, call_id]() {
        return RingRanOutHere(SqliteCallSessionStore(db_path), call_id, local);
      };
    };
    stranger.record_missed_call = [&messaging](const StrangerRing& ring) {
      RecordMissedStrangerCall(messaging, ring.caller,
                               {.call_id = ring.call_id, .video = ring.video, .declined = ring.declined});
    };
    call_->BindStrangerCallPorts(std::move(stranger));
  }
  call_->BindShellCallChrome(MakeShellCallChromePorts(shell));
  call_->BindPeerLinkRefresh([this]() {
    if (chat_) {
      chat_->UpdatePeerLinkChrome();
    }
  });
  call_->BindOpenThread([this](const std::string& thread_id) {
    if (chat_) {
      chat_->OnSelectThread(thread_id);
    }
  });
  call_->BindThreadExists([this](const std::string& thread_id) {
    if (!messaging_facade_) {
      return false;
    }
    auto thread = messaging_facade_->GetThread(thread_id);
    return thread && *thread;
  });
  pin_gate_->BindShellPinGate(MakeShellPinGatePorts(shell));
  {
    // DEV/PLAN-pin-gate-redesign.md B: the number pad on phones only; desktops keep the field and the keyboard.
    PinGateKeypadPorts keypad;
    keypad.keypad_available = []() { return Platform::IsMobile(); };
    keypad.pin_digits = [this]() -> std::optional<int> {
      return store_.IsInitialized() ? store_.Snapshot().profile_prefs.pin_digits : std::nullopt;
    };
    // Face / fingerprint unlock on (A014): the unlock door's key.
    keypad.biometric_kind = [this]() -> std::string {
      return secrets_ && secrets_->BiometricEnabled() ? BiometricKind() : std::string();
    };
    pin_gate_->BindKeypad(std::move(keypad));
  }
  // A push's call came or went (Android's call notification, P014): the PIN screen words itself by it, and the call
  // screen looks again for the ring it announced (an Answer made on it before the ring was known applies at once).
  ICallSystemUi::Instance().SetPendingChangedHandler([this]() {
    pin_gate_->RefreshCallHint();
    if (call_) {
      call_->OnCallWake();
    }
  });
  // A tap arrives off the UI thread; the PIN screen words itself by it. Whether the app's screen was up is read here:
  // the foreground the tap brings is applied before the post runs.
  PendingNotificationTap::Instance().SetRecordedHandler([this]() {
    LogCallTapTiming();
    const bool app_was_shown = AppLifecycle::IsVisible() && first_present_ms_.load() >= 0;
    const uint64_t tap_seq = PendingNotificationTap::Instance().TapSeq();
    AppRuntime::PostUI([this, app_was_shown, tap_seq]() {
      pin_gate_->RefreshCallHint();
      OnNotificationTapRecorded(tap_seq, app_was_shown);
    });
  });
  // A tap that launched the app may have been recorded before the handler above existed.
  OnNotificationTapRecorded(PendingNotificationTap::Instance().TapSeq(), /*app_was_shown=*/false);
  debug_call_tap_delay_ms_ = DebugDelayMs("PP_DEBUG_CALL_TAP");
  shell_->SetDebugMascotActMs(DebugDelayMs("PP_DEBUG_MASCOT_ACT")); // the Christmas act without a tap
  if (debug_call_tap_delay_ms_ == 0) {
    RecordDebugCallTap(); // before the first frame
  }
  flow_->BindShellNavigation(shell_navigation);
  people_picker_->BindContactsPorts(MakeMessagingContactsPorts(messaging));
  MessagingPeoplePickerPorts picker_ports = product_->PeoplePickerPorts();
  picker_ports.invite_members_async = [facade = messaging_facade_.get()](
                                          const std::string& group_id, std::vector<std::string> contact_ids,
                                          std::function<void(GroupInviteBatchResult)> done) {
    facade->InviteMembersAsync(group_id, std::move(contact_ids), std::move(done));
  };
  people_picker_->BindPickerPorts(std::move(picker_ports));
  people_picker_->BindShellNavigation(shell_navigation);
  people_picker_->BindShellFeedback(shared_feedback);
  documents_->BindShellNavigation(shell_navigation);
  // A chat's text, Markdown, HTML and PDF files are read on document pages and its pictures in the picture viewer
  // (projects/in-app-reader): the chat opens them and drops them at the lock; "Open in another app" goes back to it.
  documents_->BindOpenElsewhere([this](const DocumentSource& source) { chat_->OpenAttachmentElsewhere(source); });
  chat_->BindReaderPages(ReaderPagePorts{
      .open_document = [this](ReadDocument document) { documents_->OpenRead(std::move(document)); },
      .open_picture =
          [this](ReadPicture picture, PictureViewCallbacks callbacks) {
            picture_viewer_->Open(std::move(picture), std::move(callbacks));
          },
      .close_all =
          [this]() {
            documents_->DropAttachmentPages();
            picture_viewer_->Close();
          },
  });
  people_picker_shell_bridge_->BindApply(MakeShellChromeApplyPorts(shell, "people_picker_chrome"));
  people_picker_->BindSurfaceNotify(PeoplePickerSurfaceNotifyPorts{
      .push_surface = [this](const PeoplePickerSurfaceSnapshot& snap) { people_picker_shell_bridge_->OnSurface(snap); },
  });
  if (ui_perf_) {
    ui_perf_->BindShellNavigation(shell_navigation);
    settings_->BindOpenUiPerfTest([this]() { ui_perf_->Open(); });
    settings_->BindSimulateChatsLink([this](const std::string& state) {
      shell_->SetChatsLink(state == "online"       ? ChatsLink::Online
                           : state == "connecting" ? ChatsLink::Connecting
                                                   : ChatsLink::Offline);
    });
  }
  emoji_picker_->BindShellNavigation(shell_navigation);
  emoji_picker_->BindShellFeedback(shared_feedback);
  emoji_picker_->BindRecents(EmojiRecentsFrom(store_));
  client_compat_->BindCompatPorts(MakeMessagingCompatPorts(messaging));
  client_compat_->BindShellFeedback(shared_feedback);
  client_compat_->BindSupportDiscovery(SupportDiscoveryPorts{
      .on_support_changed =
          [this, &facade](const std::optional<ClientCompatSupport>& support) {
            support_discovery_ = support;
            if (facade.IsInitialized()) {
              facade.SetSupportAccountId(support && support->enabled ? support->account_id : std::string{});
            }
            if (settings_) {
              settings_->SyncSupportDiscovery();
            }
          },
  });
  // The Chats page's "new version" card: client-compat says what exists, the chat list draws it.
  chat_->BindUpdateCard(UpdateCardPorts{
      .advice = [this]() { return client_compat_->SoftUpdate(); },
      .machine_dir = []() { return AppPaths::DataDir(); },
      .open_url = [](const std::string& url) { PlatformOpenUrl(url); },
  });
  client_compat_->BindSoftUpdateChanged([this]() { chat_->RefreshUpdateCard(); });
  // The Chats page's "this device is no longer on your account" notice: the device list says, Me → Storage resets.
  chat_->BindDeviceRemovedNotice(DeviceRemovedNoticePorts{
      .signed_out =
          [&facade]() {
            if (!facade.IsInitialized() || !facade.IsMessagingReady()) {
              return false;
            }
            auto list = facade.OwnDevices();
            return list && list->signed_out;
          },
      .watch = [&facade](std::function<void()> changed) { facade.SetDeviceRemovedWatch(std::move(changed)); },
      .relink = [this]() { settings_->StartResetProfile(); },
      .post_worker = [](std::function<void()> task) { AppRuntime::PostWorkerNormal(std::move(task)); },
      .post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); },
  });
  badges_->BindShellNavigation(shell_navigation);
  badges_->BindAppBadge([](const int count) { SetAppBadgeCount(count); });
  badges_->BindSource([this, &facade, &shell]() {
    BadgeSourceFacts facts;
    facts.messaging_initialized = facade.IsInitialized();
    if (!facts.messaging_initialized) {
      return ComputeBadgeInputs(facts);
    }
    facts.unread_total = facade.SumUnreadIfKnown();
    // Muted chats count in the icon for now; to leave them out, set count_muted_in_icon = false and fill
    // muted_unread with the unread of the chats whose local prefs say ThreadIsMuted(muted_until, now).
    facts.sessions_tab_active = shell.State().nav_tab == NavTab::Sessions;
    if (facts.sessions_tab_active) {
      const std::string& active_id = facade.ActiveThreadId();
      if (!active_id.empty()) {
        auto thread = facade.GetThread(active_id);
        if (thread && *thread) {
          facts.open_chat_unread = (*thread)->unread_count;
        }
      }
    }
    if (contacts_shell_bridge_) {
      facts.contacts_unread = contacts_shell_bridge_->LastSurface().contacts_unread;
    }
    return ComputeBadgeInputs(facts);
  });
  {
    BadgeNotifyPorts badge_notify;
    badge_notify.refresh = [this]() {
      if (badges_) {
        badges_->Refresh();
      }
    };
    badge_notify.sessions_unread = [this]() { return badges_ ? badges_->State().sessions_unread : 0; };
    chat_->BindBadgeNotify(std::move(badge_notify));
  }
  chat_->BindInputCoordinator(*input_);
}

void Application::WireCalls() {
  {
    CallActionsPorts call_actions;
    call_actions.start_call = [this](const std::string& thread_id, const bool want_video) {
      return call_->CallFromChat(thread_id, want_video);
    };
    call_actions.refresh_pending_ring = [this]() { call_->RefreshPendingRing(); };
    call_actions.peer_calls_ready = [this]() { return chat_->PeerCallsReady(); };
    call_actions.video_call_available = [this]() { return call_->VideoCallAvailable(); };
    call_actions.call_joinable = [this](const std::string& thread_id) {
      return call_->CallJoinableInThread(thread_id);
    };
    call_actions.call_join_bar_text = [this](const std::string& thread_id) {
      return call_->CallJoinBarText(thread_id);
    };
    call_actions.recent_calls_reader =
        [this](const size_t limit) -> std::function<std::vector<call_queries::RecentCall>()> {
      ConversationsHub& hub = Conversations();
      const std::optional<LocalIdentity> identity = messaging_facade_ ? messaging_facade_->GetIdentity() : std::nullopt;
      if (!hub.IsInitialized() || hub.ProfileDataDir().empty() || !identity || identity->account_id.empty()) {
        return {};
      }
      // Its own handle on profile.db (each call opens and closes it), so the read can run on a worker.
      return [db_path = SqliteProfileDbPath(hub.ProfileDataDir()), local = identity->account_id, limit]() {
        return call_queries::RecentCalls(SqliteCallSessionStore(db_path), local, limit);
      };
    };
    call_actions.invite_identities = [this](const std::vector<std::string>& identities) {
      call_->InviteIdentitiesToActiveCall(identities);
    };
    call_actions.start_with_invitees = [this](const std::string& thread_id, const bool video_allowed,
                                              const std::vector<std::string>& identities) {
      return call_->StartCallWithInvitees(thread_id, video_allowed, identities);
    };
    call_actions.accept_incoming = [this]() { call_->AcceptIncoming(); };
    call_actions.accept_incoming_voice_only = [this]() { call_->AcceptIncomingVoiceOnly(); };
    call_actions.accept_incoming_with_charge = [this]() { call_->AcceptIncomingWithCharge(); };
    call_actions.decline_incoming = [this]() { call_->DeclineIncoming(); };
    call_actions.leave_active = [this]() { call_->LeaveActive(); };
    call_actions.retry_connect = [this]() { call_->RetryConnect(); };
    call_actions.redial = [this]() { call_->RedialCall(); };
    call_actions.toggle_mute = [this]() { call_->ToggleMute(); };
    call_actions.toggle_camera = [this]() { call_->ToggleCamera(); };
    call_actions.flip_camera = [this]() { call_->FlipCamera(); };
    call_actions.toggle_speaker = [this]() { call_->ToggleSpeaker(); };
    call_actions.choose_output = [this](const std::string& kind) { call_->ChooseOutput(kind); };
    call_actions.open_mid_call_invite_picker = [this]() { call_->OpenMidCallInvitePicker(); };
    call_actions.make_group_from_call = [this]() { call_->OpenMakeGroup(); };
    call_actions.join_call_group_invite = [this]() { call_->JoinGroupInvite(); };
    call_actions.put_off_call_group_invite = [this]() { call_->PutOffGroupInvite(); };
    call_actions.remove_call_guest = [this](const std::string& identity) { call_->RemoveGuestFromCall(identity); };
    call_actions.add_call_guest_to_group = [this](const std::string& identity) { call_->AddGuestToGroup(identity); };
    call_actions.may_add_to_call = [this](const std::string& identity) { return call_->MayAddToCall(identity); };
    call_actions.minimize_chrome = [this]() { call_->MinimizeChrome(); };
    call_actions.open_call_chat = [this]() { call_->OpenCallChat(); };
    call_actions.spotlight_participant = [this](const std::string& stream_id) {
      call_->SpotlightParticipant(stream_id);
    };
    call_actions.spotlight_grid = [this]() { call_->SpotlightGrid(); };
    call_actions.spotlight_toggle_fill = [this]() { call_->ToggleSpotlightFill(); };
    call_actions.spotlight_choose_fill = [this](const bool fill) { call_->ChooseSpotlightFill(fill); };
    call_actions.restore_chrome_from_minimized = [this]() { call_->RestoreChromeFromMinimized(); };
    call_actions.set_minimized_place = [this](int side, int y_permille, bool tucked) {
      call_->SetMinimizedPlace(side, y_permille, tucked);
    };
    call_actions.show_call_details = [this]() { call_->ShowCallDetails(); };
    chat_->BindCallActions(call_actions);
    contacts_->BindCallActions(call_actions);
    shell_->BindCallActions(call_actions);
    people_picker_->BindCallActions(std::move(call_actions));
  }
}

void Application::WireAccountGate(ConversationsFacade& facade) {
  AccountGatePorts ports;
  ports.load_identity = [&facade]() { return facade.LoadProfileIdentityView(); };
  ports.vault_open = [this]() { return secrets_ && secrets_->IsInitialized() && secrets_->IsUnlocked(); };
  ports.unlock_in_progress = [this]() { return unlock_gate_ && unlock_gate_->IsUnlockInProgress(); };
  ports.mount_sheet = [this](const std::string& body) {
    if (shell_) {
      shell_->MountOverlayBody("shell-account-mount", body);
    }
  };
  ports.start_new_account = [this]() { return onboarding_->Start(); };
  // Nothing to lose: no thread (an empty one too), no contact, no unsent text or picture.
  ports.profile_pristine = [this, &facade]() {
    if (auto threads = facade.ListThreads(); !threads || !threads->empty()) {
      return false;
    }
    if (ProfileData* profile = product_ ? product_->Profile() : nullptr; profile && profile->contacts) {
      if (auto contacts = profile->contacts->List(); !contacts || !contacts->empty()) {
        return false;
      }
    }
    // A typed model API key (secrets.enc) or chosen services (services.json) are the person's own: also content.
    if (store_.IsInitialized()) {
      if (const std::string& dir = store_.Snapshot().profile_data_dir;
          !dir.empty() && ProfileHasUserSettingsFiles(ListProfileEntries(dir))) {
        return false;
      }
    }
    return !chat_ || !chat_->HasUnsentWork();
  };
  ports.confirm_wipe = [](std::function<void()> on_continue) {
    UserFeedback::ConfirmDestructive(
        Tr("account.restore_confirm_title"), Tr("account.restore_confirm_message"),
        [on_continue = std::move(on_continue)](const bool confirmed) {
          if (confirmed) {
            on_continue();
          }
        },
        Tr("common.continue"));
  };
  ports.reset_profile = [this]() { return ResetActiveProfile(); };
  ports.reset_failed = [](const Error& error) { UserFeedback::Fail(FailWithError(error)); };
  ports.retry_storage = [this]() {
    if (pin_gate_ && pin_gate_->RetryAutoComplete()) {
      return; // the silent first-run completion again
    }
    unlock_gate_->EnsureUnlocked(nullptr); // the vault is there: messaging and the identity again
  };
  ports.after_registered = [this]() { AfterRegistration(); };
  ports.open_profile = [this]() { settings_->OpenSection("profile"); };
  ports.run_soon = [](std::function<void()> fn) { AppRuntime::PostUI(std::move(fn)); };
  // The UI tasks of a turn all run before its frame: a short timer hop lets the busy state be drawn first.
  ports.run_after_frame = [](std::function<void()> fn) {
    AppRuntime::ScheduleCoordinatorOneShot(std::chrono::milliseconds(60),
                                           [fn = std::move(fn)]() mutable { AppRuntime::PostUI(std::move(fn)); });
  };
  ports.on_state_changed = [this](const AccountState state) {
    if (chat_) {
      chat_->SetAccountRegistered(state == AccountState::Registered);
    }
  };
  account_gate_->BindPorts(std::move(ports));
}

void Application::WireUnlockPinAndFlow() {
  ConversationsHub& messaging = Conversations();
  ConversationsFacade& facade = *messaging_facade_;
  unlock_gate_->BindSecrets(*secrets_);
  {
    UnlockGateCompletePorts gate_complete;
    gate_complete.complete_with_pin = [this](const SecretText& pin, const bool create_mode) {
      unlock_gate_->CompleteWithPin(pin, create_mode);
    };
    {
      DefaultPinMarker::Ports marker;
      marker.has_vault = [this]() { return secrets_ && secrets_->HasVault(); };
      marker.read_flag = [this]() { return store_.IsInitialized() && store_.Snapshot().profile_prefs.pin_is_default; };
      marker.write_flag = [this](const bool is_default) {
        if (!store_.IsInitialized()) {
          return false;
        }
        ProfilePreferences prefs = store_.Snapshot().profile_prefs;
        prefs.pin_is_default = is_default;
        if (auto saved = store_.SaveProfilePrefs(prefs); !saved) {
          log().warning << "The default-PIN flag was not saved" << " (category " << saved.error().category << ", code "
                        << saved.error().code << ")";
          return false;
        }
        return true;
      };
      default_pin_marker_->BindPorts(std::move(marker));
    }
    gate_complete.complete_with_default_pin = [this]() {
      default_pin_marker_->BeforeCreate(); // the flag is true before the vault is made, not only after it all worked
      unlock_gate_->CompleteWithDefaultPin();
    };
    gate_complete.complete_link_device = [this](const SecretText& pin, const std::string& reply,
                                                const bool set_default_pin) {
      unlock_gate_->CompleteLinkDevice(pin, reply, set_default_pin);
    };
    // The new device's link page (M027): its one-time offer as a QR code, the reply read by the camera.
    gate_complete.begin_link_offer = [&facade]() -> Roe<LinkOfferDisplay> {
      auto shown = facade.BeginLinkOffer();
      if (!shown) {
        return shown.error();
      }
      auto qr = QrSvgContentBinary(shown->offer);
      if (!qr) {
        return qr.error();
      }
      return LinkOfferDisplay{.qr_svg = std::move(*qr), .text = std::move(shown->text), .code = std::move(shown->code)};
    };
    gate_complete.forget_link_offer = [&facade]() { facade.ForgetLinkOffer(); };
    gate_complete.scan_link_reply = [this](std::function<void(std::string)> done, std::function<void()> closed) {
      qr_scan_->Open(std::move(done), std::move(closed));
    };
    gate_complete.can_scan_link_reply = [this]() { return qr_scan_->CanScan(); };
    gate_complete.close_link_scan = [this]() { qr_scan_->Close(); };
    // The offer's 4 digits stay under the viewfinder while the camera reads the reply.
    gate_complete.set_scan_digits = [this](const std::string& line) { qr_scan_->SetDigitsLine(line); };
    gate_complete.show_scan_late_hint = [this](const std::string& text, const std::string& label,
                                               std::function<void()> on_action) {
      qr_scan_->ShowLateHint(text, label, std::move(on_action));
    };
    // A phone or a tablet opens the camera by itself on the reply screen; a desktop computer's camera cannot read a phone.
    gate_complete.link_camera_first = [this]() { return !shell_->State().desktop_computer; };
    gate_complete.open_qr_full = [this](const std::string& svg, const std::string& digits,
                                        std::function<void()> on_closed) {
      return qr_full_->Open(svg, digits, std::move(on_closed), QrFullController::Owner::Gate);
    };
    gate_complete.close_qr_full = [this]() { qr_full_->Close(QrFullController::Owner::Gate); };
    gate_complete.complete_phrase_restore = [this](const SecretText& pin, const SecretText& phrase,
                                                   const bool set_default_pin,
                                                   const std::vector<std::string>& saved_copies) {
      unlock_gate_->CompletePhraseRestore(pin, phrase, set_default_pin, saved_copies);
    };
    gate_complete.pick_saved_copy = [](std::function<void(std::string, std::optional<std::string>)> picked) {
      ShowOpenFileDialog(Backend::GetWindow(), [picked = std::move(picked)](std::vector<std::string> paths) {
        std::string name;
        std::optional<std::string> text;
        if (!paths.empty()) {
          name = std::filesystem::path(paths.front()).filename().string();
          if (name.empty()) {
            name = paths.front();
          }
          text = ReadPickedFile(paths.front(), kMaxSavedAccountCopyBytes);
          ReleasePickedFile(paths.front());
        }
        AppRuntime::PostUI([picked, name = std::move(name), text = std::move(text)]() mutable {
          picked(std::move(name), std::move(text));
        });
      });
    };
    gate_complete.cancel = [this]() { unlock_gate_->Cancel(); };
    gate_complete.reset_leftover = [this]() { return ResetActiveProfile(); };
    gate_complete.on_leftover_new_account = [this]() { open_name_page_after_unlock_ = true; };
    gate_complete.cancel_restore = [this]() {
      if (account_gate_) {
        account_gate_->ClearRestoreRequest();
      }
    };
    gate_complete.on_auto_complete_failed = [this](const std::string&) { // the text can name a path: not logged
      log().warning << "The device's storage is not ready";
      if (account_gate_) {
        account_gate_->SetStorageFailed(true);
      }
    };
    gate_complete.use_device_pin_instead = [this]() { unlock_gate_->UseDevicePinInstead(); };
    gate_complete.try_biometric = [this]() { unlock_gate_->TryBiometric(); };
    pin_gate_->BindGateComplete(std::move(gate_complete));
  }
  ProfileUnlockPorts unlock_ports;
  unlock_ports.messaging_initialized = [&messaging]() { return messaging.IsInitialized(); };
  unlock_ports.messaging_ready = [&messaging]() { return messaging.IsMessagingReady(); };
  unlock_ports.ensure_messaging_ready = [this, &messaging, &facade]() -> Roe<void> {
    // DEV/DESIGN-register-later.md: an identity that is not registered joins no mesh and asks the relays for no mail;
    // decided here, before messaging comes up (which brings the mesh up and starts the inbox polls). The vault is open.
    const std::optional<LocalIdentity> identity = facade.GetIdentity();
    ApplyAccountNetworkGates(identity && identity->registered);
    auto ready = messaging.EnsureMessagingReady();
    if (ready) {
      return ready;
    }
    // The PIN was right and the vault is open, but the chat store did not open after it (newer than this build, or
    // an upgrade that failed, D105): leave the PIN screen and offer the recovery, rather than a PIN error.
    const auto failure = chat_store_gate::OpenFailure(SqliteProfileDbPath(messaging.ProfileDataDir()));
    if (auto prompt = ChatStoreRecoveryFor(failure ? std::optional(failure->problem) : std::nullopt)) {
      AppRuntime::PostUI([this, prompt = *prompt]() { OfferChatStoreRecovery(prompt); });
      return {};
    }
    return ready;
  };
  unlock_ports.pin_is_default = [this]() {
    return store_.IsInitialized() && store_.Snapshot().profile_prefs.pin_is_default;
  };
  unlock_ports.set_pin_is_default = [this](const bool is_default) {
    if (!store_.IsInitialized()) {
      return;
    }
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    // The flag may have been written before the vault was made (DefaultPinMarker): the mode change still counts.
    const bool written_early = is_default && default_pin_marker_->TakeEarlyWrite();
    const bool changed = prefs.pin_is_default != is_default || written_early;
    prefs.pin_is_default = is_default;
    if (store_.SaveProfilePrefs(prefs) && changed) {
      OnPinModeChanged(is_default);
    }
  };
  // The PIN's kind (B): kept from every PIN the user chose that opened the vault, so an older profile gets the number
  // pad after its next unlock and a value left wrong by an interrupted change is put right.
  unlock_ports.on_pin_verified = [this](const SecretText& pin) {
    if (!store_.IsInitialized()) {
      return;
    }
    const std::optional<int> digits = PinDigitsOf(pin.Reveal());
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    if (!digits || prefs.pin_digits == digits) {
      return;
    }
    prefs.pin_digits = digits;
    if (auto saved = store_.SaveProfilePrefs(prefs); !saved) {
      log().warning << "PIN kind not saved: " << saved.error().message;
    }
  };
  // No vault (DEV/DESIGN-register-later.md § 1): a profile with nothing of an account goes straight into the app with
  // the default PIN (no page); old data that cannot be opened gets the fork with its note; "I already have an account"
  // gets the restore-only fork. File names only are looked at.
  unlock_ports.ui.show_identity_fork = [this]() {
    const std::string dir = store_.IsInitialized() ? store_.Snapshot().profile_data_dir : std::string();
    const bool has_account_files =
        ProfileDirHasAccountFiles(dir); // an unreadable one counts: the fork, not a silent start
    pin_gate_->OnIdentityForkRequested(account_gate_ && account_gate_->RestoreRequested(), has_account_files);
  };
  unlock_ports.ui.show_chooser = [this]() { pin_gate_->ShowChooser(); };
  unlock_ports.ui.show_unlock = [this]() { pin_gate_->ShowUnlock(); };
  unlock_ports.ui.dismiss = [this]() {
    pin_gate_->Dismiss();
    // Any unlock but the default PIN's (grace window, PIN, dev PIN, link, recovery phrase): with the app on screen the
    // foreground timer starts now; a push cold start is in the background and does not start it.
    const bool default_pin = store_.IsInitialized() && store_.Snapshot().profile_prefs.pin_is_default;
    if (secrets_ && secrets_->IsUnlocked() && !default_pin && secrets_->GraceSupported() && os::AppShownNow()) {
      StartGraceTimer();
    }
    // The settings model was filled at start with the vault locked ("?" and no name on the Chats bar until Me opened).
    if (secrets_ && secrets_->IsUnlocked() && settings_) {
      settings_->OnProfileUnlocked();
    }
    // A relaunch before an imported account's first sync finished shows its indicator again (a new account: none).
    if (secrets_ && secrets_->IsUnlocked() && store_.IsInitialized()) {
      if (account_sync_.OnProfileOpened(store_.Snapshot().profile_prefs.account_sync_pending)) {
        ArmAccountSyncTimeout();
      }
      ApplyAccountSyncView();
    }
    // The gate is gone: the account state is read again (DEV/DESIGN-register-later.md § 1). Nothing opens by itself;
    // an account brought over (or one whose old wizard stopped half way) is recorded as set up.
    if (secrets_ && secrets_->IsUnlocked() && onboarding_) {
      onboarding_->MarkDoneIfRegistered();
    }
    if (account_gate_) {
      account_gate_->Refresh();
      // "New account" on the fork over old data: its reset ran, the new vault is open, the name page comes now.
      if (std::exchange(open_name_page_after_unlock_, false) && account_gate_->State() == AccountState::Unregistered) {
        account_gate_->OnNewAccount();
      }
    }
  };
  unlock_ports.ui.set_unlock_in_progress = [this](const bool in_progress) {
    pin_gate_->SetUnlockInProgressUi(in_progress);
  };
  unlock_ports.ui.show_error = [this](const std::string& message) {
    pin_gate_->ShowError(message);
    default_pin_marker_->OnFailed(); // no vault was made: the flag written ahead of it goes back
  };
  unlock_ports.ui.show_waiting_device_unlock = [this](const bool waiting) {
    pin_gate_->SetWaitingDeviceUnlock(waiting);
  };
  // Both bring another DEK: once it is in, a face / fingerprint entry left from before could not open it (A014). A
  // failed import keeps it (the old DEK stays).
  unlock_ports.import_link_device = [this, &facade](const SecretText& pin, const std::string& reply) -> Roe<void> {
    auto imported = facade.ImportLinkDevice(reply, pin);
    if (!imported) {
      // The gate shows the message: the link's own words for what went wrong with the reply (M027).
      if (const std::string words = LinkErrorText(imported.error(), /*on_new_device=*/true); !words.empty()) {
        Error shown = imported.error();
        shown.message = words;
        return shown;
      }
      return imported;
    }
    if (secrets_) {
      secrets_->DisableBiometric();
    }
    return imported;
  };
  unlock_ports.restore_recovery_phrase = [this, &facade](const SecretText& pin, const SecretText& phrase,
                                                         const std::vector<std::string>& saved_copies) -> Roe<void> {
    auto restored = facade.RestoreFromRecoveryPhrase(phrase, pin, saved_copies);
    if (restored && secrets_) {
      secrets_->DisableBiometric();
    }
    return restored;
  };
  unlock_ports.ui.on_link_imported = [this]() {
    if (onboarding_) {
      onboarding_->MarkCompleted(); // an account brought over needs no wizard
    }
    if (account_gate_) {
      account_gate_->ClearRestoreRequest(); // restored or linked: the request is done
    }
    // Its contacts come over with the first account sync, a few seconds from now: the empty pages say so.
    if (account_sync_.OnImported()) {
      ArmAccountSyncTimeout();
    }
    ApplyAccountSyncView();
    // Import runs before EnsureMessagingReady; push attach after the vault is open. Off the UI thread, in the same
    // one-at-a-time run as the messaging-ready binding (ChatController / MessagingReadyTasks).
    if (chat_) {
      chat_->SyncPushDevices();
      chat_->ReloadAgentConfig();
    }
    UserFeedback::Ok(Tr("pin.link_imported"));
  };
  // Argon2 + libp2p stack init must not block the UI thread (Android / iOS first unlock).
  unlock_ports.run_heavy = [](std::function<Roe<void>()> work, std::function<void(Roe<void>)> on_done) {
    // Cold-start surface blips can PauseBackgroundWork without Resume; unlock must still run.
    AppRuntime::ResumeBackgroundWork();
    AppRuntime::PostWorkerAndReplyOnUI<Roe<void>>(WorkerLane::Normal, std::move(work), std::move(on_done));
  };
  // PIN grace window (#21 phase 1, DEV/PLAN-pin-grace.md).
  AttachGrace();
  unlock_ports.grace_minutes = [this]() { return GraceMinutes(); };
  unlock_ports.try_grace_unlock = [this]() { return secrets_->TryGraceUnlock(); };
  unlock_ports.remember_grace = [this](const int minutes) -> Roe<void> {
    // The timer starts with the gate's dismiss, when the app is on screen.
    auto kept = secrets_->RememberGrace(minutes);
    if (!GraceIsOn(minutes) || GraceIsAlways(minutes)) {
      StopGraceTimer(); // 0 forgets, "Always" never runs out: nothing to extend
    }
    return kept;
  };
  // Face / fingerprint unlock (at-rest A014, DEV/PLAN-pin-gate-redesign.md C): after the grace window.
  AttachBiometric();
  unlock_ports.biometric_enabled = [this]() { return secrets_ && secrets_->BiometricEnabled(); };
  unlock_ports.try_biometric_unlock = [this](const std::string& prompt) -> Roe<BiometricUnlock::Result> {
    if (!secrets_) {
      return BiometricUnlock::Result{}; // Missing: nothing to prompt for
    }
    return secrets_->TryBiometricUnlock(prompt);
  };
  unlock_ports.biometric_prompt_text = []() { return Tr("pin.biometric_prompt"); };
  unlock_ports.app_shown = []() { return os::AppShownNow(); };
  unlock_ports.on_biometric_lost = [this]() {
    if (settings_) {
      settings_->OnBiometricLost();
    }
  };
  unlock_ports.ui.show_biometric_reset = [this](const std::string& hint) { pin_gate_->ShowBiometricReset(hint); };
  unlock_ports.ui.submit_declined = [this]() { pin_gate_->OnSubmitDeclined(); };
  // A call waits for the unlock: the phone's call screen (Android), or a tapped call alert (iOS, P015).
  unlock_ports.has_pending_push_call = []() {
    return ICallSystemUi::Instance().HasPendingPushCall() ||
           PendingNotificationTap::Instance().PeekCallRoute(PendingNotificationTap::Clock::now());
  };
  unlock_ports.protected_data_available = []() { return os::ProtectedDataAvailable(); };
  unlock_ports.on_protected_data_available = [](std::function<void()> fn) {
    return os::OnProtectedDataAvailable(std::move(fn));
  };
  unlock_ports.remove_protected_data_handler = [](const uint64_t id) { os::RemoveProtectedDataHandler(id); };
  unlock_ports.run_on_ui = [](std::function<void()> fn) { AppRuntime::PostUI(std::move(fn)); };
  unlock_ports.run_later = [](const std::chrono::milliseconds delay, std::function<void()> fn) {
    AppRuntime::ScheduleCoordinatorOneShot(delay,
                                           [fn = std::move(fn)]() mutable { AppRuntime::PostUI(std::move(fn)); });
  };
  unlock_gate_->BindPorts(std::move(unlock_ports));
  // Only the foreground's paths extend the window; a push wake or a background sync starts no lifecycle event here.
  grace_foreground_listener_ = AppLifecycle::AddForegroundListener([this]() {
    unlock_gate_->OnForeground();
    TouchGrace();
    StartGraceTimer();
    if (client_compat_) {
      client_compat_->OnForeground(); // a forced client-compat check, at most once per 15 minutes
    }
    if (mascot_packs_) {
      mascot_packs_->OnForeground(); // a pack fetch once a day; a pack stored meanwhile is applied
    }
  });
  grace_background_listener_ = AppLifecycle::AddBackgroundListener([this]() {
    if (mascot_packs_) {
      mascot_packs_->OnBackground(); // a clean move away: the look pack's crash guard is cleared
    }
    if (emoji_picker_) {
      emoji_picker_->FlushRecents(); // the emoji tapped while the keyboard is up, kept before the app may be ended
    }
    TouchGrace(); // best effort: a phone already locked keeps the entry unreadable and the touch is skipped
    StopGraceTimer();
    if (badges_) {
      badges_->Refresh();
    }
  });
  attentive_listener_ = AppLifecycle::AddAttentiveListener([this]() {
    if (badges_) {
      badges_->InvalidateAppBadge(); // the badge permission may have been granted since: send the number again
    }
    if (chat_) {
      chat_->OnAttentiveAgain();
    }
    if (badges_) {
      badges_->Refresh(); // chat_ not ready (locked, no chat): the number is still sent
    }
  });
  remote_notification_listener_ = AppLifecycle::AddRemoteNotificationListener([this]() {
    if (badges_) {
      badges_->InvalidateAppBadge(); // a push may have written its own number on the icon
      badges_->Refresh();
    }
  });
  // The Chats list's "Receiving messages…" (ChatsReceivingWatch): the phone's real background edges (on the UI thread)
  // and every stored message. Removed in Shutdown.
  // The time away is read on a clock that counts the device's sleep (util::MonotonicNowMs); Apple's steady clock does
  // not. Will-enter and did-enter both report the foreground (a process launched in the background may show only one).
  receiving_background_listener_ = PlatformLifecycleEvents::AddEnteredBackgroundListener(
      [this]() { chats_receiving_.EnteredBackground(util::MonotonicNowMs()); });
  const auto receiving_foreground = [this]() {
    chats_receiving_.Foreground(ChatsReceivingWatch::Clock::now(), util::MonotonicNowMs());
    SyncChatsReceiving();
    if (nodes_) {
      nodes_->Refresh(); // a payment made in the wallet meanwhile, a node gone quiet (one read runs at a time)
      nodes_->pay().Returned();
    }
  };
  receiving_foreground_listener_ = PlatformLifecycleEvents::AddWillEnterForegroundListener(receiving_foreground);
  receiving_active_listener_ = PlatformLifecycleEvents::AddDidEnterForegroundListener(receiving_foreground);
  receiving_arrivals_listener_ = InboxArrivals::Instance().AddListener([this]() {
    chats_receiving_.Arrival(ChatsReceivingWatch::Clock::now());
    SyncChatsReceiving();
  });
  WireBackgroundRefresh();

  {
    OnboardingPorts onboarding_ports;
    onboarding_ports.load_identity = [&facade]() { return facade.LoadProfileIdentityView(); };
    onboarding_ports.register_identity = [this, &facade](const std::string& nickname) {
      auto result = facade.RegisterIdentity(nickname);
      if (result && chat_) {
        chat_->ReloadAgentConfig();
      }
      if (result) {
        RefreshWindowTitle();
      }
      return result;
    };
    onboarding_ports.run_heavy = [](std::function<Roe<void>()> work, std::function<void(Roe<void>)> on_done) {
      AppRuntime::PostWorkerAndReplyOnUI<Roe<void>>(WorkerLane::Normal, std::move(work), std::move(on_done));
    };
    onboarding_ports.is_completed = [this]() {
      return store_.IsInitialized() && store_.Snapshot().profile_prefs.onboarding_completed;
    };
    onboarding_ports.set_completed = [this](const bool completed) {
      if (!store_.IsInitialized()) {
        return;
      }
      ProfilePreferences prefs = store_.Snapshot().profile_prefs;
      if (prefs.onboarding_completed == completed) {
        return;
      }
      prefs.onboarding_completed = completed;
      prefs.schema_version = ProfilePreferences::kSchemaVersion;
      (void)store_.SaveProfilePrefs(prefs);
    };
    onboarding_ports.mount = [this](const std::string& body) {
      if (shell_) {
        shell_->MountOverlayBody("shell-onboarding-mount", body);
      }
    };
    onboarding_ports.on_registered = [this]() { account_gate_->OnRegistered(); };
    onboarding_ports.on_back = [this]() { account_gate_->CloseCard(); };
    onboarding_->BindPorts(std::move(onboarding_ports));
  }
  WireAccountGate(facade);

  {
    UnlockEnsurePorts unlock_ensure;
    unlock_ensure.ensure_unlocked = [this](std::function<void(bool)> done) {
      unlock_gate_->EnsureUnlocked(std::move(done));
    };
    unlock_ensure.is_unlock_in_progress = [this]() { return unlock_gate_->IsUnlockInProgress(); };
    chat_->BindUnlockEnsure(unlock_ensure);
    settings_->BindUnlockEnsure(unlock_ensure);
    // B2: linking a device, the recovery phrase and Change PIN ask for the PIN on the gate (its pad for a digit PIN).
    PinPromptPorts pin_prompt;
    pin_prompt.show_verify = [this](const PinVerifyPurpose purpose, PinGateCheck check, std::function<void()> on_ok) {
      pin_gate_->ShowVerify(purpose, std::move(check), std::move(on_ok));
    };
    pin_prompt.show_change = [this](PinGateCheck check_old, PinGateChange change,
                                    std::optional<SecretText> current_pin) {
      pin_gate_->ShowChange(std::move(check_old), std::move(change), std::move(current_pin));
    };
    settings_->BindPinPrompt(std::move(pin_prompt));
    contacts_->BindUnlockEnsure(unlock_ensure);
    people_picker_->BindUnlockEnsure(std::move(unlock_ensure));
  }
  // Invite links the OS opens the app with (QR codes, tapped links); those from a cold start waited.
  // No account yet (DEV/DESIGN-register-later.md § 2): the account card first; the link waits and is offered once the
  // new account is made (or once the state is known, at a cold start).
  IncomingLink::SetHandler([this](const std::string& link) {
    RequireAccount([this, link]() {
      if (chat_ && chat_->OfferGroupJoin(link)) {
        return; // a group's invite link (G021, pp://join/…)
      }
      if (contacts_) {
        contacts_->OfferInvite(link);
      }
    });
  });
  contacts_->BindGroupJoinOffer([this](const std::string& text) { return chat_ && chat_->OfferGroupJoin(text); });
  contacts_->BindRelayLinkOffer(
      [this](const std::string& text) { return settings_ && settings_->OfferNodeRelayLink(text); });
  {
    MessagingShellPorts shell_messaging = MakeMessagingShellPorts(messaging);
    shell_messaging.open_network_settings = [this]() {
      if (settings_) {
        settings_->OpenNetworkSettings();
      }
    };
    shell_->BindStatusbar(MakeStatusbarPorts(std::move(shell_messaging)));
  }
  {
    PinGateActionPorts pin_actions = MakePinGateActionPorts(*pin_gate_);
    shell_->BindPinGateActions(std::move(pin_actions));
  }
  {
    FlowCoordinatorPorts flow_ports;
    flow_ports.begin_modal = [this](int layer_id, std::function<bool()> on_step_back, std::function<void()> on_cancel) {
      flow_->BeginModal(layer_id, std::move(on_step_back), std::move(on_cancel));
    };
    flow_ports.end_modal = [this]() { flow_->EndModal(); };
    flow_ports.handle_dismiss = [this]() { return flow_->HandleDismiss(); };
    flow_ports.is_modal_active = [this]() { return flow_->IsActive(); };
    flow_ports.notify_layer_closing = [this](int layer_id) { flow_->NotifyLayerClosing(layer_id); };
    shell_->BindFlowCoordinator(flow_ports);
    // The account card is a mounted sheet, not a layer: Back / Escape close it (and drop what waited for the account).
    shell_->BindAccountSheetBack([this]() { return account_gate_ && account_gate_->DismissCardIfShown(); });
    people_picker_->BindFlowCoordinator(flow_ports);
    contacts_->BindFlowCoordinator(flow_ports);
    chat_->BindFlowCoordinator(flow_ports);
    qr_scan_->BindFlowCoordinator(flow_ports);
    avatar_crop_->BindFlowCoordinator(flow_ports);
    picture_viewer_->BindFlowCoordinator(flow_ports);
    qr_full_->BindFlowCoordinator(flow_ports);
    emoji_picker_->BindFlowCoordinator(std::move(flow_ports));
  }
}

void Application::WireAgentAndConfig() {
  ConversationsHub& messaging = Conversations();
  config_apply_->Bind(messaging, store_, *shell_, *chat_,
                      [](const std::string& relative) { return AssetsPath(relative); });

  agent_sessions_.emplace();
  chat_->BindAgentPorts(MakeAgentUiPorts(*agent_sessions_));
  if (messaging_facade_) {
    // B183: the gateway refused the AI Bearer (HTTP 401). A guest key is minted and stored beside the registered key
    // (never re-registers); the refused key goes only once a retry with the new one was answered. Runs on the turn's
    // thread: the identity store locks itself (the diagnostics Bearer does the same off the UI); the sessions take the
    // new key once no turn runs.
    ConversationsFacade& facade = *messaging_facade_;
    BriefLlmTokenRenewal& token = product_->BriefLlmToken();
    const BackendLlmKeyStore key_store = MakeBriefLlmKeyStore(facade, token);
    // The renewal shares the Brief key run with the unlock's guest-key mint (ChatController::BriefKeyRun): while that
    // mint is in flight the turn waits for its key (stored, then reused) rather than minting a second one.
    agent_sessions_->SetBriefKeyPorts(BriefKeyPorts{
        .renew = [this, key_store, run = chat_->BriefKeyRun()](
                     const std::string& rejected, const std::string& llm_base_url,
                     const std::atomic<bool>& cancelled) -> Roe<BriefKeyRenewal> {
          // A stopped turn (Stop, profile reset, quit: StopTurnsAndWait / ~AgentSessions cancel it) gives up waiting
          // for another run's mint within a slice. A mint of its own (RenewBackendLlmKey) is not interrupted: it runs to
          // its HTTP limit (30 s), as before the run was shared.
          const std::chrono::milliseconds wait =
              AppRuntime::CurrentlyOnUI() ? std::chrono::milliseconds(0) : kBriefKeyMintWait;
          auto waited = RunSharedBriefKeyRenewal(
              *run, wait, [&cancelled]() { return cancelled.load(); },
              [&]() { return RenewBackendLlmKey(key_store, rejected, llm_base_url); },
              [this]() { AppRuntime::PostUI([this] { chat_->RetryBriefKeyMint(); }); });
          if (!waited) {
            return Error("Brief key renewal stopped: the turn was cancelled");
          }
          auto& renewed = *waited;
          if (!renewed) {
            return renewed.error();
          }
          return BriefKeyRenewal{.key = std::move(renewed->key), .reused = renewed->reused};
        },
        .commit =
            [this, key_store](const std::string& rejected) {
              if (auto committed = CommitBackendLlmKey(key_store, rejected); !committed) {
                log().warning << "Brief LLM key: the refused key was not dropped: " << committed.error().message;
              }
              AppRuntime::PostUI([this] { chat_->ReloadAgentConfigWhenIdle(); });
            },
        .stored_key = [key_store]() { return StoredBackendLlmKey(key_store); },
    });
    // The org's relay renewed the Brief LLM token (before it expired, or Me asked): the sessions take the new one.
    token.SetOnRenewed([this]() { AppRuntime::PostUI([this] { chat_->ReloadAgentConfigWhenIdle(); }); });
  }
  if (messaging_facade_) {
    // MessageRouter checks is_busy before it routes, so these start; anything else would be a send that slipped past.
    const auto log_not_started = [this](const SubmitOutcome outcome) {
      if (outcome != SubmitOutcome::Started) {
        log().warning << "AI question from the router not started (outcome " << static_cast<int>(outcome) << ")";
      }
    };
    AgentInboundPorts inbound;
    inbound.submit_scoped_assist = [this, log_not_started](const std::string& thread_id, const std::string& prompt,
                                                           std::optional<std::string> user_payload, AtAiMode mode) {
      if (agent_sessions_) {
        log_not_started(agent_sessions_->SubmitScopedAssist(thread_id, prompt, std::move(user_payload), mode));
      }
    };
    // Asked before anything is stored or sent: a turn already runs in that thread, or as many as allowed run.
    inbound.is_busy = [this](const std::string& thread_id) {
      return agent_sessions_ && agent_sessions_->CanStart(thread_id) != TurnStart::Yes;
    };
    inbound.submit_to_thread = [this, log_not_started](const std::string& thread_id, const std::string& user_text,
                                                       std::optional<std::string> user_payload) {
      if (agent_sessions_) {
        log_not_started(agent_sessions_->SubmitToThread(thread_id, user_text, std::move(user_payload)));
      }
    };
    // Buttons of the on-device app-action flow ({"type":"local_action",...}) run in the session, no model.
    inbound.submit_local_action = [this, log_not_started](const std::string& thread_id, const std::string& text,
                                                          const std::string& payload, const bool in_peer_chat) {
      const auto doc = TryParseObject(payload);
      if (!agent_sessions_ || !doc) {
        return;
      }
      Object args;
      for (const auto& [key, value] : doc->fields()) {
        if (key != "type" && key != "tool") {
          args.set(key, value);
        }
      }
      log_not_started(agent_sessions_->SubmitLocalAction(thread_id, text, doc->getString("tool").value_or(""),
                                                         std::move(args), in_peer_chat));
    };
    inbound.is_app_action_request = [this](const std::string& text) {
      return agent_sessions_ && agent_sessions_->IsAppActionRequest(text);
    };
    product_->BindAgentInbound(std::move(inbound)); // kept by the stack: a profile reset binds it again

    // The planner matches names against the user's remark and the other side's nickname, on the device only.
    // Called on a worker (like the messaging tools): the contacts store and the thread store lock themselves.
    agent_sessions_->SetLocalContactsSource([this]() {
      std::vector<LocalPlanContact> out;
      if (!messaging_facade_) {
        return out;
      }
      auto contacts = messaging_facade_->SearchLocalContacts("");
      if (!contacts) {
        return out;
      }
      std::map<std::string, std::pair<std::string, int64_t>> direct_threads; // contact id -> (thread id, updated)
      if (auto threads = messaging_facade_->ListThreads()) {
        for (const Thread& thread : *threads) {
          if (thread.kind == ThreadKind::Direct && thread.participant_contact_ids.size() == 1) {
            direct_threads[thread.participant_contact_ids.front()] = {thread.id, thread.updated_at};
          }
        }
      }
      out.reserve(contacts->size());
      for (const Contact& contact : *contacts) {
        LocalPlanContact flat{
            .id = contact.id, .remark = contact.local.display_name, .nickname = contact.remote.nickname};
        if (const auto it = direct_threads.find(contact.id); it != direct_threads.end()) {
          flat.thread_id = it->second.first;
          flat.last_contact_ms = it->second.second;
        }
        out.push_back(std::move(flat));
      }
      return out;
    });
  }
  if (agent_sessions_) {
    agent_sessions_->SetToolPermissions(store_.Snapshot().profile_prefs.tool_permissions);
    agent_sessions_->SetToolPermissionsSaver([this](const ToolPermissionsPrefs& permissions) -> Roe<void> {
      ProfilePreferences prefs = store_.Snapshot().profile_prefs;
      prefs.tool_permissions = permissions;
      prefs.schema_version = ProfilePreferences::kSchemaVersion;
      return store_.SaveProfilePrefs(prefs);
    });
    store_.AddProfilePrefsListener([this](const ProfilePreferences& prefs) {
      if (agent_sessions_) {
        agent_sessions_->SetToolPermissions(prefs.tool_permissions);
      }
    });
  }
  contacts_->SetShowAdvanced(store_.Snapshot().profile_prefs.show_advanced_settings);
  shell_->SetShowAdvancedSettings(store_.Snapshot().profile_prefs.show_advanced_settings);
  store_.AddProfilePrefsListener([this](const ProfilePreferences& prefs) {
    contacts_->SetShowAdvanced(prefs.show_advanced_settings);
    shell_->SetShowAdvancedSettings(prefs.show_advanced_settings);
  });
  // A contact starred or unstarred (on their page), the recovery phrase opened, or the 动态 section toggled: Home follows.
  store_.AddProfilePrefsListener([this, starred = store_.Snapshot().profile_prefs.starred_contacts,
                                  phrase_seen = store_.Snapshot().profile_prefs.recovery_phrase_seen,
                                  show_dynamic = store_.Snapshot().profile_prefs.home_show_dynamic,
                                  reminders = store_.Snapshot().profile_prefs.recovery_reminder_dismissals](
                                     const ProfilePreferences& prefs) mutable {
    if (prefs.starred_contacts != starred || prefs.recovery_phrase_seen != phrase_seen ||
        prefs.home_show_dynamic != show_dynamic || prefs.recovery_reminder_dismissals != reminders) {
      starred = prefs.starred_contacts;
      phrase_seen = prefs.recovery_phrase_seen;
      reminders = prefs.recovery_reminder_dismissals;
      show_dynamic = prefs.home_show_dynamic;
      chat_->OnHomePrefsChanged();
    }
  });
}

bool Application::MountPresenters(ui::Context* context) {
  if (!settings_->RegisterModel(context, [this](ui::DataModelConstructor& ctor) {
        if (node_models_) {
          node_models_->Bind(ctor);
        }
      })) {
    log().error << "SettingsController RegisterModel failed";
    return false;
  }

  if (!contacts_->RegisterModel(context)) {
    log().error << "ContactsController RegisterModel failed";
    return false;
  }

  if (!qr_scan_->RegisterModel(context)) {
    log().error << "QrScanController RegisterModel failed";
    return false;
  }

  if (!avatar_crop_->RegisterModel(context)) {
    log().error << "AvatarCropController RegisterModel failed";
    return false;
  }

  if (!picture_viewer_->RegisterModel(context)) {
    log().error << "PictureViewerController RegisterModel failed";
    return false;
  }

  if (!qr_full_->RegisterModel(context)) {
    log().error << "QrFullController RegisterModel failed";
  }

  if (!people_picker_->RegisterModel(context)) {
    log().error << "PeoplePickerController RegisterModel failed";
    return false;
  }
  if (!documents_->RegisterModel(context)) {
    log().error << "DocumentPages RegisterModel failed";
    return false;
  }

  if (!emoji_picker_->RegisterModel(context)) {
    log().error << "EmojiPicker RegisterModel failed";
    return false;
  }
  if (ui_perf_ && !ui_perf_->RegisterModel(context)) {
    log().error << "UiPerfTestController RegisterModel failed";
    return false;
  }
  if (!onboarding_->RegisterModel(context)) {
    log().error << "OnboardingController RegisterModel failed";
    return false;
  }
  if (!account_gate_->RegisterModel(context)) {
    log().error << "AccountGate RegisterModel failed";
    return false;
  }

  if (!shell_->RegisterWindowModel(context)) {
    log().error << "ShellHost RegisterWindowModel failed";
    return false;
  }

  ContactsNotifyPorts contacts_notify;
  contacts_notify.refresh = [this]() { contacts_->Refresh(); };
  contacts_notify.threads_changed = [this]() { contacts_->OnThreadsChanged(); };
  contacts_notify.select_contact = [this](const std::string& id) { contacts_->OnSelectContact(id); };
  contacts_notify.push_contact = [this](const std::string& id) { contacts_->OnPushContact(id); };
  contacts_notify.push_member = [this](const std::string& account_id, const std::string& name,
                                       const std::string& icon_src, const bool from_dm) {
    contacts_->OnPushMember(account_id, name, icon_src, from_dm);
  };
  contacts_notify.push_card = [this](const std::string& account_id, const ChatContactCardFields& card,
                                     const std::string& same_name_contact) {
    contacts_->OnPushCard(account_id, card, same_name_contact);
  };
  contacts_notify.set_group_admin = [this](GroupAdminCard card) { contacts_->SetGroupAdminCard(std::move(card)); };
  contacts_notify.open_new_chat = [this]() { contacts_->OpenNewChatPage(); };
  contacts_notify.open_add_contact = [this]() { contacts_->OnAddContact(); };
  contacts_notify.message_contact = [this](const std::string& id) { contacts_->MessageContact(id); };
  // The member page opened from a 1:1 chat: its Block and Add are the chat menu's own (ChatPresenter).
  contacts_->BindStrangerBlocker([this](const std::string& account_id) { return chat_->BlockStranger(account_id); });
  contacts_->BindStrangerAdder([this](const std::string& account_id) { return chat_->AddStranger(account_id); });
  people_picker_->BindContactsNotify(contacts_notify); // a member's profile from the member list
  chat_->BindContactsNotify(std::move(contacts_notify));

  PeoplePickerNotifyPorts chat_people_picker_notify;
  chat_people_picker_notify.open_free = [this]() { people_picker_->OpenFree(); };
  chat_people_picker_notify.open_from_dm = [this](const std::string& id) { people_picker_->OpenFromDm(id); };
  chat_people_picker_notify.open_group_members = [this](const std::string& thread_id) {
    people_picker_->OpenForGroupMembers(thread_id);
  };
  chat_people_picker_notify.open_group_add_members = [this](const std::string& thread_id) {
    people_picker_->OpenForGroupAddMembers(thread_id);
  };
  chat_people_picker_notify.tap_group_member = [this](const std::string& thread_id, const std::string& identity) {
    people_picker_->TapGroupMember(thread_id, identity);
  };
  chat_people_picker_notify.offer_group_admin = [this](const std::string& thread_id, const std::string& sender) {
    people_picker_->OfferGroupAdmin(thread_id, sender);
  };
  chat_people_picker_notify.open_choose_targets = [this](PeoplePickerChooseOptions options, PeoplePickerChooseDone done,
                                                         std::function<void()> cancel) {
    people_picker_->OpenForResult(std::move(options), std::move(done), std::move(cancel));
  };
  chat_people_picker_notify.close_choose_targets = [this]() { people_picker_->CloseChooseTargets(); };
  chat_people_picker_notify.update_choose_preview = [this](std::vector<ChoosePreviewItem> items) {
    people_picker_->UpdateChoosePreviewItems(items);
  };
  chat_->BindPeoplePickerNotify(std::move(chat_people_picker_notify));

  EmojiPickerNotifyPorts emoji_notify;
  emoji_notify.open_insert = [this]() {
    emoji_picker_->OpenInsert({"draft-input",
                               [this](const std::string& emoji, const bool restore_focus) {
                                 chat_->InsertEmojiIntoDraft(emoji, restore_focus);
                               },
                               [this]() { chat_->EraseLastFromDraft(); }});
  };
  emoji_notify.open_insert_into = [this](EmojiField field) {
    emoji_picker_->OpenInsert({std::move(field.id),
                               [insert = std::move(field.insert)](const std::string& emoji, bool) { insert(emoji); },
                               std::move(field.erase_last)});
  };
  emoji_notify.open_react = [this](const std::string& message_id) {
    emoji_picker_->OpenReact(message_id,
                             [this, message_id](std::string emoji) { chat_->ReactWithEmoji(message_id, emoji); });
  };
  emoji_notify.close_if_open = [this]() {
    if (emoji_picker_->IsOpen()) {
      emoji_picker_->Close();
    }
  };
  chat_->BindEmojiPickerNotify(std::move(emoji_notify));

  PeoplePickerNotifyPorts call_people_picker_notify;
  call_people_picker_notify.open_for_group_call = [this](const std::string& thread_id, bool video_allowed) {
    people_picker_->OpenForGroupCall(thread_id, video_allowed);
  };
  call_people_picker_notify.open_for_call_add_guest = [this](const std::string& call_id) {
    people_picker_->OpenForCallAddGuest(call_id);
  };
  call_people_picker_notify.open_for_call_make_group = [this](const std::string& call_id) {
    people_picker_->OpenForCallMakeGroup(call_id);
  };
  call_->BindPeoplePickerNotify(std::move(call_people_picker_notify));

  if (![&] {
        StartupPhase phase("SetupChatController");
        return chat_->Setup(context);
      }()) {
    log().error << "SetupChatController failed";
    settings_->BindCommands({});
    settings_->BindShellNavigation({});
    settings_->BindShellFeedback({});
    contacts_->BindShellNavigation({});
    contacts_->BindShellFeedback({});
    contacts_->BindSurfaceNotify({});
    if (contacts_shell_bridge_) {
      contacts_shell_bridge_->Clear();
    }
    contacts_->BindContactsPorts({});
    contacts_->BindNodeUsers(nullptr);
    chat_->BindNodeUsers(nullptr);
    chat_->BindRefreshContact({});
    contacts_->BindSessionStore(nullptr);
    settings_->BindShowMyQr({});
    settings_->BindOpenHomeEdit({});
    settings_->BindNodes({}, {});
    nodes_.reset();
    chat_->BindShellNavigation({});
    chat_->BindShellFeedback({});
    chat_->BindReaderPages({});
    documents_->BindOpenElsewhere({});
    chat_->BindSurfaceNotify({});
    if (chat_shell_bridge_) {
      chat_shell_bridge_->Clear();
    }
    chat_->BindShellSetup({});
    chat_->BindConversationsFacade(nullptr);
    chat_->BindAgentPorts({});
    if (product_) {
      product_->BindAgentInbound({});
    }
    chat_->BindContactsNotify({});
    people_picker_->BindContactsNotify({});
    chat_->BindPeoplePickerNotify({});
    chat_->BindEmojiPickerNotify({});
    chat_->BindMessagingUi({});
    UserFeedback::BindPorts({});
    ShellFeedback::BindChromePorts({});
    contacts_->BindChatPorts({});
    people_picker_->BindChatPorts({});
    people_picker_->BindShellNavigation({});
    people_picker_->BindShellFeedback({});
    people_picker_->BindSurfaceNotify({});
    if (people_picker_shell_bridge_) {
      people_picker_shell_bridge_->Clear();
    }
    people_picker_->BindContactsPorts({});
    people_picker_->BindPickerPorts({});
    if (emoji_picker_) {
      emoji_picker_->FlushRecents();
      emoji_picker_->BindShellNavigation({});
      emoji_picker_->BindShellFeedback({});
      emoji_picker_->BindFlowCoordinator({});
    }
    if (ui_perf_) {
      settings_->BindOpenUiPerfTest({});
      settings_->BindSimulateChatsLink({});
      ui_perf_->BindShellNavigation({});
    }
    if (client_compat_) {
      client_compat_->BindCompatPorts({});
      client_compat_->BindShellFeedback({});
      client_compat_->BindSupportDiscovery({});
      client_compat_->BindSoftUpdateChanged({});
    }
    if (flow_) {
      flow_->BindShellNavigation({});
    }
    if (badges_) {
      badges_->BindSource({});
      badges_->BindShellNavigation({});
    }
    if (pin_gate_) {
      pin_gate_->BindShellPinGate({});
      pin_gate_->BindGateComplete({});
      pin_gate_->BindKeypad({});
      if (onboarding_) {
        onboarding_->BindPorts({});
      }
      if (account_gate_) {
        account_gate_->BindPorts({});
      }
    }
    if (call_) {
      call_->BindCallPorts({});
      call_->BindShellCallChrome({});
      call_->BindPeerLinkRefresh(nullptr);
      call_->BindPeoplePickerNotify({});
    }
    if (contacts_) {
      contacts_->BindCallActions({});
      contacts_->BindStrangerBlocker(nullptr);
      contacts_->BindStrangerAdder(nullptr);
    }
    if (chat_) {
      chat_->BindCallActions({});
      chat_->BindBadgeNotify({});
      chat_->BindUnlockEnsure({});
    }
    if (shell_) {
      shell_->BindCallActions({});
      shell_->BindPinGateActions({});
      shell_->BindFlowCoordinator({});
      shell_->BindAccountSheetBack({});
    }
    if (people_picker_) {
      people_picker_->BindCallActions({});
      people_picker_->BindUnlockEnsure({});
      people_picker_->BindFlowCoordinator({});
    }
    if (emoji_picker_) {
      emoji_picker_->BindFlowCoordinator({});
    }
    if (settings_) {
      settings_->BindUnlockEnsure({});
      settings_->BindPinPrompt({});
    }
    if (contacts_) {
      contacts_->BindUnlockEnsure({});
    }
    call_ui_.reset();
    if (unlock_gate_) {
      unlock_gate_->BindPorts({});
    }
    agent_sessions_.reset();
    ui::RemoveContext("main");
    ui::Shutdown();
    Backend::Shutdown();
    return false;
  }
  return true;
}

namespace {

/** UI demo app only: fixed fake data, written once per process before any controller reads the stores. */
bool SeedUiDemoDataOnce(ConversationsHub& messaging, SessionStore& store) {
  static DemoDataSeeder seeder;
  auto log = logging::getLogger("Application");
  auto deps = MakeDemoSeedDeps(messaging);
  if (!deps) {
    log.error << "Demo data not written: " << deps.error().message;
    return false;
  }
  // Home's widgets: missed calls in profile.db, and a couple of starred contacts when none is starred.
  const SqliteCallSessionStore calls(SqliteProfileDbPath(messaging.ProfileDataDir()));
  deps->calls = &calls;
  deps->star_contacts = [&store, &log](const std::vector<std::string>& ids) {
    ProfilePreferences prefs = store.Snapshot().profile_prefs;
    if (!prefs.starred_contacts.empty()) {
      return;
    }
    prefs.schema_version = ProfilePreferences::kSchemaVersion;
    prefs.starred_contacts = ids;
    if (auto saved = store.SaveProfilePrefs(prefs); !saved) {
      log.warning << "Demo stars not saved: " << saved.error().message;
    }
  };
  auto seeded = seeder.SeedOnce(*deps);
  if (!seeded) {
    log.error << "Demo data not written: " << seeded.error().message;
    return false;
  }
  return *seeded;
}

} // namespace

void Application::SeedAndRefreshUiDemo() {
  if (!SeedUiDemoDataOnce(Conversations(), store_)) {
    return; // already seeded, or failed (logged as an error by the seeder wrapper)
  }
  // The lists may already have loaded the empty stores: tell them (and the tab badges) about the new rows.
  chat_->OnMessagingReady();
  contacts_->Refresh();
  if (messaging_facade_) {
    messaging_facade_->NotifyThreadChanged();
  }
  if (badges_) {
    badges_->Refresh();
  }
}

void Application::PersistAccountSyncPending(const bool pending) {
  if (!store_.IsInitialized()) {
    return;
  }
  ProfilePreferences prefs = store_.Snapshot().profile_prefs;
  if (prefs.account_sync_pending == pending) {
    return;
  }
  prefs.account_sync_pending = pending;
  if (auto saved = store_.SaveProfilePrefs(prefs); !saved) {
    log().warning << "Account sync flag not saved: " << saved.error().message;
  }
}

void Application::ApplyAccountSyncView() {
  const AccountSyncView view = account_sync_.View();
  const bool syncing = view == AccountSyncView::Syncing;
  const bool delayed = view == AccountSyncView::Delayed;
  if (contacts_) {
    contacts_->SetAccountSync(syncing, delayed);
  }
  if (chat_) {
    chat_->SetAccountSync(syncing, delayed);
  }
}

void Application::ArmAccountSyncTimeout() {
  // The spinner never runs forever: after this the page says the sync is late (the next success still clears it).
  constexpr auto kSpinnerTimeout = std::chrono::seconds(60);
  AppRuntime::ScheduleCoordinatorOneShot(kSpinnerTimeout, [this, token = account_sync_.TimerToken()]() {
    AppRuntime::PostUI([this, token]() {
      account_sync_.OnTimeout(token);
      ApplyAccountSyncView();
    });
  });
}

void Application::OnAccountSyncResult(const AccountSyncResult result) {
  if (result == AccountSyncResult::CannotSync) {
    // Nothing is coming in this state (no recovery seed, not registered, signed out): the normal empty pages, not a
    // "Still syncing" line forever. A device taken off its account says so in its own notice.
    account_sync_retries_ = 0;
    account_sync_.OnSyncImpossible();
    PersistAccountSyncPending(false);
    ApplyAccountSyncView();
    return;
  }
  if (result == AccountSyncResult::Synced) {
    account_sync_retries_ = 0;
    account_sync_.OnSyncSucceeded();
    PersistAccountSyncPending(false); // also when the relaunch's opening has not marked it yet
    ApplyAccountSyncView();
    return;
  }
  account_sync_.OnSyncFailed();
  ApplyAccountSyncView();
  // "It will try again on its own": the 10-minute round is far off, so a pending account asks again sooner (three
  // times, 30 s apart) before leaving it to that round.
  constexpr int kMaxRetries = 3;
  if (account_sync_.Pending() && account_sync_retries_ < kMaxRetries) {
    ++account_sync_retries_;
    AppRuntime::ScheduleCoordinatorOneShot(std::chrono::seconds(30), [this, token = account_sync_.TimerToken()]() {
      AppRuntime::PostUI([this, token]() {
        if (messaging_ && account_sync_.Pending() && token == account_sync_.TimerToken()) {
          messaging_->PublishAccountLockerSoon();
        }
      });
    });
  }
}

void Application::WireHubCallbacks() {
  ConversationsHub& messaging = Conversations();
  const auto on_ready = [this]() {
    if constexpr (kUiDemoBuild) {
      SeedAndRefreshUiDemo(); // first and synchronous: chat_ and contacts_ read the rows right after
    }
    StoreCarriedGuestKey(); // before the chat page asks for a key: a reset keeps the one it had
    InboxArrivals::Instance().SetMessagingReady(true); // the background refresh asks (BackgroundRefreshRun)
    // The app's first one in the foreground starts the line; one in the background leaves it for the first return.
    chats_receiving_.MessagingReady(ChatsReceivingWatch::Clock::now(), os::AppShownNow());
    SyncChatsReceiving();
    {
      StartupPhase phase("ChatController::OnMessagingReady");
      chat_->OnMessagingReady();
    }
    {
      StartupPhase phase("CallController::OnMessagingReady");
      call_->OnMessagingReady();
    }
    RefreshAccountState(); // the account state and the network gates, for every path that made messaging ready
    contacts_->Refresh();
    if (nodes_) {
      nodes_->Refresh(); // Me's Nodes badge (invites to answer, payments due), and the engine's changes from now on
    }
    RefreshWindowTitle(); // an account was opened (start, new account, link, restore): its name is in the title strip
    // A chat database too old to upgrade was reset when it opened (D105): say so once.
    if (TakeChatStoreResetNotice(store_.Snapshot().profile_data_dir)) {
      UserFeedback::Note(Tr("settings.storage.chats_reset_too_old"));
    }
    if (messaging_facade_ && support_discovery_ && support_discovery_->enabled) {
      messaging_facade_->SetSupportAccountId(support_discovery_->account_id);
    }
    const ShellChromeSnapshot chrome = ProjectShellChromeSnapshot(shell_->State());
    if (chrome.nav_tab == NavTab::Me) {
      settings_->OnNavTabActivated();
    }
  };
  messaging.SetOnMessagingReady(on_ready);
  // A bootstrap unlock (--pin, PP_PIN, a compiled-in dev PIN, a restore) made messaging ready before this
  // callback existed, and its gate never shows a page: the account state is decided here, once the pages exist.
  if (messaging.IsMessagingReady()) {
    AppRuntime::PostUI([this]() { RefreshAccountState(); });
  }
  // The demo app unlocks at bootstrap, before this callback exists, so its ready event was already missed. The
  // controllers are not mounted yet and read the stores when they are: seeding now is early enough.
  if constexpr (kUiDemoBuild) {
    if (messaging.IsMessagingReady()) {
      SeedAndRefreshUiDemo();
    }
  }
  messaging.SetOnMeshReady([this]() {
    chat_->OnMeshReady();
    contacts_->Refresh();
    if (badges_) {
      badges_->Refresh();
    }
  });
  messaging.SetOnParticipantWake([this]() {
    if (call_) {
      call_->OnCallWake();
    }
  });
  messaging.SetOnReachabilityUpdated([this]() {
    AppRuntime::PostUI([this]() {
      const mesh::ReachabilitySnapshot snap = messaging_facade_->Reachability();
      if (snap.status == mesh::ReachabilityStatus::Reachable) {
        ProfilePreferences prefs = store_.Snapshot().profile_prefs;
        if (!prefs.reachability_nudge_acked_status.empty()) {
          prefs.reachability_nudge_acked_status.clear();
          prefs.schema_version = ProfilePreferences::kSchemaVersion;
          (void)store_.SaveProfilePrefs(prefs);
        }
      }
      settings_->SyncReachability();
      if (badges_) {
        badges_->Refresh();
      }
    });
  });
  // The Chats header's status line: the OS monitor reports on its own thread, the shell updates on the UI thread.
  // Network + relay poll are combined in the hub (#175); this fires on a change from the monitor / poll / timer threads.
  messaging.SetOnLinkStateChanged([this](const ConversationsHub::LinkState state) {
    AppRuntime::PostUI([this, state]() {
      if (!shell_) {
        return;
      }
      switch (state) {
        case ConversationsHub::LinkState::Online:
          shell_->SetChatsLink(ChatsLink::Online);
          break;
        case ConversationsHub::LinkState::Connecting:
          shell_->SetChatsLink(ChatsLink::Connecting);
          break;
        case ConversationsHub::LinkState::Offline:
          shell_->SetChatsLink(ChatsLink::Offline);
          break;
        case ConversationsHub::LinkState::Unknown:
          shell_->SetChatsLink(ChatsLink::Unknown);
          break;
      }
      // "Receiving messages…" counts its time only while online; a reconnect never starts it.
      chats_receiving_.LinkOnline(ChatsReceivingWatch::Clock::now(), state == ConversationsHub::LinkState::Online);
      SyncChatsReceiving();
    });
  });
  messaging.SetOnPeerIconsChanged([this]() {
    // A burst of icons (a group's members) is one refresh: the flag is cleared when the posted task runs.
    if (peer_icons_refresh_posted_.exchange(true)) {
      return;
    }
    AppRuntime::PostUI([this]() {
      peer_icons_refresh_posted_ = false;
      if (settings_) {
        settings_->OnOwnIconChanged(); // our own photo, when another device of the account set it
      }
      if (contacts_) {
        contacts_->Refresh();
        contacts_->RefreshMemberIcon(
            [this](const std::string& identity) { return Conversations().IdentityIconLocalPath(identity); });
      }
      if (chat_) {
        chat_->OnPeerIconsChanged();
      }
      if (call_) {
        call_->RefreshPendingRing();
      }
    });
  });
  messaging.SetOnAccountSyncResult([this](const AccountSyncResult result) {
    AppRuntime::PostUI([this, result]() { OnAccountSyncResult(result); }); // a worker thread → the UI thread
  });
  messaging.SetOnContactsChanged([this]() {
    // Whoever changed the address book, on whatever thread: every list of people on screen (New chat, Contacts, the
    // blocked list) shows it at once. A burst (an import, a card and its profile) is one rebuild.
    if (contacts_sync_posted_.exchange(true)) {
      return;
    }
    AppRuntime::PostUI([this]() {
      contacts_sync_posted_ = false;
      if (contacts_) {
        contacts_->OnContactsChanged();
      }
    });
  });
}

void Application::WireCloseChoice() {
  DesktopWindowChrome::SetCloseChoiceProvider(
      [this]() { return CloseChoiceFromId(store_.Snapshot().machine_prefs.close_action); });
  shell_->BindCloseChoice([this](const WindowCloseChoice choice) {
    const CloseChoice chosen = choice == WindowCloseChoice::Quit ? CloseChoice::Quit : CloseChoice::Background;
    if (auto saved = SaveCloseAction(store_, CloseChoiceId(chosen)); !saved) {
      log().warning << "close choice not saved: " << saved.error().message;
    }
  });
  if (tray_ || !CloseChoiceApplies(Platform::IsDesktop(), std::strcmp(Platform::OsName(), "macos") == 0)) {
    return;
  }
  // No tray (no GTK / AppIndicator libraries, no tray host) is normal: the close button then minimizes as before.
  tray_ = std::make_unique<TrayIcon>(MakeSdlTrayBackend(kAppIconAsset));
  TrayMenuSpec spec;
  spec.tooltip = kProductName;
  spec.show_label = Tr("tray.show");
  spec.quit_label = Tr("tray.quit");
  spec.on_show = []() { DesktopWindowChrome::RaiseAndFocus(); };
  spec.on_quit = []() { DesktopWindowChrome::Quit(); };
  DesktopWindowChrome::SetTrayAvailable(tray_->Start(spec));
}

void Application::WireHubLifecycle(ui::Context* context, const BootstrapResult& bootstrap) {
  ShellHost& shell = *shell_;
  ChatSessionPorts chat_ports;
  chat_ports.select_thread = [this](const std::string& id) { chat_->OnSelectThread(id); };
  chat_ports.open_new_group = [this]() { people_picker_->OpenFree(); };
  chat_ports.new_ai_chat = [this]() { chat_->StartNewAiChat(); };
  contacts_->BindChatPorts(chat_ports);
  people_picker_->BindChatPorts(std::move(chat_ports));

  WireShellPresentationEvents(shell, badges_.get(), *settings_, *contacts_, *people_picker_, *documents_, *chat_,
                              ui_perf_.get(), *qr_full_);
  shell_->SetOnBottomChromeDismissed([this]() {
    if (emoji_picker_) {
      emoji_picker_->Close();
    }
  });
  // Escape (not the system Back) in the composer: cancel this chat's queued AI question / stop its turn (B112).
  PlatformNavigation::SetEscapeKeyHandler([this]() {
    switch (chat_->OnComposerEscape()) {
      case ChatController::ComposerEscape::Handled:
        return 1;
      case ChatController::ComposerEscape::Idle:
        return 2;
      case ChatController::ComposerEscape::NotInComposer:
        break;
    }
    return 0;
  });

  // After chat exists: fan-out config/prefs, then own hub lifecycle callbacks (not ChatController).
  config_apply_->InstallListeners();

  WireHubCallbacks();

  LocalizationService::Instance().AddLanguageChangeListener([this](const std::string& /*resolved*/) {
    settings_->RefreshLocalizedChrome();
    ViewCatalog::ClearCache();
    shell_->RequestSyncLayout(true);
    if (auto* ctx = ui::GetContext("main")) {
      ApplyUiDocumentLanguage(ctx);
    }
  });

  WireCloseChoice();
  shell_->SetSafeAreaInsetsFromPrefs(bootstrap.machine_prefs.safe_area.top, bootstrap.machine_prefs.safe_area.bottom);
  shell_->RefreshSafeAreaInsets(context);
  RefreshWindowTitle(); // plain PP until an account with a name is open
  shell_->SyncChromeMaterialPrefs(bootstrap.profile_prefs.reduce_transparency,
                                  bootstrap.profile_prefs.compact_chrome_frost);
  shell_->SetSidebarPrefs(bootstrap.profile_prefs.sidebar_width_dp, bootstrap.profile_prefs.sidebar_collapsed);
  shell_->SetOnSidebarChanged([this](int width_dp, bool collapsed) {
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    if (prefs.sidebar_width_dp == width_dp && prefs.sidebar_collapsed == collapsed) {
      return;
    }
    prefs.sidebar_width_dp = width_dp;
    prefs.sidebar_collapsed = collapsed;
    prefs.schema_version = ProfilePreferences::kSchemaVersion;
    (void)store_.SaveProfilePrefs(prefs);
  });
  // Developer builds only: config.json's `dev_mascot_date` pretends today is that day for the mascot's look (a holiday
  // look seen before its day); the others ignore it. A test build may bake a date in (CMake PP_DEV_MASCOT_DATE, never
  // set for release builds); the config key still wins.
  SetMascotDateOverride(MascotDateOverride(bootstrap.config.dev_mascot_date, kDevToolsBuild, kDevMascotDate));
  // Downloaded looks (MascotPackController): the cached pack before the first frame; the fetch a while after it, from
  // its sources in order. Today one: the home provider's HTTP address (MascotPackHttpSource; under the selected backend
  // table's client-compat address), a mirror whose files are verified like any source's. The cache belongs to the
  // build's root keys, not to the backend. Only `Accept` is sent, over public HTTPS (HttpClient sets no User-Agent);
  // never in the UI demo (no backend) and never while the build has no root key (nothing fetched could be taken).
  {
    MascotPackController::Ports ports;
    ports.data_dir = bootstrap.data_dir;
    if constexpr (!kUiDemoBuild) {
      MascotPackHttpGet get = [](const MascotPackHttpRequest& request) {
        MascotPackHttpResponse got;
        auto response = HttpClient::Get(request.url, request.headers, request.max_bytes,
                                        HttpTimeout{.total_s = request.timeout_s}, /*restrict_to_public_https=*/true);
        if (!response) {
          got.error = response.error().message;
          return got;
        }
        got.status = response->status_code;
        got.body = std::move(response->body);
        return got;
      };
      if (auto home = MascotPackHttpSource(pp::core::ActiveBackendTable().client_compat_url, std::move(get))) {
        ports.sources.push_back(std::move(*home));
      }
    }
    ports.act_playing = [this]() { return shell_ && shell_->MascotActPlaying(); };
    shell_->SetOnMascotPackRefused([this]() { mascot_packs_->OnEngineRefused(); });
    // Test builds only: a local pack previewed instead (config.json `dev_mascot_pack`, CMake PP_DEV_MASCOT_PACK).
    if (const std::string preview =
            MascotPackPreviewPath(bootstrap.config.dev_mascot_pack, kDevToolsBuild, kDevMascotDate, kDevMascotPack);
        !preview.empty()) {
      (void)mascot_packs_->StartPreview(std::move(ports), preview);
    } else {
      mascot_packs_->Start(std::move(ports));
    }
  }
  // Phone AI dot (DESIGN-pp-ui §8.14): on / look / size follow Me → AI assistant through ConfigApplyBridge; where it rests
  // is written here after a drag. A tap opens the ask-AI panel; it keeps off Me → Account & security.
  shell_->SetAiDot(bootstrap.profile_prefs.ai_dot_shown, bootstrap.profile_prefs.ai_dot_look,
                   bootstrap.profile_prefs.ai_dot_size);
  shell_->SetAiDotPlace(bootstrap.profile_prefs.ai_dot_left, bootstrap.profile_prefs.ai_dot_y_permille,
                        bootstrap.profile_prefs.ai_dot_tucked);
  shell_->SetOnAiDotTap([this]() { chat_->OpenAskAiFromDot(); });
  shell_->SetOnAiDotMoved([this](const bool left, const int y_permille, const bool tucked) {
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    if (prefs.ai_dot_left == left && prefs.ai_dot_y_permille == y_permille && prefs.ai_dot_tucked == tucked) {
      return;
    }
    prefs.ai_dot_left = left;
    prefs.ai_dot_y_permille = y_permille;
    prefs.ai_dot_tucked = tucked;
    prefs.schema_version = ProfilePreferences::kSchemaVersion;
    (void)store_.SaveProfilePrefs(prefs);
  });
  shell_->SetSecretPage(
      [this]() { return shell_->State().nav_tab == NavTab::Me && settings_->ShowsSecuritySection(); });
  shell_->SetScreenProtectionOn([this]() { return store_.Snapshot().profile_prefs.screen_protection; });
  // The chat open in the wide layout's main pane: the call's picture shows only in the call's own chat.
  shell_->SetOpenChatThread(
      [this]() { return messaging_facade_ ? messaging_facade_->ActiveThreadId() : std::string(); });
  shell_->SetSecretLegible(
      [this]() { return shell_->State().nav_tab == NavTab::Me && settings_->ShowsRecoveryPhrase(); });
  shell_->SetAuxiliaryWidthPref(bootstrap.profile_prefs.auxiliary_width_dp);
  shell_->SetOnAuxiliaryWidthChanged([this](int width_dp) {
    ProfilePreferences prefs = store_.Snapshot().profile_prefs;
    if (prefs.auxiliary_width_dp == width_dp) {
      return;
    }
    prefs.auxiliary_width_dp = width_dp;
    prefs.schema_version = ProfilePreferences::kSchemaVersion;
    (void)store_.SaveProfilePrefs(prefs);
  });

  ApplyUiDocumentLanguage(context);
}

bool Application::Initialize(const char* window_title) {
  if (initialized_) {
    return true;
  }

  if (!store_.IsInitialized()) {
    log().error << "SessionStore not initialized";
    return false;
  }

  const BootstrapResult& bootstrap = store_.Snapshot();

  const int width = bootstrap.machine_prefs.window.width;
  const int height = bootstrap.machine_prefs.window.height;

  int window_width = width;
  int window_height = height;
  if (Platform::IsMobile()) {
    ResolveMobileWindowSize(window_width, window_height);
  }

  log().info << "Initializing (" << window_width << "x" << window_height << ")";

  ui::Context* context = nullptr;
  if (!InitializeUiHost(window_title, window_width, window_height, bootstrap, context)) {
    return false;
  }

  const SettingsToolPorts settings_tool_ports = WireSettings(context);
  WireShellPresenters(settings_tool_ports);
  WireCalls();
  WireUnlockPinAndFlow();
  WireAgentAndConfig();
  if (!MountPresenters(context)) {
    return false;
  }
  WireHubLifecycle(context, bootstrap);

  log().info << "Initialization complete";
  initialized_ = true;
  return true;
}

void Application::Run() {
  if (!initialized_) {
    return;
  }

  auto* context = ui::GetContext("main");
  if (!context) {
    return;
  }

  int skip_log_countdown = 0;
  bool logged_first_present = false;
  // B79: a launch that never presents its first frame (black screen) left no trace. If nothing was
  // presented 8 s after entering the loop, every thread prints its stack to stderr.
  auto first_present_seen = std::make_shared<std::atomic<bool>>(false);
  std::thread([first_present_seen]() {
    std::this_thread::sleep_for(std::chrono::seconds(8));
    if (first_present_seen->load()) {
      return;
    }
    logging::getLogger("startup").error << "no first present 8 s after entering the run loop; dumping thread stacks";
    os::DumpAllThreadStacks();
  }).detach();
  constexpr int64_t kSlowFrameMs = 50; // three 60 Hz frames
  auto last_slow_frame_line = std::chrono::steady_clock::time_point{};
  int slow_frames_skipped = 0;
#if UI_SDL_VERSION_MAJOR >= 3
  // Live layout+Present while the OS modal resize loop blocks Poll/WaitEvent.
  Backend::SetLiveResizeHandler(context, [this](ui::Context* ctx) {
    if (!ctx)
      return;
    Backend::SyncContext(ctx);
    shell_->Update(ctx);
    ctx->Update();
    chat_->AfterLayout();
    emoji_picker_->AfterLayout();
    shell_->NotifyFrameEnd(ctx);
    if (!Backend::CanRender())
      return;
    Backend::BeginFrame();
    ctx->Render();
    const bool presented = Backend::PresentFrame();
    shell_->NotifyFramePresented(presented, AppLifecycle::IsForeground());
  });
#endif
  while (true) {
    // Belt-and-suspenders: tasks already queued before this iteration (or wake missed).
    // Primary path is SetUIWakeCallback → RequestForceFrame on every PostUI.
    if (AppRuntime::HasPendingUITasks()) {
      Backend::RequestForceFrame();
    }
    // Nothing drawn (a phone in the background, a hidden window): the loop waits for an event, a task or a wake, not for
    // the screen's next update.
    const bool draws_this_turn =
        ShouldDrawFrame(Platform::IsMobile(), AppLifecycle::IsForeground(), DesktopWindowChrome::IsHidden());
    if (!Backend::ProcessEvents(context, ProcessKeyDown, true, draws_this_turn)) {
      break;
    }
    UiCostCounters::Instance().AddLoop();
    // The frame's work starts with the posted UI tasks: that is where a new message's display sync runs.
    const auto frame_started = std::chrono::steady_clock::now();
    const bool count_slow_frame = logged_first_present; // false for the first presented frame (startup)
    if (AppRuntime::HasPendingUITasks()) {
      UiCostCounters::Instance().AddUiTaskTurn(); // RunUITasks does not say how many it ran
    }
    AppRuntime::RunUITasks();
    const auto tasks_done = std::chrono::steady_clock::now();

    if (shell_->State().nav_tab == NavTab::Me) {
      settings_->Tick();
    }
    // The contact page and the Add contact page also tick while open over another tab (edits, close, the search).
    if (ShouldTickContacts(shell_->State().nav_tab, contacts_->ContactsPageOpen() || contacts_->DetailPageOpen(),
                           contacts_->AddContactPageOpen())) {
      contacts_->Tick();
    }
    {
      UiCostTimer timer(&UiCostCounters::AddCallTickUs);
      call_->Tick();
    }
    if (chats_receiving_.Receiving()) {
      chats_receiving_.Tick(ChatsReceivingWatch::Clock::now()); // its end: within an idle frame's wait (≤ 2 s)
      SyncChatsReceiving();
    }
    qr_scan_->Tick();
    pin_gate_->Tick(); // the link code's 15 minutes, the camera's 30 seconds
    avatar_crop_->Tick();
    picture_viewer_->Tick();
    SdlAppEvents::TickDrop(); // the drop hint's one second
    {
      UiCostTimer timer(&UiCostCounters::AddChatUpdateUs);
      chat_->Update();
    }
    ContextMenuHost::Instance().Update();
    {
      UiCostTimer timer(&UiCostCounters::AddShellUpdateUs);
      shell_->Update(context);
    }
    {
      UiCostTimer timer(&UiCostCounters::AddCtxUpdateUs);
      context->Update();
    }
    const auto layout_done = std::chrono::steady_clock::now();
    chat_->AfterLayout();
    emoji_picker_->AfterLayout();
    // After Context::Update (which resets next_update_timeout): arm power-save for shell timers.
    shell_->NotifyFrameEnd(context);
    qr_scan_->NotifyFrameEnd();
    avatar_crop_->NotifyFrameEnd();
    picture_viewer_->NotifyFrameEnd();
    // A phone in the background: events and posted tasks run above, nothing draws (B127).
    // A desktop window the close button hid (macOS) draws nothing either, and draws again on the first frame after it is shown.
    const bool draw_frame =
        ShouldDrawFrame(Platform::IsMobile(), AppLifecycle::IsForeground(), DesktopWindowChrome::IsHidden());
    // Skip Clear/Present when the Android EGL surface is gone or size is not ready yet.
    if (draw_frame && Backend::CanRender()) {
      const auto draw_started = std::chrono::steady_clock::now(); // after AfterLayout / NotifyFrameEnd
      Backend::BeginFrame();
      context->Render();
      // Our own work ends here. Present can block on vsync or an occluded window, which is not jank.
      const auto draw_done = std::chrono::steady_clock::now();
      const bool presented = Backend::PresentFrame();
      shell_->NotifyFramePresented(presented, AppLifecycle::IsForeground() && !DesktopWindowChrome::IsHidden());
      if (mascot_packs_) {
        mascot_packs_->OnFramePresented(); // the downloaded looks drawn got through a frame: the crash guard clears
      }
      if (ui_perf_ && ui_perf_->IsOpen()) {
        ui_perf_->OnFrame(std::chrono::steady_clock::now()); // engine test page: frame-to-frame timing
      }
      if (!logged_first_present) {
        first_present_seen->store(true);
        StartupMark("first_present");
        MetricsLine("app.start")
            .Add("first_present_ms", static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                              std::chrono::steady_clock::now() - StartupEpoch())
                                                              .count()))
            .Emit();
        logged_first_present = true;
        first_present_ms_.store(MsSinceStartup());
        if (debug_call_tap_delay_ms_ > 0) {
          // The timer fires on the coordinator; the tap is recorded on the UI thread (nothing captured: it only touches
          // the process-wide PendingNotificationTap, and a post after teardown is dropped).
          AppRuntime::ScheduleCoordinatorOneShot(std::chrono::milliseconds(debug_call_tap_delay_ms_),
                                                 []() { AppRuntime::PostUI([]() { RecordDebugCallTap(); }); });
        }
        if (ui_perf_ && UiPerfTestController::OpenAtStartupRequested()) {
          AppRuntime::PostUI([this]() { ui_perf_->Open(); }); // --ui-perf-test
        }
        AppRuntime::PostUI([this]() {
          OnFirstPresentDeferredStartup(*client_compat_, *unlock_gate_, MakeShellNavigationPorts(*shell_));
          if (mascot_packs_) {
            mascot_packs_->OnFirstPresent();
          }
        });
      }
      skip_log_countdown = 0;
      // A frame whose own work took long enough to be felt (UI tasks + update/layout + draw; waiting for
      // the swap is left out). The first presented
      // frame is not counted, and at most one line a second is written, carrying how many were skipped.
      const auto frame_done = std::chrono::steady_clock::now();
      UiFrameStats::AddFrame(std::chrono::duration_cast<std::chrono::microseconds>(layout_done - tasks_done).count(),
                             std::chrono::duration_cast<std::chrono::microseconds>(draw_done - draw_started).count());
      const auto frame_ms = std::chrono::duration_cast<std::chrono::milliseconds>(draw_done - frame_started).count();
      if (count_slow_frame && frame_ms >= kSlowFrameMs) {
        UiFrameStats::AddSlowFrame();
        if (frame_done - last_slow_frame_line >= std::chrono::seconds(1)) {
          MetricsLine("ui.slow_frame")
              .Add("ms", static_cast<int64_t>(frame_ms))
              .Add("tasks_ms",
                   static_cast<int64_t>(
                       std::chrono::duration_cast<std::chrono::milliseconds>(tasks_done - frame_started).count()))
              .Add("layout_ms",
                   static_cast<int64_t>(
                       std::chrono::duration_cast<std::chrono::milliseconds>(layout_done - tasks_done).count()))
              .Add("draw_ms",
                   static_cast<int64_t>(
                       std::chrono::duration_cast<std::chrono::milliseconds>(draw_done - draw_started).count()))
              .Add("skipped", static_cast<int64_t>(slow_frames_skipped))
              .Emit();
          last_slow_frame_line = frame_done;
          slow_frames_skipped = 0;
        } else {
          ++slow_frames_skipped;
        }
      }
    } else if (draw_frame && skip_log_countdown-- <= 0) {
      log().warning << "CanRender=false; skipping frame (docs=" << context->GetNumDocuments() << ")";
      skip_log_countdown = 120;
    }
  }
#if UI_SDL_VERSION_MAJOR >= 3
  Backend::SetLiveResizeHandler(nullptr, nullptr);
#endif
}

void Application::Shutdown() {
  if (shutdown_run_) {
    return; // main's call, then the destructor's: once (a leaked stack stays untouched, shutdown_run_)
  }
  shutdown_run_ = true;
  if (mascot_packs_) {
    mascot_packs_->OnBackground(); // a normal quit: the look pack's crash guard is cleared
  }
  if (emoji_picker_) {
    emoji_picker_->FlushRecents();
  }
  StartupMark("shutdown_begin");
  StartupPhase shutdown_total("Application::Shutdown");
  StopGraceTimer();
  AppLifecycle::RemoveListener(grace_foreground_listener_);
  AppLifecycle::RemoveListener(grace_background_listener_);
  AppLifecycle::RemoveListener(attentive_listener_);
  AppLifecycle::RemoveListener(remote_notification_listener_);
  remote_notification_listener_ = 0;
  BackgroundRefresh::SetHandlers({}, {}); // a task still on ends as failed at its expiry
  PlatformLifecycleEvents::RemoveListener(bg_refresh_background_listener_);
  bg_refresh_background_listener_ = 0;
  bg_refresh_.reset();
  PlatformLifecycleEvents::RemoveListener(receiving_background_listener_);
  PlatformLifecycleEvents::RemoveListener(receiving_foreground_listener_);
  PlatformLifecycleEvents::RemoveListener(receiving_active_listener_);
  InboxArrivals::Instance().RemoveListener(receiving_arrivals_listener_);
  receiving_background_listener_ = 0;
  receiving_foreground_listener_ = 0;
  receiving_active_listener_ = 0;
  receiving_arrivals_listener_ = 0;
  grace_foreground_listener_ = 0;
  grace_background_listener_ = 0;
  attentive_listener_ = 0;
  AppRuntime::BeginShutdown();
  DesktopWindowChrome::SetTrayAvailable(false);
  tray_.reset();
  // Idempotent with Backend::RequestExit — ensures window is gone before joins even if
  // Shutdown is invoked without going through RequestExit (failed Initialize, tests).
  Backend::HideWindow();
  StartupMark("shutdown_window_hidden");
  // Arm the product's exit deadline before joining an OS camera open (which may be in a driver).
  if (qr_full_) {
    qr_full_->Shutdown();
    qr_full_->BindShellNavigation({});
    qr_full_->BindFlowCoordinator({});
  }
  if (avatar_crop_) {
    avatar_crop_->Shutdown();
    avatar_crop_->BindShellNavigation({});
    avatar_crop_->BindFlowCoordinator({});
  }
  if (picture_viewer_) {
    picture_viewer_->Close();
    picture_viewer_->BindShellNavigation({});
    picture_viewer_->BindFlowCoordinator({});
    picture_viewer_->BindCovered({});
  }
  if (qr_scan_) {
    qr_scan_->Shutdown();
    qr_scan_->BindShellNavigation({});
    qr_scan_->BindFlowCoordinator({});
    qr_scan_->BindShowMyQr({});
  }
  contacts_->BindScanPorts({});
  contacts_->BindRelayLinkOffer({});
  contacts_->BindAccountPorts({});
  contacts_->BindCallActions({});
  contacts_->BindStrangerBlocker(nullptr);
  contacts_->BindStrangerAdder(nullptr);
  shell_->BindScanAction({});

  // Cheap context flags for dogfood latency diagnosis (grep [startup] shutdown_context).
  {
    const bool call_active = product_ != nullptr && product_->Calls().Stack().HasActiveLocalCall();
    const bool connect_inflight = product_ != nullptr && product_->Calls().Stack().IsConnectWorkerInflight();
    const size_t worker_queued = AppRuntime::IsRunning() ? AppRuntime::WorkerTotalQueuedCount() : 0;
    StartupLog().info << "[startup] shutdown_context call_active=" << (call_active ? 1 : 0)
                      << " connect_inflight=" << (connect_inflight ? 1 : 0) << " worker_queued=" << worker_queued
                      << " shutdown_gen=" << AppRuntime::ShutdownGeneration();
  }
  settings_->BindCommands({});
  settings_->BindShellNavigation({});
  settings_->BindShellFeedback({});
  contacts_->BindShellNavigation({});
  contacts_->BindShellFeedback({});
  contacts_->BindSurfaceNotify({});
  if (contacts_shell_bridge_) {
    contacts_shell_bridge_->Clear();
  }
  contacts_->BindContactsPorts({});
  contacts_->BindNodeUsers(nullptr);
  chat_->BindNodeUsers(nullptr);
  chat_->BindShellNavigation({});
  chat_->BindShellFeedback({});
  chat_->BindSurfaceNotify({});
  if (chat_shell_bridge_) {
    chat_shell_bridge_->Clear();
  }
  chat_->BindShellSetup({});
  chat_->BindConversationsFacade(nullptr);
  chat_->BindAgentPorts({});
  if (product_) {
    product_->BindAgentInbound({});
  }
  chat_->BindContactsNotify({});
  people_picker_->BindContactsNotify({});
  chat_->BindPeoplePickerNotify({});
  chat_->BindEmojiPickerNotify({});
  chat_->BindMessagingUi({});
  UserFeedback::BindPorts({});
  ShellFeedback::BindChromePorts({});
  contacts_->BindChatPorts({});
  people_picker_->BindChatPorts({});
  people_picker_->BindShellNavigation({});
  people_picker_->BindShellFeedback({});
  people_picker_->BindSurfaceNotify({});
  if (people_picker_shell_bridge_) {
    people_picker_shell_bridge_->Clear();
  }
  if (emoji_picker_) {
    emoji_picker_->BindShellNavigation({});
    emoji_picker_->BindShellFeedback({});
    emoji_picker_->BindFlowCoordinator({});
  }
  people_picker_->BindContactsPorts({});
  people_picker_->BindPickerPorts({});
  if (client_compat_) {
    client_compat_->BindCompatPorts({});
    client_compat_->BindShellFeedback({});
    client_compat_->BindSupportDiscovery({});
  }
  if (flow_) {
    flow_->BindShellNavigation({});
  }
  if (badges_) {
    badges_->BindSource({});
    badges_->BindShellNavigation({});
  }
  if (pin_gate_) {
    pin_gate_->BindShellPinGate({});
    pin_gate_->BindGateComplete({});
  }
  if (call_) {
    call_->BindCallPorts({});
    call_->BindShellCallChrome({});
    call_->BindPeerLinkRefresh(nullptr);
    call_->BindPeoplePickerNotify({});
    call_->BindPinLocked({});
    call_->BindCallUiShown({});
  }
  if (chat_) {
    chat_->BindCallActions({});
    chat_->BindBadgeNotify({});
    chat_->BindUnlockEnsure({});
  }
  if (shell_) {
    shell_->BindCallActions({});
    shell_->BindPinGateActions({});
    shell_->BindFlowCoordinator({});
    shell_->BindAccountSheetBack({});
  }
  if (people_picker_) {
    people_picker_->BindCallActions({});
    people_picker_->BindUnlockEnsure({});
    people_picker_->BindFlowCoordinator({});
  }
  if (settings_) {
    settings_->BindUnlockEnsure({});
  }
  if (contacts_) {
    contacts_->BindUnlockEnsure({});
  }
  IncomingLink::SetHandler({});
  call_ui_.reset();
  shell_->BindStatusbar({});
  PeoplePickerController::ClearInstance();
  ContactsController::ClearInstance();
  g_input_coordinator = nullptr;
  if (unlock_gate_) {
    unlock_gate_->BindPorts({});
  }

  if (messaging_) {
    messaging_->SetOnMessagingReady(nullptr);
    messaging_->SetOnMeshReady(nullptr);
    messaging_->SetOnReachabilityUpdated(nullptr);
    messaging_->SetOnLinkStateChanged(nullptr);
    messaging_->SetOnPeerIconsChanged(nullptr);
    messaging_->SetOnContactsChanged(nullptr);
    messaging_->SetOnAccountSyncResult(nullptr);
    messaging_->SetOnParticipantWake(nullptr);
  }

  // Join notification watcher first so it cannot PostTask during teardown, and
  // so process exit does not std::terminate on an unjoined std::thread.
  {
    StartupPhase phase("Shutdown::LocalNotifier");
    ILocalNotifier::Instance().Shutdown();
  }

  if (initialized_) {
#if UI_SDL_VERSION_MAJOR >= 3
    Backend::SetLiveResizeHandler(nullptr, nullptr);
#endif
    {
      StartupPhase phase("Shutdown::ChatController");
      chat_->Shutdown();
    }
    agent_sessions_.reset();

    // Join ringtone before AbortCallMedia / SDL_Quit — accept-dialog quit left the playback
    // worker holding the device (async Stop is Accept-safe and does not join).
    if (call_) {
      StartupPhase phase("Shutdown::CallRingtone");
      call_->PrepareForShutdown();
    }

    // RequestShutdown first so an in-flight EnsureMessagingReady does not finish StartMesh during
    // join. It already AbortCallMediaForShutdown (PrepareForTeardown is non-blocking). Then
    // StopMesh via ShutdownMessaging joins MeshPump while AppRuntime is up.
    if (product_) {
      StartupPhase phase("Shutdown::RequestShutdown");
      product_->RequestShutdown(); // through the session: messaging, then its participants unblocked
      StartupMark("shutdown_abort_call_media_done");
    }
    // Owners post raw `this` to workers / coordinator / UI; let queued work (e.g. call_leave)
    // finish and close the runtime gate before freeing them (THREADING.md § Teardown quiesce).
    const bool quiesced = [&] {
      StartupPhase phase("Shutdown::QuiesceRuntime");
      return AppRuntime::QuiesceForTeardown(kQuitQuiesceBudget);
    }();
    if (quiesced) {
      StartupPhase phase("Shutdown::MessagingAndMesh");
      ShutdownMessaging();
    } else if (product_) {
      // Work still running may touch messaging: persist, then keep the whole session alive until exit.
      log().warning << "Shutdown: runtime work still running — skipping messaging teardown";
      product_->FlushForExit();
      (void)product_.release();
    }
    StartupMark("shutdown_stop_mesh_done");
    if (AppRuntime::IsRunning()) {
      StartupPhase phase("Shutdown::AppRuntime");
      AppRuntime::Shutdown();
    }
    StartupMark("shutdown_runtime_join_done");

    AppRuntime::RunUITasks();

    {
      StartupPhase phase("Shutdown::RmlUi");
      ui::RemoveContext("main");
#ifdef PP_ENABLE_DEBUGGER
      ui::Debugger::Shutdown();
#endif
      ui::Shutdown();
      harfbuzz_font_engine_.reset();
    }
    AppRuntime::SetUIWakeCallback(nullptr);
    {
      // Released call-media / ringtone leases close on the device thread — finish before SDL_Quit.
      StartupPhase phase("Shutdown::MediaDevices");
      if (!MediaDeviceArbiter::ShutdownDefault(kQuitMediaDevicesBudget)) {
        log().warning << "Shutdown: media device closes still running — detached";
      }
    }
    {
      StartupPhase phase("Shutdown::Backend");
      Backend::Shutdown();
    }
    StartupMark("shutdown_backend_quit_done");

    log().info << "Shutdown complete";
    StartupMark("shutdown_complete");
    initialized_ = false;
  } else {
    // Initialize may have failed after Bootstrap left hub/secrets open.
    if (call_) {
      call_->PrepareForShutdown();
    }
    if (product_) {
      product_->RequestShutdown();
      product_->AbortParticipantsForShutdown();
    }
    ShutdownMessaging();
    if (AppRuntime::IsRunning()) {
      StartupPhase phase("Shutdown::AppRuntime");
      AppRuntime::Shutdown();
    }
  }

  // Always tear down runners — Initialize may have started them before failing.
  {
    StartupPhase phase("Shutdown::AppRuntimeUI");
    AppRuntime::ShutdownUI();
  }
  if (AppRuntime::IsRunning()) {
    StartupPhase phase("Shutdown::AppRuntime");
    AppRuntime::Shutdown();
  }
}

} // namespace pbr
