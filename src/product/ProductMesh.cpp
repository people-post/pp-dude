#include "product/ProductMesh.h"

#include "core/runtime/AppLifecycle.h"

#include "core/product/AppVersion.h"

#include "node/hosting/NodeMeshServices.h"
#include "product/MeshNetworkReaction.h"
#include "core/product/DeploymentProfile.h"
#include "core/product/MeshRole.h"
#include "core/runtime/AppRuntimeMeshExecutors.h"
#include "common/Logger.h"
#include "core/types/ProtocolIds.h"
#include "mesh/reach/relays/CircuitHopList.h"
#include "mesh/discovery/AmpDirectoryProtocol.h"
#include "mesh/host/MeshClientSetup.h"
#include "mesh/host/MeshPorts.h"
#include "common/runtime/AppRuntime.h"

#include <chrono>
#include <filesystem>

#include <unordered_set>
#include <utility>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

/** The host serves others any of its services (the mesh's ServingNode role). */
bool ServesOthers(const mesh::MeshServing& services) {
  return services.circuit_relay || services.media_relay || services.dht || services.directory;
}

/** A directory provider's Amp key: its PeerId, from a multiaddr or as given. */
std::string AmpDirectoryPeerKeyFromBaseUrl(const std::string& base_url) {
  if (base_url.empty()) {
    return {};
  }
  if (base_url.find('/') != std::string::npos) {
    return PeerIdFromMultiaddr(base_url);
  }
  return base_url;
}

/**
 * The role a host serving `services` starts with (mesh v12: said, never inferred): a host that serves others is a
 * ServingNode — the mesh's Start refuses a Phone or Desktop that serves — and a device the one it is.
 */
mesh::MeshRole MeshRoleServing(const mesh::MeshServing& services, const bool mobile) {
  return ServesOthers(services) ? mesh::MeshRole::ServingNode
         : mobile               ? mesh::MeshRole::Phone
                                : mesh::MeshRole::Desktop;
}

/** The config's Amp directory providers' PeerIds (an HTTP one is not asked over the mesh); each once. */
std::vector<std::string> AmpDirectoryProviderKeys(const DirectoryConfig& directory) {
  std::vector<std::string> keys;
  std::unordered_set<std::string> seen;
  DirectoryConfig dir_cfg = directory;
  NormalizeDirectoryConfig(dir_cfg);
  for (const ServiceEndpointConfig& provider : EffectiveDirectoryProviders(dir_cfg)) {
    const std::string transport = provider.transport.empty() ? "http" : provider.transport;
    if (transport != "amp") {
      continue;
    }
    const std::string key = AmpDirectoryPeerKeyFromBaseUrl(provider.base_url);
    if (!key.empty() && seen.insert(key).second) {
      keys.push_back(key);
    }
  }
  return keys;
}

} // namespace

MeshAdmission ComputeMeshAdmission(const bool node, const bool prefer_contacts, const bool mobile_ephemeral,
                                   const std::unordered_set<std::string>& contact_peer_ids) {
  // Whom the relays serve beyond our contacts, as a rule the mesh evaluates against its own reachability at each
  // admission (pp-specs mesh-node-boundary MB005): a Node serves strangers unless it is unreachable from outside, or
  // never when it prefers its contacts and has some. A client's relays do not run.
  const mesh::RelayStrangers strangers = !node || (prefer_contacts && !contact_peer_ids.empty())
                                             ? mesh::RelayStrangers::Never
                                             : mesh::RelayStrangers::UnlessUnreachable;
  // The scope a provider serves does not depend on its reachability (only the strangers rule does).
  const mesh::RelayScopeMask serve_mask = mesh::ProviderServeScopeMask(mesh::MeshReachabilityClass::Unknown, node);

  MeshAdmission admission;
  admission.circuit.serve_scope_mask = serve_mask;
  admission.circuit.contact_peer_ids = contact_peer_ids;
  admission.circuit.strangers = strangers;
  // A017: Amp listen is always on; a phone in a call relays media for its contacts (and its call's joiners) on the link.
  if (mobile_ephemeral) {
    admission.media_relay.serve_scope_mask = mesh::kRelayScopeLinkSiteSocial;
    admission.media_relay.strangers = mesh::RelayStrangers::Never;
  } else {
    admission.media_relay.serve_scope_mask = serve_mask;
    admission.media_relay.strangers = strangers;
  }
  admission.media_relay.contact_peer_ids = contact_peer_ids;
  return admission;
}

mesh::DirectAudience EffectiveDirectAudience(const MeshConfig& mesh, const bool mobile) {
  // P004: a Node is reachable by role — its address is published anyway.
  return MeshRoleOf(EffectiveMeshConfig(mesh, mobile)) == MeshRole::Node ? mesh::DirectAudience::Everyone
                                                                         : mesh.direct_connections;
}

