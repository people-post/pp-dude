#pragma once

#include "amp/L3/ChannelPolicy.h"
#include "feature/broadcast/BroadcastRpc.h"
#include "lib/broadcast/BroadcastJoinTicket.h"
#include "lib/broadcast/BroadcastLadderLogic.h"
#include "lib/broadcast/BroadcastRpcCodec.h"

#include "core/crypto/CryptoTypes.h"

#include "common/Error.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pbr {

/**
 * Serving side of `/pp/rpc/broadcast/1.0.0` on a node's port (Spine F; pp-cpp-comms' `PeerPort`, CR031 step 9):
 * publisher ticket mint, hop ladder admit/redirect, relay slot-win. The asking side is
 * `feature/broadcast/AmpBroadcastRpcClient` (media-client-layers l4c). Domain codecs/ladder stay
 * Amp-free.
 */
class AmpBroadcastTransport {
public:
  using WorkerPost = std::function<void(std::function<void()>)>;
  /** Resolve publisher ML-DSA-65 public key (device key) for ticket verify. */
  using ResolvePublisherKey = std::function<std::optional<ByteVector>(const std::string& peer_id)>;
  /** Local publisher secret for minting tickets (device ML-DSA). */
  using ResolvePublisherSecret = std::function<std::optional<ByteVector>()>;
  /** Optional pairwise session key for wrapped_key_b64 mint/verify. */
  using ResolveViewerPairwiseKey = std::function<std::optional<ByteVector>(const std::string& viewer_peer_id)>;
  using ResolveNowMs = std::function<int64_t()>;

  /** Publisher-side media key material for an active live program. */
  struct LiveProgramKey {
    std::string publisher_peer_id;
    ByteVector media_key_bytes;
    uint32_t media_epoch = 1;
    std::string media_key_id;
    std::string hop_peer_id;
    /** Absolute expiry passed into minted tickets (0 → service picks now+ttl). */
    int64_t expires_at_ms = 0;
    int64_t ticket_ttl_ms = 24 * 60 * 60 * 1000;
  };

  /** Local hop capacity for viewer admit-or-redirect (B007). */
  struct HopAttachContext {
    size_t free_viewer_slots = 0;
    std::vector<std::string> whitelist_online_children;
    std::string self_peer_id;
    size_t max_redirect_hints = kDefaultBroadcastMaxRedirectHints;
    double jitter_unit = 0.0;
  };

  /** Local hop capacity for relay slot-win (B007). */
  struct HopSlotWinContext {
    size_t free_child_slots = 0;
    bool candidate_on_whitelist = false;
    bool slot_win_rate_limited = false;
    std::vector<std::string> demotable_viewer_peer_ids;
    size_t max_demotions = 1;
  };

  using ResolveHopAttachContext =
      std::function<HopAttachContext(const std::string& program_id, const std::string& join_handle)>;
  using ResolveHopSlotWinContext = std::function<HopSlotWinContext(
      const std::string& program_id, const std::string& join_handle, const std::string& relay_peer_id)>;

  /**
   * On `port` (the broadcast RPC's, made with `PortPolicy`; null: serves nothing until Attach). Requests are answered
   * on `post_worker` (none: inline on the io lane).
   */
  explicit AmpBroadcastTransport(std::shared_ptr<pp::delivery::PeerPort> port, WorkerPost post_worker = {});
  ~AmpBroadcastTransport();

  AmpBroadcastTransport(const AmpBroadcastTransport&) = delete;
  AmpBroadcastTransport& operator=(const AmpBroadcastTransport&) = delete;

  void Start();
  void Stop();
  /** Serve on `port` from now on (a rewired mesh's: a rewire detaches the last one). */
  void Attach(std::shared_ptr<pp::delivery::PeerPort> port);

  /**
   * The wire (as released peers see it): the policy the port is made with (a peer's request opens with it, class
   * Control), and the one a peer's request channel is bound with (kept open for the reply).
   */
  static pp::amp::ChannelPolicy PortPolicy();
  static pp::amp::ChannelPolicy InboundPolicy();

  void SetPublisherKeyResolver(ResolvePublisherKey resolve_key);
  void SetPublisherSecretResolver(ResolvePublisherSecret resolve_secret);
  void SetViewerPairwiseKeyResolver(ResolveViewerPairwiseKey resolve_pairwise);
  void SetNowMsResolver(ResolveNowMs resolve_now);
  void SetHopAttachResolver(ResolveHopAttachContext resolve_attach);
  void SetHopSlotWinResolver(ResolveHopSlotWinContext resolve_slot_win);

  /** Register / replace media key used when minting tickets for this live program. */
  void PutLiveProgramKey(const std::string& program_id, const std::string& join_handle, LiveProgramKey key);
  void ClearLiveProgramKey(const std::string& program_id, const std::string& join_handle);

private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
  std::unique_ptr<pp::delivery::PeerRpcServer> server_;
  std::shared_ptr<pp::delivery::PeerPort> port_;
  bool started_ = false;
};

} // namespace pbr
