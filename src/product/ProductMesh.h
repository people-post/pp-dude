#pragma once

#include "net_binding/HubMeshOwner.h"
#include "product/MeshConnectivityWiring.h"
#include "core/people/IdentityStore.h"
#include "common/Error.h"
#include "core/product/MeshConfig.h"
#include "common/Module.h"
#include "core/types/NetworkChange.h"
#include "core/types/ServiceEndpoints.h"
#include "product/DeviceConditionsReporter.h"
#include "platform/NetworkMonitor.h"
#include "platform/PowerMonitor.h"
#include "mesh/discovery/MeshDirectoryCache.h"
#include "mesh/host/LocalNetworkChange.h"
#include "mesh/host/MeshRegistration.h"
#include "mesh/l4/circuit/CircuitRelayTypes.h"
#include "mesh/l4/media_relay/MediaRelayTypes.h"
#include "mesh/connectivity/MeshMediaRelay.h"
#include "mesh/reach/relays/LastGoodRelayStore.h"
#include "mesh/reach/relays/MeshNodeReputation.h"
#include "mesh/reachability/LanMdnsDiscovery.h"
#include "mesh/types/IDirectoryClient.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include "product/LanDiscoveryGate.h"
#include <string>
#include <unordered_set>
#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {

/** Last-good directory nodes file; per profile, hence per backend. */
std::string MeshDirectoryNodesPath(const std::string& profile_data_dir);
/** `{profile data dir}/mesh_node_reputation.json` (N032). */
std::string MeshNodeReputationPath(const std::string& profile_data_dir);
/** `{profile data dir}/mesh_last_good_relays.json` (call-path-resilience K015). */
std::string MeshLastGoodRelaysPath(const std::string& profile_data_dir);

/** What the mesh's relays admit (the circuit relay, the media relay). */
struct MeshAdmission {
  mesh::CircuitRelayAdmissionPolicy circuit;
  mesh::MediaRelayAdmissionPolicy media_relay;
};

/**
 * The admission the relays apply (nf / N014; pp-specs mesh-node-boundary MB005). Contacts are always served. Strangers,
 * by a rule the mesh evaluates at each admission against its own reachability: a Node serves them unless it is
 * unreachable from outside (UnlessUnreachable), or never when it prefers its contacts and has some; a client's relays
 * do not run (Never). A phone in a call (`mobile_ephemeral`) relays media on the link for its contacts and its call's
 * joiners only. `contact_peer_ids`: our contacts' PeerIds. Nothing here depends on the reachability: no re-push when it
 * changes.
 */
MeshAdmission ComputeMeshAdmission(bool node, bool prefer_contacts, bool mobile_ephemeral,
                                   const std::unordered_set<std::string>& contact_peer_ids);

/** Who may learn our address as the setting says, on this device (P004: a Node is reachable by role, everyone). */
mesh::DirectAudience EffectiveDirectAudience(const MeshConfig& mesh, bool mobile);

/**
 * The app's mesh: one `MeshHost`, built for the profile's role, and its mechanics (capability-repos CR018). The node
 * role's services — what it hosts and serves, the DHT and directory it runs, its own directory row — come from
 * pp-node's hosting library (`pp::node`), the same ones pp-node runs; messaging never names them. It reaches the mesh
 * through the host's methods (CR031 step 8), not the services' pointers the mesh drops at v12.
 *
 * The profile session's mesh part (`SessionMesh`, CR029 move 2a step 2a-4) runs it: it starts and stops the host and
 * says what to apply — the admission, who may learn our address, the published config, the LAN announcement, the
 * queries. What messaging reads of it goes through `HubMeshOwner`. Calls and broadcast take the neutral mesh objects
 * here.
 *
 * Threads: Start on the session's bring-up worker (the reachability probe may block), the rest where the session runs
 * them; the reads any thread.
 */
