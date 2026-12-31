#include "product/CallsParticipant.h"

#include "core/net/AccountKeyResolver.h"
#include "core/types/Localized.h"

#include "storage/ProfileStorage.h"
#include "calls/CallSessionLogic.h"
#include "calls/CallSessionQueries.h"
#include "conversation/LiveSessionConversation.h"
#include "calls/hub/CallSessionManager.h"
#include "calls_binding/CallBilling.h"
#include "calls_binding/CallChats.h"
#include "calls_binding/CallControlFamily.h"
#include "calls_binding/CallDelivery.h"
#include "calls_binding/CallWords.h"
#include "messaging/hub/ConversationsHub.h"
#include "product/ProductStack.h"
#include "common/runtime/AppRuntime.h"
#include "common/Logger.h"

#include <algorithm>
#include <memory>
#include <utility>
#include "product/types/Names.h"

namespace pp::dude::product {

bool OwnAccountDeviceOrUnknown(const std::optional<std::vector<std::string>>& devices, const std::string& peer_id) {
  return !devices || std::ranges::find(*devices, peer_id) != devices->end();
}

namespace {

logging::Logger& CallsLog() {
  static logging::Logger logger = logging::getLogger("CallsParticipant");
  return logger;
}

/**
 * The call stack's view of the session and its messaging part: the profile's stores (the session's, open while the
 * sessions built on them are: they are reset before the profile closes), the system-control registry (the session's,
 * for its whole life), the mesh objects and who may learn our address (the session's mesh), what the mesh's reach
 * reads, the prefetch and the ephemeral listen (the session's mesh part, CR018 step 2a-4); delivery through messaging
 * (the orchestrator, `hub`); the conversation a call belongs to (the conversation's, over the profile's stores).
 */
CallStackDeps MakeCallStackDeps(ConversationsHub& hub, ProductStack& session, ProfileData& profile) {
  CallStackDeps deps;
  if (profile.threads) {
    deps.chats = calls_binding::MakeCallChats(*profile.threads);
  }
  deps.contacts = profile.contacts.get();
  deps.account = profile.identity.get();
  if (profile.identity) {
    deps.billing = calls_binding::MakeCallBilling(profile.initiation_billing.get(), *profile.identity);
  }
  deps.live_device = &session.Live(); // the device's live side, the session's (LS006)
  // V070 4: the account's device list as kept (no lookup; the address disclosure's read, SessionMesh), read at each
  // leg on the calls' owner. Read through the session: its resolver is there only while the profile is open.
  deps.own_account_device = [&session, &profile](const std::string& peer_id) {
    std::optional<std::vector<std::string>> devices;
    AccountKeyResolver* account_keys = session.Runtimes().account_keys.get();
    if (account_keys != nullptr && profile.identity) {
      if (auto identity = profile.identity->Get(); identity && !identity->account_id.empty()) {
        if (auto kept = account_keys->Kept(identity->account_id); kept && *kept) {
          devices = (*kept)->devices;
        }
      }
    }
    return OwnAccountDeviceOrUnknown(devices, peer_id);
  };
  calls_binding::SendToThread send_to_thread;
  if (hub.MeshMessagingOrNull()) {
    calls_binding::CallControlSends sends;
    sends.to_peer = [&hub](const std::string& peer_identity, const ThreadMessage& control,
                           const bool urgent) -> Roe<void> {
      auto* messaging = hub.MeshMessagingOrNull();
      if (!messaging) {
        return Error("Messaging not ready");
      }
      return messaging->SendControl(peer_identity, control, urgent);
    };
    sends.to_many = [&hub](std::vector<ControlSend> sends, ControlSendsDone done) {
      auto* messaging = hub.MeshMessagingOrNull();
      if (!messaging) {
        std::vector<ControlSendResult> results;
        for (const ControlSend& send : sends) {
          results.push_back(
              ControlSendResult{.peer_identity = send.peer_identity, .queued = Error("Messaging not ready")});
        }
        if (done) {
          done(std::move(results));
        }
        return;
      }
      messaging->SendControlToMany(std::move(sends), std::move(done));
    };
    sends.to_own_devices = [&hub](const ThreadMessage& control) -> Roe<void> {
      auto* messaging = hub.MeshMessagingOrNull();
      if (!messaging) {
        return Error("Messaging not ready");
      }
      return messaging->NotifyOwnDevices(control);
    };
    calls_binding::BindCallControlSends(deps.delivery, std::move(sends));
    send_to_thread = [&hub, &profile](const std::string& thread_id, const std::string& text,
                                      const SendRelayOptions& options) -> Roe<ThreadMessage> {
      auto* messaging = hub.MeshMessagingOrNull();
      if (!messaging) {
        return Error("Messaging not ready");
      }
      auto thread = profile.threads->GetThread(thread_id);
      if (!thread) {
        return thread.error();
      }
      if (*thread && (*thread)->kind == ThreadKind::Group) {
        return messaging->SendGroupMessage(thread_id, text, options);
      }
      return messaging->SendUserMessage(thread_id, text, options);
    };
    // The conversation a call belongs to (CR029 move 5): the thread an invite lands in, a group's members and
    // standing. The roster store, not Groups(): the membership workflow goes with the messaging session; the calls may
    // outlive it. Read where it is now: none once the profile closed.
    // MC002 3: a group call's invite whose copy of the group differs from ours asks its caller for a catch-up, the
    // group's own (the membership workflow's StartCatchUp, at most once per group per gap). It holds the roster lock
    // and sends: off the calls' owner, and only while the groups are open (WithGroups: a sign-out waits for it).
    deps.conversation = calls_binding::MakeCallConversation(std::make_shared<LiveSessionConversation>(
        *profile.threads, *profile.contacts,
        [&session]() { return session.Profile() ? session.Profile()->rosters.get() : nullptr; },
        [&hub](const std::string& group_id, const std::string& peer) {
          AppRuntime::PostWorkerNormal([&hub, group_id, peer]() {
            if (AppRuntime::IsShuttingDown()) {
              return;
            }
            (void)hub.WithGroups([&](auto& groups) { (void)groups.StartCatchUp(group_id, peer); });
          });
        }));
    deps.delivery.grant_call_peers = [&hub](std::vector<std::string> accounts) {
      if (auto* messaging = hub.MeshMessagingOrNull()) {
        messaging->GrantSessionPeers(std::move(accounts));
      }
    };
    deps.delivery.sync_inbox_from_wake = [&hub](bool force) {
      if (auto* messaging = hub.MeshMessagingOrNull()) {
        messaging->SyncInboxFromWake(force);
      }
    };
    deps.delivery.note_missed_group_call = [&hub](const std::string& thread_id, bool video) {
      if (auto* messaging = hub.MeshMessagingOrNull()) {
        // The calls' words for it; messaging surfaces it in the chat.
        messaging->SurfaceParticipantEvent(
            thread_id, Localized(video ? "call.summary.group_missed_video" : "call.summary.group_missed_voice"));
      }
    };
    deps.delivery.catch_up_after_call = [&hub]() {
      if (auto* messaging = hub.MeshMessagingOrNull()) {
        messaging->SyncInboxFromWake(true);
        messaging->TailSyncActiveE2eThread();
      }
    };
    // The session's registry, which the hub binds its families in.
    deps.inbound = calls_binding::MakeCallInboundPort(session.SystemControls());
  }
  // A call's line kept in the profile's transcript; sent into its chat while messaging is up.
  if (profile.threads) {
    deps.lines = calls_binding::MakeCallLines(*profile.threads, std::move(send_to_thread));
  }
  SessionMesh& mesh_part = session.MeshPart();
  deps.note_peer_device = [&hub](const std::string& account, const std::string& peer_id) {
    if (auto* messaging = hub.MeshMessagingOrNull()) {
      messaging->AccountCards().NoteDevice(account, peer_id);
    }
  };
  deps.prefetch_peer_reachability = [&mesh_part](const std::string& identity) {
    mesh_part.PrefetchPeerReachability(identity);
  };
  deps.sync_mobile_ephemeral_listen = [&mesh_part]() { mesh_part.SyncMobileEphemeralListen(); };
  return deps;
}

/**
 * Live's view of this node's mesh (calls-through-live CT003): the app's mesh objects (the app's life), the host now
 * (rebuilt at each mesh start), who may learn our address, and what the session's mesh part reads of the nodes.
 */
LiveMeshNetwork::Deps MakeLiveMeshNetworkDeps(ProductStack& session, ProductMesh& mesh) {
  const MeshConnectivityWiringInputs reach = session.MeshPart().MeshInputs();
  LiveMeshNetwork::Deps deps;
  deps.connectivity = &mesh.Connectivity();
  deps.media_relay = &mesh.MediaRelay();
  deps.host = reach.mesh;
  deps.set_on_relay_chosen = [&mesh](LiveMeshNetwork::RelayChosenFn hook) {
    mesh.SetOnRelayChosen(std::move(hook)); // the app's mesh keeps the slot (it remembers the relay, K015)
  };
  deps.address_disclosure = &mesh.AddressDisclosure();
  deps.mesh_config = reach.mesh_config;
  deps.list_directory_nodes = reach.list_directory_nodes;
  deps.list_dht_nodes = reach.list_dht_nodes;
  deps.node_reputation = reach.node_reputation;
  deps.seed_dial_ok = reach.seed_dial_ok;
  // The nodes this person owns or is registered at, from the app's records (V071), read from memory.
  deps.list_own_nodes = [&nodes = session.MeshPart().PersonNodes()]() { return nodes.List(); };
  return deps;
}

} // namespace

bool CallsParticipant::ThreadInActiveCall(const Thread& thread) {
  const CallReads* calls = stack_.Reads();
  if (!calls) {
    return false;
  }
  auto active = calls->ActiveLocalCall();
  if (!active || !*active) {
    return false;
  }
  std::vector<CallParticipant> joined;
  if (auto parts = calls->JoinedParticipants((*active)->call_id); parts) {
    joined = std::move(*parts);
  }
  return ChatMatchesActiveCall(calls_binding::CallChatOf(thread), **active, joined);
}

bool CallsParticipant::AnyCallLive() {
  const CallReads* calls = stack_.Reads();
  if (!calls) {
    return false;
  }
  if (auto active = calls->ActiveLocalCall(); active && *active) {
    return true;
  }
  const auto invite = calls->TopPendingInvite(); // read only: no ring is started or cleared by asking
  return invite && *invite;
}

Roe<std::vector<CallParticipant>> CallsParticipant::JoinedParticipants(const std::string& call_id) {
  const CallReads* calls = stack_.Reads();
  if (!calls) {
    return Error("calls unavailable");
  }
  if (auto participants = calls->JoinedParticipants(call_id)) {
    return *participants;
  }
  return Error("call participants unavailable");
}

bool CallsParticipant::InLiveCallWith(const std::string& call_id, const std::string& identity) {
  const CallReads* calls = stack_.Reads();
  const ICallSessionStore* sessions = stack_.Sessions();
  if (!calls || !sessions) {
    return false;
  }
  auto local = calls->LocalIdentity();
  return local && call_queries::InLiveCallWith(*sessions, *local, call_id, identity);
}

Roe<void> CallsParticipant::OnStoresOpened(ProfileData& profile) {
  // The session's profile, opened before messaging initialized on it.
  auto stores = OpenSqliteCallStores(SqliteProfileDbPath(profile.data_dir), profile.profile_id);
  if (!stores) {
    return stores.error();
  }
  return stack_.InitializeStores(std::move(*stores));
}

std::vector<IDekConsumer*> CallsParticipant::DekConsumers() {
  return stack_.AtRestStores();
}

void CallsParticipant::OnMessagingBuilt() {
  // Delivery is messaging's (the session's messaging part); the profile and the registry are the session's.
  CallStackDeps deps = MakeCallStackDeps(session_.Hub(), session_, *session_.Profile());
  deps.network = OpenNetwork();
  stack_.BuildSessions(deps);
  // A device of an account was unlinked (a worker): each live call it is in moves its key on.
  session_.Hub().SetOnAccountDevicesRemoved(
      [this](const std::string& account_id) { stack_.OnAccountDevicesRemoved(account_id); });
}

void CallsParticipant::OnPolicyPrefs(const HubPolicyPrefs& prefs) {
  stack_.SetCallInvitePolicy(calls_binding::CallPolicyOf(prefs.live_invite_policy));
}

void CallsParticipant::OnTeardownStarting() {
  stack_.RunOnOwner([](CallDevice& calls) { calls.DropFollowUps(); });
}

void CallsParticipant::OnMessagingDropped() {
  session_.Hub().SetOnAccountDevicesRemoved(nullptr);
  stack_.ResetSessions();
  CloseNetwork(); // the stack let go of it in ResetSessions
}

void CallsParticipant::OnShutdown() {
  stack_.Shutdown();
  CloseNetwork();
}

LiveMeshNetwork* CallsParticipant::OpenNetwork() {
  // Only this thread makes or closes it, so the check and the store need the lock only against a network change.
  {
    std::lock_guard lock(network_mu_);
    if (network_) {
      return network_.get(); // built again in the same profile: the stack keeps its sessions and this binding
    }
  }
  // A new binding knows no network state. The watch tells it one at its start: the mesh services start it after
  // messaging is built (here), and StopMesh ends it before messaging is dropped (CloseNetwork).
  // Make waits for the mesh's lane: outside the lock, which the lane never takes either.
  auto made = LiveMeshNetwork::Make(MakeLiveMeshNetworkDeps(session_, mesh_));
  if (!made) {
    CallsLog().error << "calls have no network: " << made.error().message;
    return nullptr; // the stack runs on a binding to no mesh: no call reaches anyone
  }
  std::lock_guard lock(network_mu_);
  network_ = std::move(*made);
  return network_.get();
}

void CallsParticipant::CloseNetwork() {
  std::unique_ptr<LiveMeshNetwork> closing;
  {
    std::lock_guard lock(network_mu_);
    closing = std::move(network_); // no network change reaches it after this
  }
  if (closing) {
    closing->Close();
  }
}

void CallsParticipant::OnMeshMediaDetach() {
  stack_.DetachMeshMedia();
}

void CallsParticipant::OnMeshServicesStarted() {
  stack_.OnMeshServicesStarted();
}

void CallsParticipant::OnMeshMediaRebound() {
  stack_.RebindMeshMedia();
}

void CallsParticipant::OnMeshStopping(const std::function<void()>& abort_circuits) {
  stack_.PrepareForMeshStop(abort_circuits);
}

void CallsParticipant::OnMeshStopped() {
  stack_.FinishMeshStop();
}

void CallsParticipant::OnObservedAddressChanged() {
  stack_.OnObservedAddressChanged();
}

void CallsParticipant::SetOnGroupRosterChanged(std::function<void(const std::string& group_id)> callback) {
  on_roster_changed_ = std::move(callback);
}

void CallsParticipant::OnGroupRosterChanged(const GroupRosterChange& change) {
  if (change.ended) {
    stack_.OnGroupMembersGone(change.group_id, std::nullopt);
  } else if (!change.member_gone.empty()) {
    stack_.OnGroupMembersGone(change.group_id, change.member_gone);
  }
  // The writer's thread, maybe under the roster lock: the call screen hears it on UI, one task for a burst.
  if (change.group_id.empty()) {
    return;
  }
  bool post = false;
  {
    std::lock_guard lock(roster_changed_mutex_);
    post = roster_changed_.empty();
    roster_changed_.insert(change.group_id);
  }
  if (post && !AppRuntime::PostUI(lifetime_.Bind([this]() { TellRosterChanged(); }))) {
    std::lock_guard lock(roster_changed_mutex_);
    roster_changed_.clear(); // no UI to tell (shutting down): the next change posts again
  }
}

void CallsParticipant::TellRosterChanged() {
  std::set<std::string> groups;
  {
    std::lock_guard lock(roster_changed_mutex_);
    groups.swap(roster_changed_);
  }
  if (!on_roster_changed_) {
    return;
  }
  for (const std::string& group_id : groups) {
    on_roster_changed_(group_id);
  }
}

void CallsParticipant::OnLocalNetworkChanged(const NetworkChange& change, const mesh::LocalNetworkChange* local) {
  // After the mesh's own reaction (SessionMesh): the binding tells its users, the calls among them.
  std::lock_guard lock(network_mu_);
  if (network_) {
    network_->OnLocalNetworkChanged(change.current, local);
  }
}

void CallsParticipant::OnShutdownRequested() {
  stack_.AbortCallMediaForShutdown();
}

bool CallsParticipant::WantsEphemeralListen() const {
  return stack_.WantEphemeralListen();
}

} // namespace pp::dude::product
