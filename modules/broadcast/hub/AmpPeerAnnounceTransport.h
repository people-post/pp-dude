#pragma once

#include "broadcast/hub/BroadcastRpc.h"
#include "amp/L3/ChannelPolicy.h"
#include "broadcast/PeerAnnounceFeed.h"
#include "broadcast/PeerAnnounceRpcCodec.h"

#include "common/Error.h"

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "broadcast/types/Names.h"

namespace pp::broadcast {

/**
 * `/pp/rpc/peer-announce/1.0.0` tip push/ack on a node's port (Spine B 1:1; pp-cpp-comms' `PeerPort`, CR031 step 9):
 * serves the pushes followers' publishers send, and pushes ours (each follower reached as `BroadcastPeerReach` says). Domain codecs/feed stay
 * Amp-free.
 */
class AmpPeerAnnounceTransport {
public:
  using WorkerPost = std::function<void(std::function<void()>)>;
  /** Resolve publisher ML-DSA-65 public key for tip.peer_id (device key). */
  using ResolvePublisherKey = std::function<std::optional<std::vector<uint8_t>>(const std::string& peer_id)>;
  /** Fired after a tip is verified and ingested into the local feed (any thread). */
  using OnTipIngested = std::function<void(const PeerAnnounceTip& tip)>;

  /**
   * On `port` (the peer-announce protocol's, made with `PortPolicy`; null: serves nothing and every push fails until
   * Attach), each follower pushed to reached as `reach` says. Pushes are ingested on `post_worker` (none: inline on the
   * io lane).
   */
  AmpPeerAnnounceTransport(std::shared_ptr<pp::peer_rpc::PeerPort> port, BroadcastPeerReach reach,
                           PeerAnnounceFeed& feed, WorkerPost post_worker = {}, ResolvePublisherKey resolve_key = {});
  ~AmpPeerAnnounceTransport();

  AmpPeerAnnounceTransport(const AmpPeerAnnounceTransport&) = delete;
  AmpPeerAnnounceTransport& operator=(const AmpPeerAnnounceTransport&) = delete;

  void Start();
  void Stop();
  /** Serve and push on `port` from now on (a rewired mesh's: a rewire detaches the last one). */
  void Attach(std::shared_ptr<pp::peer_rpc::PeerPort> port);

  /**
   * The wire (as released peers see it): the policy the port is made with (a push opens with it, class Control), and
   * the one a peer's push channel is bound with (kept open for the ack).
   */
  static pp::amp::ChannelPolicy PortPolicy();
  static pp::amp::ChannelPolicy InboundPolicy();

  void SetPublisherKeyResolver(ResolvePublisherKey resolve_key);
  void SetOnTipIngested(OnTipIngested cb);

  bool IsPeerReachable(const std::string& peer_identity_value) const;

  /** `on_done` once: on the io lane (or at once on the caller for a push that never left). */
  void PushTipAsync(const std::string& peer_key, const PeerAnnounceTip& tip,
                    std::function<void(Roe<PeerAnnounceTipAck>)> on_done);
  PeerAnnounceFeed& Feed() { return feed_; }
  const PeerAnnounceFeed& Feed() const { return feed_; }

private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  PeerAnnounceFeed& feed_;
  std::unique_ptr<pp::peer_rpc::PeerRpcServer> server_;
  bool started_ = false;
};

} // namespace pp::broadcast