class ProductMesh : public net_binding::HubMeshOwner, public Module {
public:
  /** What a mesh start needs, as the session knows it now. */
  struct StartRequest {
    /** The mesh slice (normalized here; the role is applied for the device). */
    MeshConfig mesh;
    /** The device's keys (the mesh's identity). */
    IdentityStore* identity = nullptr;
    /** The profile's data dir: where the mesh keeps what it learned across runs (its last good relays). */
    std::string profile_data_dir;
    /** Shutdown was requested: start stopping, skip the blocking probe. */
    bool stopping = false;
    /**
     * The device is a phone: the mesh runs as `MeshRole::Phone` (its link table and Amp's budgets), else as `Desktop`.
     * A node role serves others, and says so: `MeshRole::ServingNode` (mesh v12 refuses a Phone or Desktop that serves).
     */
    bool mobile = false;
    /** The reachability probe finished — on the mesh's io lane. */
    std::function<void()> on_reachability_updated;
  };

  /** What the DHT and directory ask, as the session knows it now. */
  struct QueryInputs {
    MeshConfig mesh;
    /** The directory providers (an Amp one is asked through the mesh's directory twin). */
    DirectoryConfig directory;
    IdentityStore* identity = nullptr;
    /** The directory's mesh nodes worth dialling (read again whenever the directory twin lists nodes). */
    std::function<std::vector<mesh::MeshDirectoryNode>()> directory_nodes;
    /** The reach record holds `peer_id` down: the DHT neither dials nor keeps it. */
    std::function<bool(const std::string& peer_id)> reach_held_down;
    /** Which of `keys` a directory list asks (a couple that are up). */
    std::function<std::vector<std::string>(const std::vector<std::string>& keys)> choose_directory_peers;
  };

  ProductMesh();
  ~ProductMesh() override;
  ProductMesh(const ProductMesh&) = delete;
  ProductMesh& operator=(const ProductMesh&) = delete;

  // --- The host -----------------------------------------------------------------------------------------------
  /**
   * Builds and starts the mesh; it runs until Stop. The error carries the mesh's reason, and is kept as the last error
   * (LastError; a start clears it).
   */
  Roe<mesh::MeshHost*> Start(StartRequest request);
  /**
   * The role a mesh started now with `mesh` would run as on this device (`mobile`): ServingNode when the node role
   * serves anything, else Phone or Desktop. The role is said at the start and fixes the link table, Amp's budgets and
   * which servers the mesh builds (dial-back only at a ServingNode's start; pp-specs mesh-node-boundary MB006), so a
   * change of role takes a restart.
   */
  static mesh::MeshRole StartRole(const MeshConfig& mesh, bool mobile);
  /** The role the running mesh started with; none while no mesh runs. Any thread. */
  std::optional<mesh::MeshRole> RunningRole() const;
  /**
   * The DHT and directory for the role: after Start, and when the directory's nodes or the role change. The mesh derives
   * their query peers (the directory's nodes, then the seeds) after the config's Amp directory providers, and serves a
   * node's own row with the nodes it knows (MB001, MB002).
   */
  void ConfigureQueries(const QueryInputs& inputs);
  /** The role's inbound serving (circuit, media relay) after a capability change. */
  void ApplyServing(const MeshConfig& config);
  /** Stops the mesh (its workers joined); the object stays until Release. */
  void Stop();
  /** Frees the stopped mesh. */
  void Release();
  /** Shutdown was asked (true) or the ask undone (false): the running mesh stops (or no longer) and its circuit waits end. */
  void SetStopping(bool stopping);
  /**
   * The mesh host it built: from a Start that succeeded to Release (null otherwise). Messaging reads it here
   * (HubMeshOwner); the features riding the session take the running mesh here.
   */
  mesh::MeshHost* Host() override { return mesh_.get(); }
  std::string LastError() const override { return last_error_; }