ProductMesh::ProductMesh()
    : connectivity_(std::make_unique<mesh::MeshConnectivity>()),
      media_relay_(std::make_unique<mesh::MeshMediaRelay>(*connectivity_)),
      hop_feed_(std::make_unique<MeshHopPolicyFeed>(*connectivity_)) {
  redirectLogger("ProductMesh");
  // The one slot each, for the owner's lifetime (connectivity keeps them across mesh restarts).
  connectivity_->SetOnRelayChosen([this](const std::string& relay_peer_id) { OnRelayChosen(relay_peer_id); });
  // A device that only parks (no circuit dialled through a relay) remembers where it parked too: the next launch parks
  // there first. A new reservation is told; a renewal is not.
  connectivity_->SetOnRelayParked([this](const std::string& relay_peer_id) { NoteGoodRelay(relay_peer_id); });
}

ProductMesh::~ProductMesh() {
  connectivity_->SetOnRelayParked({});
  connectivity_->SetOnRelayChosen({});
  StayReachable(false);
  StopDirectoryCache();
  StopLanDiscovery();
  StopWatchingNetwork();
  Stop();
  Release();
}

Roe<mesh::MeshHost*> ProductMesh::Start(StartRequest request) {
  last_error_.clear();
  if (mesh_) {
    last_error_ = "mesh already started";
    return Error(last_error_);
  }
  if (request.identity == nullptr) {
    last_error_ = "no identity for the mesh";
    return Error(last_error_);
  }
  MeshConfig product_mesh_cfg = request.mesh;
  NormalizeMeshConfig(product_mesh_cfg, ActiveBackend()); // the compiled seeds only where they serve this backend
  const bool node = ResolveMeshRole(product_mesh_cfg) == MeshRole::Node;
  LoadLastGoodRelays(request.profile_data_dir); // the hop policy hands them to the park from its first push

  mesh::MeshHostConfig mesh_cfg;
  if (auto priv = request.identity->GetDeviceMlDsaPrivateKey()) {
    mesh_cfg.host.device_ml_dsa_private_key = *priv;
  }
  if (auto pub = request.identity->GetDeviceMlDsaPublicKey()) {
    mesh_cfg.host.device_ml_dsa_public_key = *pub;
  }
  // The operator's limits (`mesh.limits`, the overrides of the role's preset) on every role's path. A client reads them
  // alone; the node role's services, capacity and video levels are pp-node's hosting (pp-specs DG015 1).
  if (node) {
    ::pp::node::ApplyNodeHosting(mesh_cfg, request.mesh, /*node_role=*/true);
  } else {
    mesh_cfg.limits = request.mesh.limits;
  }
  // The role sets the link table and Amp's budgets (pp-cpp-mesh's presets) and which servers the mesh builds.
  mesh_cfg.role = MeshRoleServing(mesh_cfg.services, request.mobile);
  // Skip the blocking UPnP / seed probe when the app is already quitting.
  mesh_cfg.start_reachability_probe = node && !request.stopping;
  if (node) {
    mesh_cfg.try_upnp_first = !upnp_auto_tried_;
    upnp_auto_tried_ = true;
  }
  mesh_cfg.on_reachability_updated = std::move(request.on_reachability_updated);
  mesh_cfg.mesh_enabled = product_mesh_cfg.mesh_enabled && mesh_cfg.host.device_ml_dsa_private_key &&
                          mesh_cfg.host.device_ml_dsa_public_key;
  mesh_cfg.amp_udp_port = product_mesh_cfg.amp_udp_port <= 0 ? 0 : static_cast<uint16_t>(product_mesh_cfg.amp_udp_port);
  mesh_cfg.bootstrap_peers = product_mesh_cfg.bootstrap_peers;

  mesh_ = std::make_unique<mesh::MeshHost>(AppRuntimeMeshExecutors(), MetricsRegistry::Global());
  mesh_->SetStopping(request.stopping);
  app_protocols_ = mesh_->AdvertiseProtocols(ProductMeshProtocols()); // advertised from the first advertisement on
  mesh_->SetAddressDisclosure(&address_disclosure_);
  // A report line (the mesh's io lane): what the mesh found of its UDP socket.
  mesh_->SetOnUdpSocketCheck([this](const mesh::UdpSocketCheck& check) { ReportUdpSocketCheck(log(), check); });
  if (auto started = mesh_->Start(mesh_cfg); !started) {
    const std::string reason = mesh_->LastError().empty() ? started.error().message : mesh_->LastError();
    app_protocols_.Release();
    mesh_.reset();
    last_error_ = reason;
    return Error(reason);
  }
  {
    std::lock_guard lock(budget_mu_);
    budget_guest_ = mesh_->AmpGuest();
  }
  running_role_.store(static_cast<int>(mesh_cfg.role), std::memory_order_release);
  return mesh_.get();
}

