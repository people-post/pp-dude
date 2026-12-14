#include "feature/broadcast/BroadcastRpc.h"

#include "amp/link/AmpGuest.h"
#include "amp/link/InboundReply.h"

#include <utility>

#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pbr {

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

bool PortCanReach(const std::shared_ptr<pp::delivery::PeerPort>& port, const std::string& peer_id) {
  // Linked, or an address to dial: the PeerId comms' targets pick for a key that is itself, reached fully.
  return port && !peer_id.empty() && !pp::delivery::PeerTargets{}.Pick(port->Guest(), peer_id).empty();
}

void PortRoundTrip(const std::shared_ptr<pp::delivery::PeerPort>& port, const std::string& peer_id,
                   std::vector<uint8_t> request, const std::chrono::milliseconds timeout,
                   const PortRoundTripErrors& errors, std::function<void(Roe<std::vector<uint8_t>>)> done) {
  if (!PortCanReach(port, peer_id)) {
    done(errors.not_reachable);
    return;
  }
  pp::delivery::AskPeer(
      port, pp::delivery::PeerRpcRequest{.peer_id = peer_id, .frames = {std::move(request)}, .timeout = timeout},
      [errors, done = std::move(done)](pp::delivery::PeerRpcRoe answer) {
        if (answer) {
          done(std::move(answer.value()));
          return;
        }
        const pp::delivery::PeerRpcFailure& failure = answer.error();
        switch (failure.GetCode()) {
          case pp::delivery::PeerRpcErr::NotOpened:
            done(WithDetail(errors.open_failed, failure.message));
            return;
          case pp::delivery::PeerRpcErr::NotSent:
            done(WithDetail(errors.send_failed, failure.message));
            return;
          case pp::delivery::PeerRpcErr::NoAnswer:
            done(WithDetail(errors.no_reply, failure.message));
            return;
          case pp::delivery::PeerRpcErr::TimedOut:
            done(errors.timed_out);
            return;
        }
      });
}

std::unique_ptr<pp::delivery::PeerRpcServer> BroadcastRpcServer(BroadcastRpcAnswer answer,
                                                                pp::delivery::PeerRpcServer::WorkerPost post_worker) {
  return std::make_unique<pp::delivery::PeerRpcServer>(pp::delivery::PeerRpcServer::Options{
      .inbound_policy = BroadcastRpcInboundPolicy(),
      .handler =
          [answer = std::move(answer)](std::vector<std::vector<uint8_t>> frames, const std::string& remote_peer_id,
                                       std::shared_ptr<pp::delivery::PeerRpcReply> reply) {
            if (!answer) {
              return;
            }
            if (std::optional<std::vector<uint8_t>> out = answer(std::move(frames.front()), remote_peer_id)) {
              reply->Send(std::move(*out));
            }
          },
      .post_worker = std::move(post_worker)});
}

} // namespace pbr