  // --- What the session publishes -------------------------------------------------------------------------------
  /** The mesh config as it applies on this device (EffectiveMeshConfig): what the mesh's readers act on. */
  void PublishConfig(const MeshConfig& mesh, bool mobile);
  /** The config as last published (immutable snapshot — read from any thread). */
  std::shared_ptr<const MeshConfig> MeshConfigSnapshot() const;
  /** Who may learn our address: read by the mesh, delivery and calls on any thread (outlives them all). */
  const mesh::AddressDisclosureGate& AddressDisclosure() const override { return address_disclosure_; }
  void PublishAddressDisclosure(mesh::AddressDisclosurePolicy policy);
  /** How many times who may learn our address was published (any thread). */
  uint64_t AddressDisclosurePublishes() const { return address_disclosure_publishes_.load(std::memory_order_acquire); }
  /** The relays' admission (ComputeMeshAdmission): when the contacts, the role or the setting change. */
  void ApplyAdmission(const std::unordered_set<std::string>& contact_peer_ids, bool prefer_contacts, bool node,
                      bool mobile_ephemeral);
  /** The contacts the last ApplyAdmission served (UI). */
  const std::unordered_set<std::string>& AdmittedContacts() const { return admitted_contacts_; }

  // --- Reachability ---------------------------------------------------------------------------------------------
  mesh::ReachabilitySnapshot Reachability() const override;
  void RunReachabilityProbe(bool try_upnp) override;
  void TryUpnpPortMapping() override;
  void SetOnReachabilityUpdated(std::function<void()> callback) override;
  /**
   * A probe finished (UI), or the Node's banner is due (the coordinator's tick): the app hears it, on that thread. The
   * callback runs under a lock SetOnReachabilityUpdated takes too, so once a clear returns it never runs again; it
   * must be quick (the app's posts to UI) and must not set the callback itself.
   */
  void ReachabilityUpdated();
  /**
   * k6: a probe finished (UI). True when our seed-observed public address moved since the last one seen (a NAT rebind,
   * a network change's re-probe: mobility churn).
   */
  bool NoteObservedAddress();
  /** The 1 s tick: a Node outbound-only or blocked for 30 s tells the app, once (its banner). */
  void TickReachabilityUx(bool node);

  // --- The io lane ----------------------------------------------------------------------------------------------
  size_t LinkCount() const override { return link_count_->load(std::memory_order_relaxed); }
  /** Amp's TransferBudget while the mesh runs (nothing paused otherwise); any thread, never the io lock. */
  pp::amp::TrafficBudget TransferBudget(pp::amp::TrafficClass cls) const override;
  /**
   * Turns on the lane's link-state publishing (the UI's link reads) and follows the links for LinkCount: Amp's count
   * at each link event (the host's AddLinkEventListener).
   */
  void StartLinkState();
  /** Before the runtime goes with the mesh. */
  void StopLinkState();
  /**
   * The mesh lane's guard (#816): a turn past 50 ms is logged, at most once per 10 s (the host's slow-turn observer).
   * Each turn's posted tasks and timers stop at 10 ms, the rest running in the next turn: the role's preset (pp-cpp-mesh
   * v11.3), no longer set here.
   */
  void WatchLaneTurns();