void ProductMesh::SetStopping(const bool stopping) {
  if (!mesh_) {
    return;
  }
  mesh_->SetStopping(stopping);
  if (stopping) {
    // Unblock circuit / dial waits inside an in-flight start or messaging bring-up.
    mesh_->AbortInflightCircuitRequests();
  }
}

void ProductMesh::PublishConfig(const MeshConfig& mesh, const bool mobile) {
  // As it applies on this device (a phone is a client): what the mesh's readers act on.
  auto snapshot = std::make_shared<const MeshConfig>(EffectiveMeshConfig(mesh, mobile));
  std::lock_guard lock(config_mu_);
  config_snapshot_ = std::move(snapshot);
}

std::shared_ptr<const MeshConfig> ProductMesh::MeshConfigSnapshot() const {
  std::lock_guard lock(config_mu_);
  return config_snapshot_;
}

void ProductMesh::PublishAddressDisclosure(mesh::AddressDisclosurePolicy policy) {
  // Logged on a change only (it is republished on every contacts or settings change): which audience, and how many
  // keys it is judged against — the inputs a direct-or-relay answer was decided on.
  const std::shared_ptr<const mesh::AddressDisclosurePolicy> before = address_disclosure_.Snapshot();
  const bool changed = !before || before->audience != policy.audience || before->contacts != policy.contacts ||
                       before->friendly != policy.friendly || before->blocked != policy.blocked;
  if (changed) {
    log().info << "address disclosure: audience=" << mesh::DirectAudienceName(policy.audience)
               << " contacts=" << policy.contacts.size() << " friendly=" << policy.friendly.size()
               << " blocked=" << policy.blocked.size();
  }
  address_disclosure_.Publish(std::move(policy));
  address_disclosure_publishes_.fetch_add(1, std::memory_order_acq_rel);
}

void ProductMesh::ApplyAdmission(const std::unordered_set<std::string>& contact_peer_ids, const bool prefer_contacts,
                                 const bool node, const bool mobile_ephemeral) {
  admitted_contacts_ = contact_peer_ids;
  MeshAdmission admission = ComputeMeshAdmission(node, prefer_contacts, mobile_ephemeral, contact_peer_ids);
  if (mesh_) {
    // Each answers false while its relay does not run (a client): nothing to admit to.
    (void)mesh_->SetCircuitRelayAdmission(std::move(admission.circuit));
    (void)mesh_->SetMediaRelayAdmission(std::move(admission.media_relay));
  }
}

mesh::ReachabilitySnapshot ProductMesh::Reachability() const {
  // The operator snapshot's: never from the io lane's own callbacks (the probe's completion is posted to UI first).
  return mesh_ ? mesh_->OperatorSnapshot().reachability : mesh::ReachabilitySnapshot{};
}

void ProductMesh::RunReachabilityProbe(const bool try_upnp) {
  if (!mesh_) {
    return;
  }
  mesh_->StartReachabilityProbe(try_upnp);
}

void ProductMesh::TryUpnpPortMapping() {
  if (!mesh_) {
    return;
  }
  // Amp listen uses UDP; mapping is attempted inside the reachability probe when try_upnp is set.
  mesh_->StartReachabilityProbe(true);
}

void ProductMesh::SetOnReachabilityUpdated(std::function<void()> callback) {
  std::lock_guard lock(reachability_updated_mu_);
  on_reachability_updated_ = std::move(callback);
}

void ProductMesh::ReachabilityUpdated() {
  std::lock_guard lock(reachability_updated_mu_);
  if (on_reachability_updated_) {
    on_reachability_updated_(); // under the lock: a callback replaced or cleared never runs after (the app's posts)
  }
}

bool ProductMesh::NoteObservedAddress() {
  if (!mesh_) {
    return false;
  }
  const std::string observed = Reachability().signals.dial_back_observed;
  if (observed.empty()) {
    return false;
  }
  // Our public mapping moved (a NAT rebind, or a network change's re-probe): mobility churn (k6).
  const bool moved = !last_observed_addr_.empty() && observed != last_observed_addr_;
  last_observed_addr_ = observed;
  return moved;
}

