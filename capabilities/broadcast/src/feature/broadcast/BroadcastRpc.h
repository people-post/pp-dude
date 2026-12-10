#pragma once

#include "delivery/PeerPort.h"

#include "amp/L3/ChannelPolicy.h"
#include "amp/link/ProtocolPort.h"

#include "common/Error.h"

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

namespace pbr {

/**
 * The broadcast protocols' one request, one reply, on a node's protocol port (pp-cpp-comms' `PeerPort`: the mesh's
 * `MeshPeerPorts` in a product, Amp's `AmpPeerPorts` on a runtime with no mesh; pp-dude capability-repos CR031 step 9):
 * `/pp/rpc/broadcast/1.0.0` (tickets, admission, slot wins) and `/pp/rpc/peer-announce/1.0.0` (tip pushes). What their
 * transports share beyond the port: the wire, the asking side's round trip and the serving side's reply.
 *
 * The wire stays as released peers (pp-dude release/app-1.1, pp-node release/10.1) see it: a request channel opens
 * with `BroadcastRpcOpenPolicy` (Amp's control JSON: one read, then the reply closes it), and a peer's request channel
 * is bound with `BroadcastRpcInboundPolicy` (kept open for the worker's reply).
 */
pp::amp::ChannelPolicy BroadcastRpcOpenPolicy();
pp::amp::ChannelPolicy BroadcastRpcInboundPolicy();

/**
 * `peer_id` is linked, or has an address to dial — what a broadcast request opens to (the port's full reach then
 * dials, punches or takes a relay circuit). The guest's link-state reads, which answer as the io lane last published
 * (ProductMesh turns publishing on), never waiting for its turn (#816). False for a null port.
 */
bool PortCanReach(const std::shared_ptr<pp::delivery::PeerPort>& port, const std::string& peer_id);

/** What a round trip says when it fails, each with the user's text. */
struct PortRoundTripErrors {
  Error not_reachable;
  Error open_failed;
  Error send_failed;
  Error no_reply;
  Error timed_out;
};

/**
 * Open `port` to `peer_id` (full reach, once `PortCanReach`), send `request`, and hand back the first frame the peer
 * answers with; `done` once, within `timeout`: on the io lane (or at once on the caller for a request that never left:
 * no port, a peer the port cannot reach). The channel closes with the answer.
 */
void PortRoundTrip(const std::shared_ptr<pp::delivery::PeerPort>& port, const std::string& peer_id,
                   std::vector<uint8_t> request, std::chrono::milliseconds timeout, const PortRoundTripErrors& errors,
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
  bool Attach(std::shared_ptr<pp::delivery::PeerPort> port);
  /** Stop serving; requests already handed to the worker are answered no more. Idempotent. */
  void Stop();

private:
  struct State;
  std::shared_ptr<State> state_;
  mutable std::mutex mu_;
  std::shared_ptr<pp::delivery::PeerPort> port_; // mu_
};

} // namespace pbr
