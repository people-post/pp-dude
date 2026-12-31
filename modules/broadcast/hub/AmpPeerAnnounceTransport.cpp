#include "broadcast/hub/AmpPeerAnnounceTransport.h"
#include "core/types/Localized.h"

#include "broadcast/PeerAnnounceCodec.h"
#include "broadcast/PeerAnnounceRpcCodec.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "broadcast/types/Names.h"

namespace pp::broadcast {
namespace {

constexpr auto kSendTimeout = std::chrono::milliseconds(4000);

std::vector<uint8_t> JsonToBody(const std::string& json_utf8) {
  return std::vector<uint8_t>(json_utf8.begin(), json_utf8.end());
}

PortRoundTripErrors PushErrors() {
  PortRoundTripErrors errors;
  errors.not_reachable =
      Error("Peer-direct endpoint not registered").WithUser(Localized("broadcast.err.no_peer_address"));
  errors.open_failed =
      Error("amp peer-announce: channel open failed").WithUser(Localized("broadcast.err.tip_unconfirmed"));
  errors.send_failed =
      Error("Failed to send peer-announce tip_push").WithUser(Localized("broadcast.err.tip_unconfirmed"));
  errors.no_reply = Error("Failed to read peer-announce tip_ack").WithUser(Localized("broadcast.err.tip_unconfirmed"));
  errors.timed_out = Error("amp peer-announce send timed out").WithUser(Localized("broadcast.err.tip_timeout"));
  return errors;
}

} // namespace

struct AmpPeerAnnounceTransport::Impl {
  PeerAnnounceFeed* feed = nullptr;
  std::mutex feed_mutex;
  std::mutex resolver_mutex;
  ResolvePublisherKey resolve_key;
  OnTipIngested on_tip_ingested;
  std::atomic<bool> stopped{true};
  /** The port pushes open on (Attach replaces it from the app's thread; pushes read it from any). */
  mutable std::mutex port_mutex;
  std::shared_ptr<pp::peer_rpc::PeerPort> port;
  /** Set at construction; read from any thread. */
  BroadcastPeerReach reach;

  std::shared_ptr<pp::peer_rpc::PeerPort> Port() const {
    std::lock_guard lock(port_mutex);
    return port;
  }

  std::optional<std::vector<uint8_t>> ResolveKey(const std::string& peer_id) {
    ResolvePublisherKey resolver;
    {
      std::lock_guard lock(resolver_mutex);
      resolver = resolve_key;
    }
    if (!resolver) {
      return std::nullopt;
    }
    return resolver(peer_id);
  }

  PeerAnnounceTipAck IngestTip(const PeerAnnounceTip& tip) {
    PeerAnnounceTipAck ack;
    ack.seq = tip.seq;
    ack.epoch = tip.epoch;
    auto pk = ResolveKey(tip.peer_id);
    if (!pk || pk->empty()) {
      ack.ok = false;
      ack.error = "unknown publisher key";
      return ack;
    }
    if (auto verified = VerifyPeerAnnounceTip(tip, *pk); !verified) {
      ack.ok = false;
      ack.error = verified.error().message;
      return ack;
    }
    {
      std::lock_guard feed_lock(feed_mutex);
      feed->SetTrustedPublisherKey(*pk);
      if (auto ingested = feed->Ingest(tip); !ingested) {
        ack.ok = false;
        ack.error = ingested.error().message;
        return ack;
      }
    }
    OnTipIngested cb;
    {
      std::lock_guard resolver_lock(resolver_mutex);
      cb = on_tip_ingested;
    }
    if (cb) {
      cb(tip);
    }
    ack.ok = true;
    return ack;
  }