void ProductMesh::TickReachabilityUx(const bool node) {
  if (!node) {
    return;
  }
  const mesh::ReachabilitySnapshot snap = Reachability();
  if (snap.status != mesh::ReachabilityStatus::OutboundOnly && snap.status != mesh::ReachabilityStatus::Blocked) {
    reachability_outbound_since_ms_ = 0;
    return;
  }
  const auto now = static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
          .count());
  if (reachability_outbound_since_ms_ == 0) {
    reachability_outbound_since_ms_ = now;
    return;
  }
  if (reachability_banner_shown_ || now - reachability_outbound_since_ms_ < 30000) {
    return;
  }
  reachability_banner_shown_ = true;
  ReachabilityUpdated();
}

void ProductMesh::StartLinkState() {
  if (!mesh_ || !mesh_->IsRunning() || link_event_listener_.load(std::memory_order_acquire) != 0) {
    return;
  }
  const std::optional<pp::amp::AmpGuest> guest = mesh_->AmpGuest();
  if (!guest) {
    return;
  }
  // The count follows each link event (up, down, a dial that failed), read from Amp's lock-free count on the lane,
  // with no tick of its own to wake an idle pump. The listener goes (StopLinkState) before the runtime does.
  const pp::amp::LinkEventListenerId id =
      mesh_->AddLinkEventListener([count = link_count_, guest = *guest](const pp::amp::LinkEvent&) {
        count->store(guest.CountLinks(), std::memory_order_relaxed);
      });
  link_event_listener_.store(id, std::memory_order_release);
  link_count_->store(guest->CountLinks(), std::memory_order_relaxed);
  // The lane publishes link state at its walks; the UI reads that (the chat header, the status bar, the transports'
  // reachability), never the links under the io lock (#816). Turning it on is the node's host's: the host method (mesh v12), kept
  // across the mesh's Stop and Start.
  mesh_->PublishLinkState();
}

void ProductMesh::StopLinkState() {
  const uint64_t id = link_event_listener_.exchange(0, std::memory_order_acq_rel);
  if (id != 0 && mesh_) {
    mesh_->RemoveLinkEventListener(id);
  }
  link_count_->store(0, std::memory_order_relaxed);
}

void ProductMesh::WatchLaneTurns() {
  if (!mesh_ || !mesh_->IsRunning()) {
    return;
  }
  // The lane must stay short: what blocks belongs on a worker (#816: a download in a lane callback held the io lock for
  // its whole length, which with a wait on that lock from inside SDL's event watch hung the app). Named so it is fixed.
  constexpr std::chrono::milliseconds kSlowMeshTurn{50};
  struct Rate {
    std::mutex mu;
    std::chrono::steady_clock::time_point last{};
    int unreported = 0;
  };
  auto rate = std::make_shared<Rate>();
  // A burst of lane work (a reconnect storm, a large sync) yields to the socket, the link walk and keepalives once a turn
  // has run 10 ms; the rest runs in the next turn, at once. The role's preset sets it (pp-cpp-mesh v11.3, every role),
  // which this used to. Told on the driver thread after the turn, outside the io lock: rate-limited here.
  mesh_->AddSlowTurnObserver(kSlowMeshTurn, [rate](const mesh::MeshHost::SlowTurn& turn) {
    const auto now = std::chrono::steady_clock::now();
    int more = 0;
    {
      std::lock_guard lock(rate->mu);
      if (rate->last != std::chrono::steady_clock::time_point{} && now - rate->last < std::chrono::seconds(10)) {
        ++rate->unreported;
        return;
      }
      rate->last = now;
      more = std::exchange(rate->unreported, 0);
    }
    logging::getLogger("Mesh.Lane").warning << "slow mesh turn " << turn.total.count() << " ms: " << turn.slowest_part
                                            << " " << turn.slowest.count() << " ms"
                                            << (turn.slowest_what.empty() ? "" : " in ") << turn.slowest_what
                                            << (more > 0 ? " (+" + std::to_string(more) + " more since the last)" : "");
  });
}

void ProductMesh::ConfigureQueries(const QueryInputs& inputs) {
  if (!mesh_ || !mesh_->IsRunning() || inputs.identity == nullptr) {
    return;
  }
  const bool node = ResolveMeshRole(inputs.mesh) == MeshRole::Node;
  // The mesh registers the directory's nodes, puts them first among its seeds and query peers, and a node serves them
  // after its own row (pp-specs mesh-node-boundary MB001, MB002). The config's Amp providers are asked before them.
  mesh_->SetDirectoryRows(inputs.directory_nodes ? inputs.directory_nodes() : std::vector<mesh::MeshDirectoryNode>{});
  directory_providers_ =
      mesh_->AddQueryPeers(AmpDirectoryProviderKeys(inputs.directory), mesh::MeshQueryPeerRank::BeforeDerived);
  ConfigureDht(inputs, node);
  ConfigureDirectory(inputs, node);
}