  // --- The device's network and the LAN -------------------------------------------------------------------------
  /**
   * Watches the device's network (the OS monitor is the app's): each change, the baseline first, reaches `on_change`
   * on a monitor thread until StopWatchingNetwork. Idempotent: a second call while watching changes nothing.
   */
  void WatchNetwork(std::function<void(const NetworkChange&)> on_change);
  /** No `on_change` call is running or will run once this returns. Idempotent. */
  void StopWatchingNetwork();
  /**
   * k5: the mesh's side of a network change (any thread): the running mesh re-validates its links and addresses.
   * What it made of the change (none for the baseline) is returned for the features riding it.
   */
  std::optional<mesh::LocalNetworkChange> OnNetworkChanged(const NetworkChange& change);
  /** Listens for peers on the LAN (mDNS); each reaches `on_peer` on the discovery thread until StopLanDiscovery. */
  void StartLanDiscovery(std::function<void(const mesh::LanMdnsDiscoveredPeer&)> on_peer);
  /** What this device announces on the LAN: its PeerId and Amp UDP port; empty / 0 announces nothing. */
  void AdvertiseOnLan(const std::string& peer_id, int amp_udp_port);
  /**
   * While Amp listens: announce this device on the LAN when `announce()` says so (asked only then), else nothing.
   */
  void SyncLanAdvertisement(const std::function<bool()>& announce);
  /**
   * LAN discovery may run (true) or not (false): a request made while closed runs when it opens; closing a running
   * one stops it. The gate itself is open until told (a bare ProductMesh); ProductStack decides its start state (the
   * app's closed, a probe's open) and then opens it only for a registered account whose user turned the switch on
   * (SetLanAccountRegistered, SetLanUserEnabled: both are combined under the gate's one mutex).
   */
  void SetLanDiscoveryAllowed(bool allowed);
  /** The account is registered / the user's switch is on: the gate is open only while both are true. Any thread. */
  void SetLanAccountRegistered(bool registered);
  void SetLanUserEnabled(bool enabled);
  /** The LAN discovery gate is open (what SetLanDiscoveryAllowed last said). */
  bool LanDiscoveryAllowed() const { return lan_gate_.Allowed(); }
  /** Stops listening and announcing. Idempotent. */
  void StopLanDiscovery();
  /** The gate's stop: the running discovery ends (logged once). */
  void StopLanMdns();

  // --- The directory cache --------------------------------------------------------------------------------------
  /**
   * Keeps the directory's mesh nodes fresh and on disk (in the profile's data dir: one backend's nodes are never
   * another's): the mesh's directory twin first, then `directory`. `on_updated` runs on a worker after a refresh lands.
   * Once per profile; `directory` must outlive StopDirectoryCache. `source`: the directory's address the node list
   * comes from (its primary provider): the saved list is kept with it, and one saved from another source is not loaded
   * (profile-model; pp-cpp-mesh 10.2.0). `refresh_now` false: the saved list loads but nothing is fetched yet (the mesh
   * is held, MeshStartGate; the mesh's start refreshes it).
   */
  void StartDirectoryCache(mesh::IDirectoryClient& directory, const std::string& profile_data_dir,
                           const std::string& source, std::function<void()> on_updated, bool refresh_now = true);
  /** Whether the directory cache runs. */
  bool HasDirectoryCache() const { return directory_cache_ != nullptr; }
  /** The cached nodes (every row; empty when not running). Any thread. */
  std::vector<mesh::MeshDirectoryNode> DirectoryNodesSnapshot() const;
  /** Refresh now. */
  void RefreshDirectory();
  /** Refresh when it is due (the session's 1 s tick). */
  void MaybeRefreshDirectory();
  /** After a failed directory fetch: the usual pause, and the shorter one while the cache has no node. */
  static constexpr std::chrono::seconds kDirectoryRetry{60};
  static constexpr std::chrono::seconds kDirectoryRetryWithoutNodes{15};
  /** Drops the cache (the profile closes). Idempotent. */
  void StopDirectoryCache();
  /**
   * What this profile saw mesh nodes do wrong (N032), kept with the directory cache: one per profile, persisted in
   * its data dir. Never null (in memory only while no cache runs). Any thread.
   */
  std::shared_ptr<mesh::MeshNodeReputation> NodeReputation() const;

