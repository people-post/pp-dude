#pragma once

#include "broadcast/AnnounceNotificationInbox.h"
#include "broadcast/AnnounceOverlayReply.h"
#include "broadcast/PeerAnnounceFeed.h"
#include "broadcast/PeerAnnouncePublisher.h"
#include "broadcast/PeerAnnounceRpcCodec.h"
#include "broadcast/hub/AmpBroadcastTransport.h"
#include "broadcast/hub/AmpPeerAnnounceTransport.h"
#include "broadcast/hub/BroadcastRpc.h"
#include "common/Error.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "broadcast/types/Names.h"

namespace pp::broadcast {

/** What the broadcast services take from the node: its ports, a worker, and its keys. */
struct BroadcastServicesDeps {
  /**
   * The node's ports they serve and push on (the mesh's: pp-cpp-comms' `MeshPeerPorts`), lent for the constructor;
   * none: they serve nothing and every push fails until Attach.
   */
  pp::peer_rpc::PeerPorts* ports = nullptr;
  /** How a follower our tips are pushed to is reached (the address-disclosure audience's word). */
  BroadcastPeerReach reach;
  /** Where blocking work goes (the product: the worker pool; none: inline on the io lane). */
  std::function<void(std::function<void()>)> post_worker;
  /** A publisher's device ML-DSA-65 public key by peer id (tips and tickets are signed with it). */
  std::function<std::optional<std::vector<uint8_t>>(const std::string& peer_id)> publisher_key;
  /** This node's peer id and device ML-DSA-65 secret: none, and it cannot publish. */
  std::string local_peer_id;
  std::function<std::optional<std::vector<uint8_t>>()> device_secret;
};

/**
 * The live-broadcast services a node runs on the mesh, for as long as the mesh runs: the signed
 * peer-announce feed (tips pushed and pulled, our publisher, announce notifications) and the
 * broadcast ticket server (viewer tickets for our live programs). They serve on the mesh's ports, so they go
 * before the mesh stops, and move onto a rewired mesh's ports (Attach) keeping what they hold.
 */
class BroadcastServices {
public:
  explicit BroadcastServices(BroadcastServicesDeps deps);
  ~BroadcastServices();
  BroadcastServices(const BroadcastServices&) = delete;
  BroadcastServices& operator=(const BroadcastServices&) = delete;

  /** Serve and push on the ports `ports` makes now (after a rewire: the last wiring's are detached). */
  void Attach(pp::peer_rpc::PeerPorts& ports);

  /** Sign and record a program tip in our feed (followers pull it, or get it pushed). */
  Roe<PeerAnnounceTip> PublishTip(const PeerAnnouncePublisher::Draft& draft);
  /** Publish a tip and push it to one follower. */
  void PublishAndPushAsync(const std::string& peer_key, const PeerAnnouncePublisher::Draft& draft, int64_t now_ms,
                           std::function<void(Roe<PeerAnnounceTipAck>)> on_done);
  /** A viewer's overlay reply, rebroadcast as a live_chat tip (publisher policy decides before). */
  void PublishLiveChatFromOverlayAsync(const std::string& peer_key, const std::string& topic_id,
                                       const std::string& program_id, const std::string& join_handle,
                                       const std::string& viewer_peer_id, const AnnounceOverlayReplyBody& body,
                                       int64_t now_ms, std::function<void(Roe<PeerAnnounceTipAck>)> on_done);
  /** Latest stored signed tip for a program. */
  std::optional<PeerAnnounceTip> LatestTip(const std::string& peer_id, const std::string& topic_id,
                                           const std::string& program_id) const;
  AnnounceNotificationInbox& Notifications() { return notifications_; }

  /** Broadcaster: the ticket server mints viewer tickets for this live program. */
  void PutLiveProgramKey(const std::string& program_id, const std::string& join_handle,
                         AmpBroadcastTransport::LiveProgramKey key);
  void ClearLiveProgramKey(const std::string& program_id, const std::string& join_handle);

  AmpPeerAnnounceTransport& AnnounceTransport() { return *announce_; }
  AmpBroadcastTransport& TicketTransport() { return *tickets_; }

private:
  Roe<void> RequirePublisher() const;

  PeerAnnounceFeed feed_;
  AnnounceNotificationInbox notifications_;
  std::unique_ptr<PeerAnnouncePublisher> publisher_;
  // Declared after the feed and inbox they use: stopped (handlers removed) first.
  std::unique_ptr<AmpPeerAnnounceTransport> announce_;
  std::unique_ptr<AmpBroadcastTransport> tickets_;
};

} // namespace pp::broadcast