void ProductMesh::ConfigureDht(const QueryInputs& inputs, const bool node_role) {
  // The DHT's liveness is the reach record's (pp-cpp-mesh docs/DHT.md D5); its query peers are the mesh's.
  if (!node_role) {
    // A client looks peers up and takes no part (pp-cpp-mesh's client setup, pp-specs DG015 1).
    mesh::ConfigureDhtClient(*mesh_, {.reach_held_down = inputs.reach_held_down, .tunables = inputs.mesh.dht});
    return;
  }
  ::pp::node::ConfigureNodeAmpDht(*mesh_, *inputs.identity, inputs.mesh, /*node_role=*/true, {},
                                  inputs.reach_held_down);
}

void ProductMesh::ConfigureDirectory(const QueryInputs& inputs, const bool node_role) {
  // A refresh asks a couple of providers that are up or answered lately — not every one, and not
  // one the mesh found gone (pp-cpp-mesh docs/PEER_REACH.md, § 5).
  if (!node_role) {
    mesh::ConfigureDirectoryClient(*mesh_, {.choose_query_peers = inputs.choose_directory_peers});
    return;
  }
  ::pp::node::ConfigureNodeAmpDirectory(*mesh_, /*node_role=*/true, {}, inputs.choose_directory_peers);
  MeshConfig mesh_cfg = inputs.mesh;
  NormalizeMeshConfig(mesh_cfg, ActiveBackend());
  // A node tells its peers what it runs (N032); a client keeps its version to itself.
  mesh_->SetAdvertisedNodeInfo(AppVersionString(), {});
  // The twin lists this node (its addresses current at each request), then the nodes the directory knows.
  mesh_->SetOwnDirectoryRow(::pp::node::LocalMeshOwnRow(*inputs.identity, mesh_cfg, AppVersionString()),
                            /*serve_known_rows=*/true);
}

void ProductMesh::ApplyServing(const MeshConfig& config) {
  if (!mesh_) {
    return;
  }
  const bool node = ResolveMeshRole(config) == MeshRole::Node;
  // Amp L4 inbound hosting is gated per server (no TCP circuit / media relay); false where the relay does not run.
  (void)mesh_->SetCircuitRelayServeInbound(node && config.capabilities.circuit_relay);
  (void)mesh_->SetMediaRelayServeInbound(node && config.capabilities.media_relay);
}

void ProductMesh::Stop() {
  if (mesh_) {
    mesh_->Stop();
  }
}

void ProductMesh::Release() {
  {
    std::lock_guard lock(budget_mu_); // a budget read in progress finishes before the mesh goes
    budget_guest_.reset();
  }
  app_protocols_.Release();
  directory_providers_.Release();
  running_role_.store(-1, std::memory_order_release);
  mesh_.reset();
}

mesh::MeshRole ProductMesh::StartRole(const MeshConfig& mesh, const bool mobile) {
  MeshConfig normalized = mesh;
  NormalizeMeshConfig(normalized, ActiveBackend());
  mesh::MeshHostConfig host_cfg; // a client serves nothing
  if (ResolveMeshRole(normalized) == MeshRole::Node) {
    ::pp::node::ApplyNodeHosting(host_cfg, mesh, /*node_role=*/true); // as Start does
  }
  return MeshRoleServing(host_cfg.services, mobile);
}

std::optional<mesh::MeshRole> ProductMesh::RunningRole() const {
  const int role = running_role_.load(std::memory_order_acquire);
  return role < 0 ? std::nullopt : std::optional<mesh::MeshRole>(static_cast<mesh::MeshRole>(role));
}

pp::amp::TrafficBudget ProductMesh::TransferBudget(const pp::amp::TrafficClass cls) const {
  std::lock_guard lock(budget_mu_);
  return budget_guest_ ? budget_guest_->TransferBudget(cls) : pp::amp::TrafficBudget{};
}

void ProductMesh::WatchNetwork(std::function<void(const NetworkChange&)> on_change) {
  if (network_monitor_) {
    return;
  }
  StartDeviceConditions(); // before the monitor: its first state is the baseline the conditions start from
  network_monitor_ = std::make_unique<NetworkMonitor>();
  if (!network_monitor_->Start(std::move(on_change))) {
    log().info << "network monitor unavailable on this platform";
  }
}