  // --- The neutral mesh objects (L015): reach, the hop policy, the media relay client. Kept for the owner's
  // lifetime and lent to the features riding the mesh; the session says where the mesh is in its life.
  mesh::MeshConnectivity& Connectivity() override { return *connectivity_; }
  /** The media relay client (calls and broadcast). */
  mesh::MeshMediaRelay& MediaRelay() { return *media_relay_; }
  /**
   * Who hears which relay circuit reach chose (calls: H011, announced to the call peer). Connectivity has one
   * such slot and this owner keeps it — it remembers the relay too (K015) — so a consumer sets its hook here; it
   * runs on connectivity's lane, and once this returns the previous one never runs again. Empty: none.
   */
  void SetOnRelayChosen(std::function<void(const std::string& relay_peer_id)> hook);
  /** K015: the relays that last carried this device's circuits or held its reservation, most recent first (any
   *  thread). */
  std::vector<std::string> LastGoodRelays() const;
  /** What the mesh objects read: contacts, directory and DHT nodes, the mesh, LAN notes, where endpoints go. */
  void SetMeshInputs(const MeshConnectivityWiringInputs& inputs);
  /** The mesh services are up (or rebound): the hop policy, then connectivity and the relay client, wire. */
  void WireMeshObjects();
  /** A rewire is starting (the role's capabilities changed): the relay client and the dial registry go. */
  void DetachMeshObjects();
  /** The mesh is about to stop: the hop policy stops reading it; reach work in flight is dropped. */
  void BeginMeshStop();
  /** The features let go: the relay client closes (before the transports detach). */
  void DropMediaRelayClient();
  /** The mesh stopped (its workers joined): connectivity forgets it. */
  void EndMeshStop();
  /** A reachability probe finished: the local view follows the advertised addresses; the hop policy, soon. */
  void RefreshMeshView();
  /** Something the hop policy reads changed (directory nodes): push it soon. */
  void PushHopPolicySoon();
  /** While `want`: a reservation on the mesh seeds, renewed every 20 s (contacts reach us by PeerId, no relay). */
  void StayReachable(bool want);
  /** The profile closes: the mesh objects drop everything. */
  void ClearMeshObjects();

private:
  void ConfigureDht(const QueryInputs& inputs, bool node_role);
  void ConfigureDirectory(const QueryInputs& inputs, bool node_role);
  /** The profile's last good relays, read from its data dir unless already held for it. */
  void LoadLastGoodRelays(const std::string& profile_data_dir);
  /** Circuit reach chose `relay_peer_id` (connectivity's lane): remember it, saved on a worker; tell the hook. */
  void OnRelayChosen(const std::string& relay_peer_id);
  /** A relay worked for this device (chosen for a circuit, or a new reservation parked on it; connectivity's lane):
   *  it leads the last good relays, saved on a worker. */
  void NoteGoodRelay(const std::string& relay_peer_id);
  void NoteGoodRelayLocked(const std::string& relay_peer_id); // relay_memory_mu_ held

  // What the mesh learned across runs, and who hears about it: read by connectivity's and the hop feed's
  // callbacks, so declared before both (they go first).
  mutable std::mutex relay_memory_mu_;
  std::shared_ptr<mesh::LastGoodRelayStore> last_good_relays_ =
      std::make_shared<mesh::LastGoodRelayStore>();         // relay_memory_mu_
  std::function<void(const std::string&)> on_relay_chosen_; // relay_memory_mu_

  /** Who may learn our address; read by the mesh, delivery and call paths on any thread (declared first: goes last). */
  mesh::AddressDisclosureGate address_disclosure_;
  std::atomic<uint64_t> address_disclosure_publishes_{0};
  std::unordered_set<std::string> admitted_contacts_; // UI
  /** The config as published (EffectiveMeshConfig): the call stack and the hop policy read it on their threads. */
  mutable std::mutex config_mu_;
  std::shared_ptr<const MeshConfig> config_snapshot_ = std::make_shared<const MeshConfig>(); // config_mu_
  /** Why the last start failed (empty: it did not). Written by the bring-up worker, read by the settings (UI). */
  std::string last_error_;