  /** A peer's tip_push (a worker thread): the tip_ack, or none for one that cannot be encoded. */
  std::optional<std::vector<uint8_t>> Answer(const std::vector<uint8_t>& body) {
    const std::string json_utf8(body.begin(), body.end());
    auto decoded = DecodePeerAnnounceRpcJson(json_utf8);
    PeerAnnounceTipAck ack;
    if (!decoded) {
      ack.ok = false;
      ack.error = decoded.error().message;
    } else if (!std::holds_alternative<PeerAnnounceTipPush>(*decoded)) {
      ack.ok = false;
      ack.error = "expected tip_push";
    } else {
      ack = IngestTip(std::get<PeerAnnounceTipPush>(*decoded).tip);
    }
    auto ack_json = EncodePeerAnnounceTipAck(ack);
    if (!ack_json) {
      return std::nullopt;
    }
    return JsonToBody(*ack_json);
  }
};

AmpPeerAnnounceTransport::AmpPeerAnnounceTransport(std::shared_ptr<pp::peer_rpc::PeerPort> port,
                                                   BroadcastPeerReach reach, PeerAnnounceFeed& feed,
                                                   WorkerPost post_worker, ResolvePublisherKey resolve_key)
    : impl_(std::make_shared<Impl>()), feed_(feed) {
  impl_->reach = std::move(reach);
  impl_->feed = &feed_;
  impl_->resolve_key = std::move(resolve_key);
  impl_->port = std::move(port);
  std::weak_ptr<Impl> weak = impl_;
  server_ = BroadcastRpcServer(
      [weak](std::vector<uint8_t> body, const std::string& /*remote_peer_id*/) -> std::optional<std::vector<uint8_t>> {
        auto impl = weak.lock();
        if (!impl || !impl->feed) {
          return std::nullopt;
        }
        return impl->Answer(body);
      },
      std::move(post_worker));
}

AmpPeerAnnounceTransport::~AmpPeerAnnounceTransport() {
  Stop();
}

pp::amp::ChannelPolicy AmpPeerAnnounceTransport::PortPolicy() {
  return BroadcastRpcOpenPolicy();
}

pp::amp::ChannelPolicy AmpPeerAnnounceTransport::InboundPolicy() {
  return BroadcastRpcInboundPolicy();
}

void AmpPeerAnnounceTransport::Start() {
  if (started_) {
    return;
  }
  started_ = true;
  impl_->stopped.store(false, std::memory_order_release);
  (void)server_->Attach(impl_->Port());
}

void AmpPeerAnnounceTransport::Stop() {
  // Idempotent: the destructor Stops again.
  if (!started_) {
    return;
  }
  started_ = false;
  impl_->stopped.store(true, std::memory_order_release);
  server_->Stop();
}

void AmpPeerAnnounceTransport::Attach(std::shared_ptr<pp::peer_rpc::PeerPort> port) {
  {
    std::lock_guard lock(impl_->port_mutex);
    impl_->port = port;
  }
  if (started_) {
    (void)server_->Attach(std::move(port));
  }
}

void AmpPeerAnnounceTransport::SetPublisherKeyResolver(ResolvePublisherKey resolve_key) {
  std::lock_guard lock(impl_->resolver_mutex);
  impl_->resolve_key = std::move(resolve_key);
}

void AmpPeerAnnounceTransport::SetOnTipIngested(OnTipIngested cb) {
  std::lock_guard lock(impl_->resolver_mutex);
  impl_->on_tip_ingested = std::move(cb);
}

bool AmpPeerAnnounceTransport::IsPeerReachable(const std::string& peer_identity_value) const {
  // The port's link-state reads: what the io lane published, never waiting for its turn (#816).
  const std::shared_ptr<pp::peer_rpc::PeerPort> port = impl_->Port();
  return PortCanReach(port, impl_->reach, peer_identity_value);
}

void AmpPeerAnnounceTransport::PushTipAsync(const std::string& peer_key, const PeerAnnounceTip& tip,
                                            std::function<void(Roe<PeerAnnounceTipAck>)> on_done) {
  if (!on_done) {
    on_done = [](Roe<PeerAnnounceTipAck>) {};
  }
  if (!started_) {
    on_done(Error("amp peer-announce service not started"));
    return;
  }
  auto push_json = EncodePeerAnnounceTipPush(tip);
  if (!push_json) {
    on_done(push_json.error());
    return;
  }
  std::weak_ptr<Impl> weak = impl_;
  PortRoundTrip(impl_->Port(), impl_->reach, peer_key, JsonToBody(*push_json), kSendTimeout, PushErrors(),
                [weak, on_done = std::move(on_done)](Roe<std::vector<uint8_t>> frame) {
                  auto impl = weak.lock();
                  if (!impl || impl->stopped.load(std::memory_order_acquire)) {
                    on_done(Error("amp peer-announce service stopped"));
                    return;
                  }
                  if (!frame) {
                    on_done(frame.error());
                    return;
                  }
                  auto decoded = DecodePeerAnnounceRpcJson(std::string(frame->begin(), frame->end()));
                  if (!decoded) {
                    on_done(decoded.error());
                    return;
                  }
                  if (!std::holds_alternative<PeerAnnounceTipAck>(*decoded)) {
                    on_done(Error("peer-announce response was not tip_ack"));
                    return;
                  }
                  on_done(std::get<PeerAnnounceTipAck>(*decoded));
                });
}

} // namespace pp::broadcast