void ProductMesh::StartDeviceConditions() {
  {
    std::lock_guard lock(conditions_mu_);
    conditions_mesh_ = mesh_.get();
  }
  device_conditions_ = std::make_unique<DeviceConditionsReporter>([this](const mesh::MeshDeviceConditions& c) {
    std::lock_guard lock(conditions_mu_);
    if (conditions_mesh_) {
      conditions_mesh_->SetDeviceConditions(c);
    }
  });
  DeviceConditionsReporter* reporter = device_conditions_.get();
  reporter->OnLifecycle(!AppLifecycle::IsForeground(), AppLifecycle::StaysConnected());
  // The background listener runs inside the platform's callback: quick, and it takes no mesh lock (the mesh only posts).
  lifecycle_listeners_.push_back(AppLifecycle::AddBackgroundListener(
      [reporter]() { reporter->OnLifecycle(true, AppLifecycle::StaysConnected()); }));
  lifecycle_listeners_.push_back(AppLifecycle::AddForegroundListener(
      [reporter]() { reporter->OnLifecycle(false, AppLifecycle::StaysConnected()); }));
  lifecycle_listeners_.push_back(AppLifecycle::AddStayConnectedListener(
      [reporter](const bool on) { reporter->OnLifecycle(!AppLifecycle::IsForeground(), on); }));
  power_monitor_ = std::make_unique<PowerMonitor>();
  if (!power_monitor_->Start([reporter](const bool low_power) { reporter->OnLowPower(low_power); })) {
    log().info << "no low-power mode on this platform";
  }
}

void ProductMesh::StopDeviceConditions() {
  for (const uint64_t id : lifecycle_listeners_) {
    AppLifecycle::RemoveListener(id);
  }
  lifecycle_listeners_.clear();
  if (power_monitor_) {
    power_monitor_->Stop();
    power_monitor_.reset();
  }
  {
    std::lock_guard lock(conditions_mu_); // a report in progress finishes first
    conditions_mesh_ = nullptr;
  }
  device_conditions_.reset();
}

void ProductMesh::StopWatchingNetwork() {
  if (network_monitor_) {
    network_monitor_->Stop();
    network_monitor_.reset();
  }
  StopDeviceConditions();
}

std::optional<mesh::LocalNetworkChange> ProductMesh::OnNetworkChanged(const NetworkChange& change) {
  if (device_conditions_) {
    device_conditions_->OnMetered(change.current.expensive); // metered, or the system's low-data mode
  }
  return ReactMeshToNetworkChange(change, mesh_.get());
}

void ProductMesh::StartLanDiscovery(std::function<void(const mesh::LanMdnsDiscoveredPeer&)> on_peer) {
  // Held while the account is being set up (SetLanDiscoveryAllowed): the first multicast use raises iOS's local
  // network alert, which must not cover the setup page.
  lan_gate_.Request([this, on_peer = std::move(on_peer)]() mutable {
    lan_mdns_ = std::make_unique<mesh::LanMdnsDiscovery>();
    lan_mdns_->SetOnDiscovered(std::move(on_peer));
    if (auto started = lan_mdns_->Start(); !started) {
      log().warning << "LAN mDNS discovery unavailable: " << started.error().message;
      log().info << "LAN discovery failed to start";
    } else {
      log().info << "LAN discovery started";
    }
  });
}

void ProductMesh::SetLanDiscoveryAllowed(const bool allowed) {
  lan_gate_.SetAllowed(allowed);
}

void ProductMesh::SetLanAccountRegistered(const bool registered) {
  lan_gate_.SetAccountRegistered(registered);
}

void ProductMesh::SetLanUserEnabled(const bool enabled) {
  lan_gate_.SetUserEnabled(enabled);
}

void ProductMesh::AdvertiseOnLan(const std::string& peer_id, const int amp_udp_port) {
  lan_gate_.Advertise(peer_id, amp_udp_port);
}

void ProductMesh::SyncLanAdvertisement(const std::function<bool()>& announce) {
  const bool amp_up = mesh_ && mesh_->IsRunning() && !mesh_->AmpListenMultiaddr().empty();
  if (!amp_up) {
    return;
  }
  if (!announce()) {
    AdvertiseOnLan({}, 0);
    return;
  }
  const std::string peer_id = mesh_->LocalPeerId();
  int amp_udp = 0;
  if (auto port = mesh::UdpPortFromAdpMultiaddr(mesh_->AmpListenMultiaddr())) {
    amp_udp = static_cast<int>(*port);
  }
  if (peer_id.empty() || amp_udp <= 0) {
    AdvertiseOnLan({}, 0);
    return;
  }
  AdvertiseOnLan(peer_id, amp_udp);
}

std::string MeshDirectoryNodesPath(const std::string& profile_data_dir) {
  return (std::filesystem::path(profile_data_dir) / "mesh_directory_nodes.json").string();
}

