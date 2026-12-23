#pragma once

#include "calls/hub/CallStack.h"
#include "live/hub/LiveMeshNetwork.h"
#include "product/ProductMesh.h"
#include "product/SessionParticipant.h"
#include "conversation/types/ThreadTypes.h"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "common/Lifetime.h"
#include "product/types/Names.h"

namespace pp::dude::product {

class ProductStack;

/**
 * The call stack's `own_account_device` (pp-cpp-comms V070 4): `peer_id` is one of this account's devices, so a leg from
 * it is never the callee's arrival. `devices` is the account's device list as this device keeps it; none (not known or
 * not readable) answers true for every PeerId, which fails closed: no leg is an arrival and the CallAccept decides.
 */
bool OwnAccountDeviceOrUnknown(const std::optional<std::vector<std::string>>& devices, const std::string& peer_id);

/**
 * Calls riding the profile session: owns the call stack and drives it from the session's lifecycle (the points
 * messaging reports, SessionParticipant). The call stack is built when a messaging stack is (never on Amp attach: that
 * would abandon a call already ringing over the relay) and borrows the profile's stores and the system-control registry
 * (the session's), the mesh objects and who may learn our address (the session's mesh), what the mesh's reach reads,
 * the prefetch and the ephemeral listen (the session's mesh part, ProductStack::MeshPart), and messaging's delivery
 * (the orchestrator), through the session's messaging part (ProductStack::Hub).
 */
class CallsParticipant : public SessionParticipant {
public:
  /**
   * `mesh` lends the neutral mesh objects (reach, the media relay client); `session` the profile's stores and data
   * objects (ProductStack::Profile). Both outlive the participant.
   */
  CallsParticipant(ProductMesh& mesh, ProductStack& session) : mesh_(mesh), session_(session) {}
  CallStack& Stack() { return stack_; }
  /** Whether the active local call is this thread's (origin / peer / group). UI thread. */
  bool ThreadInActiveCall(const Thread& thread);
  /** Any call at all: one ringing here (an invite waiting) or one this device is in. Read only. UI thread. */
  bool AnyCallLive();
  Roe<std::vector<CallParticipant>> JoinedParticipants(const std::string& call_id);
  /** G022: this device is in the live call `call_id` right now, with `identity` in it too. Any thread. */
  bool InLiveCallWith(const std::string& call_id, const std::string& identity);
  /**
   * The call screen's (MC002 3): `group_id`'s roster changed (a catch-up landed, someone joined or went), so a call in
   * that group may read its people differently (calls' CallMembershipOf reads the group's copy live). On UI, once per
   * group for a burst (a catch-up writes a row per member). Set it on UI before a profile opens.
   */
  void SetOnGroupRosterChanged(std::function<void(const std::string& group_id)> callback);

  Roe<void> OnStoresOpened(ProfileData& profile) override;
  std::vector<IDekConsumer*> DekConsumers() override;
  void OnMessagingBuilt() override;
  void OnPolicyPrefs(const HubPolicyPrefs& prefs) override;
  void OnTeardownStarting() override;
  void OnMessagingDropped() override;
  void OnShutdown() override;
  void OnMeshMediaDetach() override;
  void OnMeshServicesStarted() override;
  void OnMeshMediaRebound() override;
  void OnMeshStopping(const std::function<void()>& abort_circuits) override;
  void OnMeshStopped() override;
  void OnObservedAddressChanged() override;
  void OnGroupRosterChanged(const GroupRosterChange& change) override;
  void OnLocalNetworkChanged(const NetworkChange& change, const mesh::LocalNetworkChange* local) override;
  void OnShutdownRequested() override;
  bool WantsEphemeralListen() const override;

private:
  /** The groups whose roster changed since the last OnGroupRosterChanged callback, on UI. */
  void TellRosterChanged();
  /**
   * This profile's binding of live to the mesh (calls-through-live CT003), made at the first build and lent to the
   * stack; null when it cannot be made. On the thread that opens the profile, never the mesh's lane.
   */
  LiveMeshNetwork* OpenNetwork();
  /** Closes the binding, once the stack has let go of it (ResetSessions, Shutdown); the profile's thread. */
  void CloseNetwork();

  ProductMesh& mesh_;
  ProductStack& session_;
  /**
   * Held while a network change is told (the monitor's thread) and while the binding is stored or taken out (the
   * profile's thread), so a change never reaches a closed binding. Never on the mesh's lane: Make and Close wait for
   * it, so both run outside this lock.
   */
  std::mutex network_mu_;
  /** Before the stack: it outlives the stack's hold on it. */
  std::unique_ptr<LiveMeshNetwork> network_;
  CallStack stack_;
  std::function<void(const std::string& group_id)> on_roster_changed_;
  std::mutex roster_changed_mutex_;
  /** Groups whose change is queued on UI (TellRosterChanged takes them); non-empty: a task is queued. */
  std::set<std::string> roster_changed_;
  /** Last: what was posted to UI goes before the rest. */
  pp::Lifetime lifetime_;
};

} // namespace pp::dude::product
