#include "broadcast/hub/BroadcastRpc.h"

#include "amp/link/AmpGuest.h"
#include "amp/link/InboundReply.h"

#include <utility>

#include "broadcast/types/Names.h"

namespace pp::broadcast {

namespace {

Error WithDetail(const Error& base, const std::string& detail) {
  Error out = base;
  if (!detail.empty()) {
    out.message += ": " + detail;
  }
  return out;
}

} // namespace

pp::amp::ChannelPolicy BroadcastRpcOpenPolicy() {
  return pp::amp::ControlJsonChannelPolicy();
}

pp::amp::ChannelPolicy BroadcastRpcInboundPolicy() {
  return pp::amp::InboundReplyPolicy(pp::amp::ControlJsonChannelPolicy());
}

BroadcastPeerReach BroadcastPeerReach::Everyone() {
  BroadcastPeerReach reach;
  reach.allows_direct = [](const std::string& /*peer_id*/) { return true; };
  return reach;
}

BroadcastPeerReach BroadcastPeerReach::Hop() {
  BroadcastPeerReach reach;
  reach.service = true;
  return reach;
}

pp::peer_rpc::PeerReach BroadcastReachOf(const BroadcastPeerReach& reach, const std::string& peer_id) {
  if (reach.service) {
    return pp::peer_rpc::PeerReach::Service;
  }
  return reach.allows_direct && reach.allows_direct(peer_id) ? pp::peer_rpc::PeerReach::Full
                                                             : pp::peer_rpc::PeerReach::ExistingLinkOnly;
}

bool PortCanReach(const std::shared_ptr<pp::peer_rpc::PeerPort>& port, const BroadcastPeerReach& reach,
                  const std::string& peer_id) {
  if (!port || peer_id.empty()) {
    return false;
  }
  // Linked, or (inside the audience) an address to dial: the PeerId comms' targets pick for a key that is itself.
  const pp::peer_rpc::PeerReach how = BroadcastReachOf(reach, peer_id);
  if (!pp::peer_rpc::PeerTargets::Itself(how).Pick(port->Guest(), peer_id).empty()) {
    return true;
  }
  return how == pp::peer_rpc::PeerReach::ExistingLinkOnly && static_cast<bool>(reach.reach_device);
}

void PortRoundTrip(const std::shared_ptr<pp::peer_rpc::PeerPort>& port, const BroadcastPeerReach& reach,
                   const std::string& peer_id, std::vector<uint8_t> request, const std::chrono::milliseconds timeout,
                   const PortRoundTripErrors& errors, std::function<void(Roe<std::vector<uint8_t>>)> done) {
  if (!PortCanReach(port, reach, peer_id)) {
    done(errors.not_reachable);
    return;
  }
  const pp::peer_rpc::PeerReach how = BroadcastReachOf(reach, peer_id);
  auto ask = [port, peer_id, how, request = std::move(request), timeout, errors, done]() mutable {
    pp::peer_rpc::AskPeer(port,
                          pp::peer_rpc::PeerRpcRequest{
                              .peer_id = peer_id, .reach = how, .frames = {std::move(request)}, .timeout = timeout},
                          [errors, done](pp::peer_rpc::PeerRpcRoe answer) {
                            if (answer) {
                              done(std::move(answer.value()));
                              return;
                            }
                            const pp::peer_rpc::PeerRpcFailure& failure = answer.error();
                            switch (failure.GetCode()) {
                              case pp::peer_rpc::PeerRpcErr::NotOpened:
                                done(WithDetail(errors.open_failed, failure.message));
                                return;
                              case pp::peer_rpc::PeerRpcErr::NotSent:
                                done(WithDetail(errors.send_failed, failure.message));
                                return;
                              case pp::peer_rpc::PeerRpcErr::NoAnswer:
                                done(WithDetail(errors.no_reply, failure.message));
                                return;
                              case pp::peer_rpc::PeerRpcErr::TimedOut:
                                done(errors.timed_out);
                                return;
                            }
                          });
  };
  const std::optional<pp::amp::AmpGuest> guest = port->Guest();
  if (how != pp::peer_rpc::PeerReach::ExistingLinkOnly ||
      (guest && pp::peer_rpc::PeerTargets::Linked(*guest, peer_id))) {
    ask();
    return;
  }
  // Outside the audience with no link up: a relayed link first, then the ask over it (never a dial).
  if (!reach.reach_device) { // the link went down since PortCanReach
    done(errors.not_reachable);
    return;
  }
  reach.reach_device(peer_id, [ask = std::move(ask), errors, done](const bool reached) mutable {
    if (!reached) {
      done(errors.not_reachable);
      return;
    }
    ask();
  });
}

std::unique_ptr<pp::peer_rpc::PeerRpcServer> BroadcastRpcServer(BroadcastRpcAnswer answer,
                                                                pp::peer_rpc::PeerRpcServer::WorkerPost post_worker) {
  return std::make_unique<pp::peer_rpc::PeerRpcServer>(pp::peer_rpc::PeerRpcServer::Options{
      .inbound_policy = BroadcastRpcInboundPolicy(),
      .handler =
          [answer = std::move(answer)](std::vector<std::vector<uint8_t>> frames, const std::string& remote_peer_id,
                                       std::shared_ptr<pp::peer_rpc::PeerRpcReply> reply) {
            if (!answer) {
              return;
            }
            if (std::optional<std::vector<uint8_t>> out = answer(std::move(frames.front()), remote_peer_id)) {
              reply->Send(std::move(*out));
            }
          },
      .post_worker = std::move(post_worker)});
}

} // namespace pp::broadcast