std::string MeshNodeReputationPath(const std::string& profile_data_dir) {
  return (std::filesystem::path(profile_data_dir) / "mesh_node_reputation.json").string();
}

std::string MeshLastGoodRelaysPath(const std::string& profile_data_dir) {
  return (std::filesystem::path(profile_data_dir) / "mesh_last_good_relays.json").string();
}

void ProductMesh::LoadLastGoodRelays(const std::string& profile_data_dir) {
  const std::string path = profile_data_dir.empty() ? std::string{} : MeshLastGoodRelaysPath(profile_data_dir);
  {
    std::lock_guard lock(relay_memory_mu_);
    if (last_good_relays_->Path() == path) {
      return; // a mesh restart in one profile: what this run noted (a save may still be queued) stands
    }
  }
  auto store = std::make_shared<mesh::LastGoodRelayStore>(path);
  store->Load();
  log().info << "last good relays loaded count=" << store->Relays().size();
  std::lock_guard lock(relay_memory_mu_);
  last_good_relays_ = std::move(store);
}

std::vector<std::string> ProductMesh::LastGoodRelays() const {
  std::lock_guard lock(relay_memory_mu_);
  return last_good_relays_->Relays();
}

void ProductMesh::SetOnRelayChosen(std::function<void(const std::string& relay_peer_id)> hook) {
  std::lock_guard lock(relay_memory_mu_);
  on_relay_chosen_ = std::move(hook);
}

void ProductMesh::NoteGoodRelayLocked(const std::string& relay_peer_id) {
  if (last_good_relays_->Note(relay_peer_id)) {
    // A file write: never on connectivity's lane.
    AppRuntime::PostWorkerNormal([store = last_good_relays_]() { store->Save(); });
  }
}

void ProductMesh::NoteGoodRelay(const std::string& relay_peer_id) {
  std::lock_guard lock(relay_memory_mu_);
  NoteGoodRelayLocked(relay_peer_id);
}

void ProductMesh::OnRelayChosen(const std::string& relay_peer_id) {
  std::lock_guard lock(relay_memory_mu_);
  NoteGoodRelayLocked(relay_peer_id);
  if (on_relay_chosen_) {
    on_relay_chosen_(relay_peer_id); // under the lock: a hook replaced or cleared never runs after
  }
}

std::shared_ptr<mesh::MeshNodeReputation> ProductMesh::NodeReputation() const {
  std::lock_guard lock(reputation_mu_);
  return node_reputation_;
}

void ProductMesh::StartDirectoryCache(mesh::IDirectoryClient& directory, const std::string& profile_data_dir,
                                      const std::string& source, std::function<void()> on_updated,
                                      const bool refresh_now) {
  StopDirectoryCache();
  {
    auto reputation = std::make_shared<mesh::MeshNodeReputation>();
    reputation->SetPersistPath(MeshNodeReputationPath(profile_data_dir));
    reputation->Load();
    std::lock_guard lock(reputation_mu_);
    node_reputation_ = std::move(reputation);
  }
  mesh::IDirectoryClient* client = &directory;
  directory_cache_ = std::make_unique<mesh::MeshDirectoryCache>(
      [client]() -> Roe<std::vector<mesh::MeshDirectoryNode>> {
        // Sync fetcher: the directory's node list over HTTP (tests / async-unset path).
        auto hits = client->ListMeshNodes();
        if (!hits) {
          return hits.error();
        }
        return mesh::MeshDirectoryNodesFromHits(*hits);
      },
      AppRuntimeMeshExecutors().blocking);
  directory_cache_->SetPersistPath(MeshDirectoryNodesPath(profile_data_dir));
  directory_cache_->SetSource(source); // a list saved from another directory is not loaded (pp-cpp-mesh 10.2.0)
  directory_cache_->LoadPersisted();
  // With no node at hand (a first launch; a backend with no compiled seeds), the directory is the mesh's only way in:
  // a failed fetch is retried sooner until the first nodes arrive (MaybeRefreshDirectory restores the usual pause).
  directory_retry_fast_ = directory_cache_->Snapshot().empty();
  if (directory_retry_fast_) {
    directory_cache_->SetFailureBackoff(kDirectoryRetryWithoutNodes);
  }
  // N029 nd4: the Amp directory twin first (no worker park), then HTTP on Normal.
  directory_cache_->SetAsyncFetcher(
      [this, client](std::function<void(Roe<std::vector<mesh::MeshDirectoryNode>>)> done) {
        auto fetch_http = [client, done]() {
          AppRuntime::PostWorkerNormal([client, done]() {
            auto hits = client->ListMeshNodes();
            if (!hits) {
              done(hits.error());
              return;
            }
            done(mesh::MeshDirectoryNodesFromHits(*hits));
          });
        };
        if (mesh_ && mesh_->IsRunning()) {
          // Answered once, an error too (the twin down, the mesh stopping): HTTP then.
          mesh_->ListDirectoryNodes([done, fetch_http](mesh::MeshHost::DirectoryNodesRoe amp_nodes) {
            if (amp_nodes) {
              auto rows = mesh::MeshDirectoryNodesFromHits(*amp_nodes);
              if (!rows.empty()) {
                done(std::move(rows));
                return;
              }
            }
            fetch_http();
          });
          return;
        }
        fetch_http();
      });
  directory_cache_->SetOnUpdated(std::move(on_updated));
  if (refresh_now) {
    directory_cache_->RequestRefresh();
  }
}