  // The neutral mesh objects outlive the mesh they ride (declared before it: they go after it).
  std::unique_ptr<mesh::MeshConnectivity> connectivity_;
  /** The media_relay client, built on connectivity (declared after it: goes first). */
  std::unique_ptr<mesh::MeshMediaRelay> media_relay_;
  /** Pushes the candidate policy into connectivity while the mesh runs (declared after it: goes first). */
  std::unique_ptr<MeshHopPolicyFeed> hop_feed_;
  /** The seed reservation's renewal (coordinator timer); 0 = none. */
  uint64_t stay_reachable_timer_ = 0;
  /** LinkCount(): written on the lane at each link event (StartLinkState), read from any thread. */
  std::shared_ptr<std::atomic<size_t>> link_count_ = std::make_shared<std::atomic<size_t>>(0);
  /** The host's link-event listener that keeps LinkCount (0: none). */
  std::atomic<uint64_t> link_event_listener_{0};
  std::unique_ptr<mesh::MeshHost> mesh_;
  /** The role mesh_ started with (StartRole's), -1 while none runs: set by Start, cleared by Release; read on any thread. */
  std::atomic<int> running_role_{-1};
  // What the app registers with the running mesh (declared after it: released first; harmless either way).
  /** The protocols the app's services serve on the mesh's links (pp-specs mesh-node-boundary MB003). */
  mesh::MeshRegistration app_protocols_;
  /** The config's Amp directory providers, asked before the mesh's own query peers (MB001). */
  mesh::MeshRegistration directory_providers_;
  /**
   * The running mesh's Amp guest, for TransferBudget from any thread: set once the mesh started, cleared before it goes
   * (under budget_mu_, so a read in progress finishes first).
   */
  mutable std::mutex budget_mu_;
  std::optional<pp::amp::AmpGuest> budget_guest_; // budget_mu_
  /** The OS network monitor while the session watches. */
  std::unique_ptr<NetworkMonitor> network_monitor_;
  /**
   * The device's conditions for its traffic policy (TC013) while the session watches: the network's cost, the OS's
   * low-power mode, the app's lifecycle → MeshHost::SetDeviceConditions (the mesh the guard names, under
   * conditions_mu_, so a report in progress finishes before the mesh goes).
   */
  std::unique_ptr<DeviceConditionsReporter> device_conditions_;
  std::unique_ptr<PowerMonitor> power_monitor_;
  std::vector<uint64_t> lifecycle_listeners_;
  std::mutex conditions_mu_;
  mesh::MeshHost* conditions_mesh_ = nullptr; // conditions_mu_
  void StartDeviceConditions();
  void StopDeviceConditions();
  /** LAN discovery and announcement while the mesh services run. */
  std::unique_ptr<mesh::LanMdnsDiscovery> lan_mdns_;
  LanDiscoveryGate lan_gate_{{[this](const std::string& peer_id, const int amp_udp_port) {
                                if (lan_mdns_ && lan_mdns_->IsRunning()) {
                                  // Empty host_ips → LanMdnsDiscovery enumerates LAN IFs (Amp typically binds 0.0.0.0).
                                  lan_mdns_->SetAdvertisement(peer_id, amp_udp_port, {});
                                }
                              },
                              [this]() { StopLanMdns(); }}};
  /** The directory's mesh nodes, for the profile's lifetime (across mesh restarts). */
  std::unique_ptr<mesh::MeshDirectoryCache> directory_cache_;
  /** The cache started with no node: failed fetches retry after kDirectoryRetryWithoutNodes until nodes arrive. */
  bool directory_retry_fast_ = false;
  /** N032: this profile's verdicts on mesh nodes; replaced with the directory cache (a profile switch). */
  mutable std::mutex reputation_mu_;
  std::shared_ptr<mesh::MeshNodeReputation> node_reputation_ = std::make_shared<mesh::MeshNodeReputation>();
  /** A node tries UPnP on its first start only. */
  bool upnp_auto_tried_ = false;
  /** Last seed-observed public address (k6 churn), kept across mesh restarts. UI thread. */
  std::string last_observed_addr_;
  /**
   * The app's reachability callback (SetOnReachabilityUpdated): set and cleared on UI, run on UI and on the
   * coordinator's tick (TickReachabilityUx), always under its lock.
   */
  std::mutex reachability_updated_mu_;
  std::function<void()> on_reachability_updated_; // reachability_updated_mu_
  /** The Node's outbound-only banner: shown once; since when the state held (steady ms; 0: not now). */
  bool reachability_banner_shown_ = false;
  uint64_t reachability_outbound_since_ms_ = 0;
};

} // namespace pp::dude::product
