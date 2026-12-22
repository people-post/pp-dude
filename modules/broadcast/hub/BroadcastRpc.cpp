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

bool PortCanReach(const std::shared_ptr<pp::peer_rpc::PeerPort>& port, const std::string& peer_id) {
  // Linked, or an address to dial: the PeerId comms' targets pick for a key that is itself, reached fully.
  return port && !peer_id.empty() && !pp::peer_rpc::PeerTargets{}.Pick(port->Guest(), peer_id).empty();
}

void PortRoundTrip(const std::shared_ptr<pp::peer_rpc::PeerPort>& port, const std::string& peer_id,
                   std::vector<uint8_t> request, const std::chrono::milliseconds timeout,
                   const PortRoundTripErrors& errors, std::function<void(Roe<std::vector<uint8_t>>)> done) {
  if (!PortCanReach(port, peer_id)) {
    done(errors.not_reachable);
    return;
  }
  pp::peer_rpc::AskPeer(
      port, pp::peer_rpc::PeerRpcRequest{.peer_id = peer_id, .frames = {std::move(request)}, .timeout = timeout},
      [errors, done = std::move(done)](pp::peer_rpc::PeerRpcRoe answer) {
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