std::vector<mesh::MeshDirectoryNode> ProductMesh::DirectoryNodesSnapshot() const {
  return directory_cache_ ? directory_cache_->Snapshot() : std::vector<mesh::MeshDirectoryNode>{};
}

void ProductMesh::RefreshDirectory() {
  if (directory_cache_) {
    directory_cache_->RequestRefresh();
  }
}

void ProductMesh::MaybeRefreshDirectory() {
  if (!directory_cache_) {
    return;
  }
  if (directory_retry_fast_ && !directory_cache_->Snapshot().empty()) {
    directory_retry_fast_ = false;
    directory_cache_->SetFailureBackoff(kDirectoryRetry);
  }
  directory_cache_->MaybeRefresh();
}

void ProductMesh::StopDirectoryCache() {
  directory_cache_.reset();
  directory_retry_fast_ = false;
  std::lock_guard lock(reputation_mu_);
  node_reputation_ = std::make_shared<mesh::MeshNodeReputation>(); // the closed profile's stays on its disk
}

void ProductMesh::StopLanMdns() {
  if (lan_mdns_) {
    lan_mdns_->Stop();
    lan_mdns_.reset();
    log().info << "LAN discovery stopped";
  }
}

void ProductMesh::StopLanDiscovery() {
  lan_gate_.Cancel();
}

void ProductMesh::SetMeshInputs(const MeshConnectivityWiringInputs& inputs) {
  connectivity_->SetDeps(MakeMeshConnectivityDeps(inputs));
  MeshConnectivityWiringInputs with_memory = inputs;
  with_memory.last_good_relays = [this]() { return LastGoodRelays(); }; // K015: the park's first dials
  hop_feed_->SetInputs(std::move(with_memory));
}

void ProductMesh::WireMeshObjects() {
  hop_feed_->Start(); // the policy is in before connectivity wires
  connectivity_->Wire();
  media_relay_->Wire();
}

void ProductMesh::DetachMeshObjects() {
  media_relay_->ResetRelayClient();
  connectivity_->ResetDialRegistry();
}

void ProductMesh::BeginMeshStop() {
  hop_feed_->Stop(); // its inputs read the mesh
  connectivity_->InvalidateAsyncOps();
}

void ProductMesh::DropMediaRelayClient() {
  media_relay_->ResetRelayClient();
}

void ProductMesh::EndMeshStop() {
  connectivity_->ResetAfterMeshStop();
}

void ProductMesh::RefreshMeshView() {
  connectivity_->RefreshLocalView(); // advertised addrs follow the probe (media consumers' view)
  hop_feed_->PushSoon();             // seed reachability gates the rendezvous surface
}

void ProductMesh::PushHopPolicySoon() {
  hop_feed_->PushSoon();
}

void ProductMesh::StayReachable(const bool want) {
  if (!want) {
    if (stay_reachable_timer_ != 0) {
      AppRuntime::CancelCoordinatorTimer(stay_reachable_timer_);
      stay_reachable_timer_ = 0;
    }
    return;
  }
  if (stay_reachable_timer_ != 0) {
    return;
  }
  // A seed reservation lasts about 30 s; renewing every 20 s keeps contacts able to reach this device by its
  // PeerId through a seed, with no relay (docs/contracts/ACCOUNT_CARD.md).
  const auto renew = [this]() {
    AppRuntime::PostUI([this]() {
      if (stay_reachable_timer_ != 0 && mesh_) {
        connectivity_->Rendezvous().ReserveOnBootstrapSeeds();
      }
    });
  };
  renew();
  stay_reachable_timer_ = AppRuntime::ScheduleCoordinatorRepeating(std::chrono::seconds(20), renew);
}

void ProductMesh::ClearMeshObjects() {
  StayReachable(false);
  media_relay_->Clear();
  hop_feed_->Stop();
  connectivity_->Clear();
}

} // namespace pp::dude::product
