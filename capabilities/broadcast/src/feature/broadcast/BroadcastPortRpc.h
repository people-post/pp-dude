#pragma once

#include "mesh/connectivity/MeshPort.h"

#include "amp/L3/ChannelPolicy.h"
#include "amp/link/AmpGuest.h"
#include "amp/link/ProtocolPort.h"

#include "common/Error.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pp::amp {
class AmpRuntime;
} // namespace pp::amp

namespace pbr {

/**
 * The broadcast protocols' one request, one reply, on a protocol port (`BroadcastPort` below: the mesh's
 * `MeshConnectivity::Port` in a product; pp-dude capability-repos CR031 step 9): `/pp/rpc/broadcast/1.0.0` (tickets,
 * admission, slot wins) and `/pp/rpc/peer-announce/1.0.0` (tip pushes). What their transports share: the port, the wire,
 * the asking side's round trip and the serving side's reply.
 *
 * The wire stays as released peers (pp-dude release/app-1.1, pp-node release/10.1) see it: a request channel opens
 * with `BroadcastRpcOpenPolicy` (Amp's control JSON: one read, then the reply closes it), and a peer's request channel
 * is bound with `BroadcastRpcInboundPolicy` (kept open for the worker's reply).
 */
pp::amp::ChannelPolicy BroadcastRpcOpenPolicy();
pp::amp::ChannelPolicy BroadcastRpcInboundPolicy();

/**
 * A protocol to a peer, as the broadcast transports use it: serve it, open it to a peer by PeerId, and the node's
 * link-state reads. `MeshBroadcastPort` is the product's (the mesh's port: its full reach — dial, punch, relay
 * circuit); `AmpBroadcastPort` is Amp's port on a runtime with no mesh (the in-memory harnesses, a tool): the peer's
 * link, or a dial of its registered addresses. The same seam as pp-cpp-comms' `PeerPort`, which this capability may not
 * include (comms' composition interface, CR030).
 *
 * Threading: Open, CanReach and Guest from any thread; callbacks (an open's answer, inbound channels, the handlers) on
 * the io lane; Serve and StopServing are setup and teardown.
 */
class BroadcastPort {
public:
  virtual ~BroadcastPort() = default;
  /** Each channel a peer opens arrives bound with the port's policy: set its handlers (or SetPolicy) before returning. */
  virtual bool Serve(pp::amp::ProtocolPort::Inbound on_inbound) = 0;
  virtual void StopServing() = 0;
  /** Open to `peer_id`; the session is bound with `handlers` at once; `done` once, on the io lane, within `within`. */
  virtual void Open(const std::string& peer_id, std::chrono::milliseconds within, pp::amp::PortHandlers handlers,
                    mesh::MeshPortOpenCb done) = 0;
  /**
   * `peer_id` is linked, or has an address to dial: the guest's link-state reads, which answer as the io lane last
   * published (ProductMesh turns publishing on), never waiting for its turn (#816).
   */
  virtual bool CanReach(const std::string& peer_id) const = 0;
  /** The node this port opens on (none once the mesh is down or the port detached). */
  virtual std::optional<pp::amp::AmpGuest> Guest() const = 0;
};

/** The mesh's port (`MeshConnectivity::Port`): an open reaches the peer first. Null for a null port. */
std::shared_ptr<BroadcastPort> MeshBroadcastPort(std::shared_ptr<mesh::MeshPort> port);
/** Amp's port of `protocol_id` on `runtime` (which outlives it), with no reach. Null when Amp makes none. */
std::shared_ptr<BroadcastPort> AmpBroadcastPort(pp::amp::AmpRuntime& runtime, const std::string& protocol_id,
                                                const pp::amp::ChannelPolicy& policy);

/**
 * Where a protocol's port comes from: the mesh's connectivity in a product (`MeshBroadcastPort` of
 * `MeshConnectivity::Port`); null while the mesh is not wired. Asked again after a rewire (a rewire detaches the ports
 * of the last wiring).
 */
using BroadcastPortFn =
    std::function<std::shared_ptr<BroadcastPort>(const std::string& protocol_id, const pp::amp::ChannelPolicy& policy)>;

/** What a round trip says when it fails, each with the user's text. */
struct PortRoundTripErrors {
  Error not_reachable;
  Error open_failed;
  Error send_failed;
  Error no_reply;
  Error timed_out;
};

/**
 * Open `port` to `peer_id`, send `request`, and hand back the first frame the peer answers with; `done` once, within
 * `timeout`: on the io lane (or at once on the caller for a request that never left: no port, a peer the port cannot
 * reach). The channel closes with the answer.
 */
void PortRoundTrip(const std::shared_ptr<BroadcastPort>& port, const std::string& peer_id, std::vector<uint8_t> request,
                   std::chrono::milliseconds timeout, const PortRoundTripErrors& errors,
                   std::function<void(Roe<std::vector<uint8_t>>)> done);

/**
 * Serves one protocol on a port: each peer's request channel is bound with `BroadcastRpcInboundPolicy`, its one
 * request frame handed to `answer` on the worker (none: inline on the io lane), and what `answer` returns sent back
 * on the lane; the channel closes after the reply (or with none). Serving stops at Stop, at Attach of another port,
 * and with the port's wiring (a rewire detaches a mesh port: Attach the new wiring's).
 */
class PortRequestServer {
public:
  using WorkerPost = std::function<void(std::function<void()>)>;
  /** The reply to `request` from `remote_peer_id` (the link's authenticated PeerId); none: the channel just closes. */
  using Answer = std::function<std::optional<std::vector<uint8_t>>(std::vector<uint8_t> request,
                                                                   const std::string& remote_peer_id)>;

  PortRequestServer(Answer answer, WorkerPost post_worker);
  ~PortRequestServer();
  PortRequestServer(const PortRequestServer&) = delete;
  PortRequestServer& operator=(const PortRequestServer&) = delete;

  /** Serve on `port` from now on (the previous one stops serving). False when it does not serve (null, detached). */
  bool Attach(std::shared_ptr<BroadcastPort> port);
  /** Stop serving; requests already handed to the worker are answered no more. Idempotent. */
  void Stop();

private:
  struct State;
  std::shared_ptr<State> state_;
  mutable std::mutex mu_;
  std::shared_ptr<BroadcastPort> port_; // mu_
};

} // namespace pbr
