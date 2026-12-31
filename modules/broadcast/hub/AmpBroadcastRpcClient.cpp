#include "broadcast/hub/AmpBroadcastRpcClient.h"
#include "core/types/Localized.h"

#include "broadcast/hub/BroadcastRpc.h"

#include <atomic>
#include <utility>
#include <variant>
#include <vector>
#include "broadcast/types/Names.h"

namespace pp::broadcast {

struct AmpBroadcastRpcClient::State {
  std::shared_ptr<pp::peer_rpc::PeerPort> port;
  BroadcastPeerReach reach;
  std::atomic<bool> stopped{false};
};

namespace {

using State = AmpBroadcastRpcClient::State;
constexpr auto kRoundTripTimeout = AmpBroadcastRpcClient::kDefaultTimeout;

PortRoundTripErrors RoundTripErrors() {
  PortRoundTripErrors errors;
  errors.not_reachable =
      Error("Peer-direct endpoint not registered").WithUser(Localized("broadcast.err.no_peer_address"));
  errors.open_failed =
      Error("amp broadcast: channel open failed").WithUser(Localized("broadcast.err.control_unconfirmed"));
  errors.send_failed =
      Error("Failed to send broadcast request").WithUser(Localized("broadcast.err.control_unconfirmed"));
  errors.no_reply = Error("Failed to read broadcast response").WithUser(Localized("broadcast.err.control_unconfirmed"));
  errors.timed_out = Error("amp broadcast send timed out").WithUser(Localized("broadcast.err.control_timeout"));
  return errors;
}

/** One request to `peer_key`, its one response decoded as `ResponseT` (`expect_label` names it in the error). */
template <typename ResponseT>
void RoundTripAsync(const std::shared_ptr<State>& state, const BroadcastPeerReach& reach, const std::string& peer_key,
                    Roe<std::string> request_json, const char* expect_label,
                    std::function<void(Roe<ResponseT>)> on_done,
                    std::chrono::milliseconds timeout = kRoundTripTimeout) {
  if (!on_done) {
    on_done = [](Roe<ResponseT>) {};
  }
  if (!request_json) {
    on_done(request_json.error());
    return;
  }
  if (state->stopped.load(std::memory_order_acquire)) {
    on_done(Error("amp broadcast client stopped"));
    return;
  }
  std::vector<uint8_t> body(request_json->begin(), request_json->end());
  PortRoundTrip(state->port, reach, peer_key, std::move(body), timeout, RoundTripErrors(),
                [state, expect_label, on_done = std::move(on_done)](Roe<std::vector<uint8_t>> frame) {
                  if (state->stopped.load(std::memory_order_acquire)) {
                    on_done(Error("amp broadcast client stopped"));
                    return;
                  }
                  if (!frame) {
                    on_done(frame.error());
                    return;
                  }
                  auto decoded = DecodeBroadcastRpcJson(std::string(frame->begin(), frame->end()));
                  if (!decoded) {
                    on_done(decoded.error());
                    return;
                  }
                  if (!std::holds_alternative<ResponseT>(*decoded)) {
                    on_done(Error(std::string("broadcast response was not ") + expect_label));
                    return;
                  }
                  on_done(std::get<ResponseT>(std::move(*decoded)));
                });
}

} // namespace

AmpBroadcastRpcClient::AmpBroadcastRpcClient(std::shared_ptr<pp::peer_rpc::PeerPort> port, BroadcastPeerReach reach)
    : state_(std::make_shared<State>()) {
  state_->port = std::move(port);
  state_->reach = std::move(reach);
}

AmpBroadcastRpcClient::~AmpBroadcastRpcClient() {
  Stop();
}

pp::amp::ChannelPolicy AmpBroadcastRpcClient::OpenPolicy() {
  return BroadcastRpcOpenPolicy();
}

void AmpBroadcastRpcClient::Stop() {
  state_->stopped.store(true, std::memory_order_release);
}

void AmpBroadcastRpcClient::RequestTicketAsync(const std::string& peer_key, const BroadcastTicketRequest& req,
                                               std::function<void(Roe<BroadcastTicketResponse>)> on_done) {
  RoundTripAsync<BroadcastTicketResponse>(state_, state_->reach, peer_key, EncodeBroadcastTicketRequest(req),
                                          "ticket_response", std::move(on_done));
}

void AmpBroadcastRpcClient::RequestViewerAttachAsync(const std::string& peer_key,
                                                     const BroadcastViewerAttachRequest& req,
                                                     std::function<void(Roe<BroadcastViewerAttachResult>)> on_done,
                                                     std::chrono::milliseconds timeout) {
  RoundTripAsync<BroadcastViewerAttachResult>(state_, BroadcastPeerReach::Hop(), peer_key,
                                              EncodeBroadcastViewerAttachRequest(req), "viewer_attach_result",
                                              std::move(on_done), timeout);
}

void AmpBroadcastRpcClient::RequestRelaySlotWinAsync(const std::string& peer_key,
                                                     const BroadcastRelaySlotWinRequest& req,
                                                     std::function<void(Roe<BroadcastRelaySlotWinResult>)> on_done) {
  RoundTripAsync<BroadcastRelaySlotWinResult>(state_, BroadcastPeerReach::Hop(), peer_key,
                                              EncodeBroadcastRelaySlotWinRequest(req), "relay_slot_win_result",
                                              std::move(on_done));
}

} // namespace pp::broadcast
