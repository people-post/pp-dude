#pragma once

#include "broadcast/hub/BroadcastRpc.h"
#include "amp/L3/ChannelPolicy.h"
#include "broadcast/BroadcastRpcCodec.h"

#include "common/Error.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include "broadcast/types/Names.h"

namespace pp::broadcast {

/**
 * Client side of `/pp/rpc/broadcast/1.0.0` (media-client-layers l4c): a viewer asks the
 * publisher for a ticket and a hop for admission; a relay asks its parent for a slot. One request,
 * one response, on a fresh channel of a node's port (pp-cpp-comms' `PeerPort`, reached as `BroadcastPeerReach`
 * says; CR031 step 9). The serving side (publisher tickets, hop admission) is `AmpBroadcastTransport`.
 *
 * Async completions run on the mesh IO thread (or inline for early failures). Stop() makes every
 * later completion report "stopped"; completions never touch the client object itself.
 */
class AmpBroadcastRpcClient {
public:
  static constexpr std::chrono::milliseconds kDefaultTimeout{4000};
  /**
   * Admission asks hops that may not serve the protocol at all (plain relays). Hosts on
   * pp-cpp-amp ≥ v2.3.0 refuse such opens at once (MeshHost enables SetRefuseUnhandledOpens);
   * relays on older Amp still ack and drop the request, so this short timeout remains the backstop.
   */
  static constexpr std::chrono::milliseconds kAdmissionTimeout{1500};

  /**
   * On `port` (the broadcast RPC's, opened with `OpenPolicy`); null: every request fails. A publisher asked for a
   * ticket is reached as `reach` says; a hop asked for admission or a slot, as a service (BroadcastPeerReach::Hop).
   */
  AmpBroadcastRpcClient(std::shared_ptr<pp::peer_rpc::PeerPort> port, BroadcastPeerReach reach);
  ~AmpBroadcastRpcClient();
  AmpBroadcastRpcClient(const AmpBroadcastRpcClient&) = delete;
  AmpBroadcastRpcClient& operator=(const AmpBroadcastRpcClient&) = delete;

  /** The wire (as released peers see it): what a request channel opens with. */
  static pp::amp::ChannelPolicy OpenPolicy();

  void Stop();

  void RequestTicketAsync(const std::string& peer_key, const BroadcastTicketRequest& req,
                          std::function<void(Roe<BroadcastTicketResponse>)> on_done);
  void RequestViewerAttachAsync(const std::string& peer_key, const BroadcastViewerAttachRequest& req,
                                std::function<void(Roe<BroadcastViewerAttachResult>)> on_done,
                                std::chrono::milliseconds timeout = kAdmissionTimeout);
  void RequestRelaySlotWinAsync(const std::string& peer_key, const BroadcastRelaySlotWinRequest& req,
                                std::function<void(Roe<BroadcastRelaySlotWinResult>)> on_done);

  struct State;

private:
  std::shared_ptr<State> state_;
};

} // namespace pp::broadcast
