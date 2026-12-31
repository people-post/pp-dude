#pragma once

#include "peer_rpc/PeerPort.h"
#include "peer_rpc/PeerRpc.h"

#include "amp/L3/ChannelPolicy.h"
#include "amp/link/ProtocolPort.h"

#include "common/Error.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "broadcast/types/Names.h"

namespace pp::broadcast {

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
 * How a broadcast request reaches a peer, by the address-disclosure audience (pp-cpp-comms' rule for a person's
 * device). Inside it (`allows_direct`): fully, as comms' PeerReach::Full (dial, punch, relay circuit). Outside it: over a
 * link that is up; with none, `reach_device` first makes one through a relay (a circuit, never a dial or a punch), and
 * the request goes over that. Empty `allows_direct`: every peer is outside. A media-relay hop is no person's device: it
 * is reached as a service (`Hop`).
 */
struct BroadcastPeerReach {
  /** Every peer inside: for a host with no address-disclosure audience (tests, probes). */
  static BroadcastPeerReach Everyone();
  /**
   * A media-relay hop a program names (admission, a parent's slot): a service, reached fully whoever the audience
   * holds (comms' PeerReach::Service), as attaching to it for the media reaches it.
   */
  static BroadcastPeerReach Hop();

  /** Reached as a service (Hop): the audience is not asked. */
  bool service = false;

  std::function<bool(const std::string& peer_id)> allows_direct;
  /** `done(reached)` once, on any thread. None: a peer outside the audience with no link up is not asked. */
  std::function<void(const std::string& peer_id, std::function<void(bool reached)> done)> reach_device;
};

/** The reach a broadcast request to `peer_id` states: Service for a hop; Full inside the audience, ExistingLinkOnly outside. */
pp::peer_rpc::PeerReach BroadcastReachOf(const BroadcastPeerReach& reach, const std::string& peer_id);

/**
 * `peer_id` can be asked: linked, or inside the audience with an address to dial (the port's full reach then dials,
 * punches or takes a relay circuit), or outside it with `reach_device` to make a relayed link. The guest's link-state
 * reads, which answer as the io lane last published (ProductMesh turns publishing on), never waiting for its turn
 * (#816). False for a null port.
 */
bool PortCanReach(const std::shared_ptr<pp::peer_rpc::PeerPort>& port, const BroadcastPeerReach& reach,
                  const std::string& peer_id);

/** What a round trip says when it fails, each with the user's text. */
struct PortRoundTripErrors {
  Error not_reachable;
  Error open_failed;
  Error send_failed;
  Error no_reply;
  Error timed_out;
};

/**
 * Ask `peer_id` on `port` (comms' AskPeer, reached as `reach` says, once `PortCanReach`) with `request`, and hand back
 * the first frame the peer answers with, or `errors`' text for why there is none; `done` once, within `timeout` of the
 * ask (a relayed link `reach_device` makes comes first): on the io lane (or at once on the caller for a request that
 * never left: no port, a peer the port cannot reach; or where `reach_device` answers that it could not reach it).
 */
void PortRoundTrip(const std::shared_ptr<pp::peer_rpc::PeerPort>& port, const BroadcastPeerReach& reach,
                   const std::string& peer_id, std::vector<uint8_t> request, std::chrono::milliseconds timeout,
                   const PortRoundTripErrors& errors, std::function<void(Roe<std::vector<uint8_t>>)> done);

/** The reply to `request` from `remote_peer_id` (the link's authenticated PeerId); none: the channel just closes. */
using BroadcastRpcAnswer =
    std::function<std::optional<std::vector<uint8_t>>(std::vector<uint8_t> request, const std::string& remote_peer_id)>;

/**
 * A server of one broadcast protocol (comms' PeerRpcServer): each peer's request channel is bound with
 * `BroadcastRpcInboundPolicy`, its one request frame handed to `answer` on the worker (none: inline on the io lane), and
 * what `answer` returns sent back; the channel closes after the reply (or with none). Attach a port to serve it; a
 * rewire detaches a mesh port: Attach the new wiring's.
 */
std::unique_ptr<pp::peer_rpc::PeerRpcServer> BroadcastRpcServer(BroadcastRpcAnswer answer,
                                                                pp::peer_rpc::PeerRpcServer::WorkerPost post_worker);

} // namespace pp::broadcast
