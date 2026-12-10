#pragma once

// The broadcast transports' tests on Amp's in-memory harnesses (mesh/testing): Amp's ports on the harness's runtimes
// (pp-cpp-comms' AmpPeerPorts: no mesh, no reach — a peer's registered address), driven by hand, and the wire the
// transports must keep as released peers see it.

#include "delivery/PeerPort.h"
#include "feature/broadcast/BroadcastRpc.h"

#include "amp/L3/AmpChannelLimits.h"
#include "amp/L3/ChannelPolicy.h"
#include "amp/link/AmpRuntime.h"

#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pbr::broadcast_test {

/** Amp's port of `protocol_id` on `runtime` (which outlives it), made with `policy`. */
inline std::shared_ptr<pp::delivery::PeerPort> AmpPort(pp::amp::AmpRuntime& runtime, const std::string& protocol_id,
                                                       pp::amp::ChannelPolicy policy) {
  return pp::delivery::AmpPeerPorts(runtime)->Port(protocol_id, std::move(policy));
}

/** The ports a component asked for, in order: each protocol id and the policy its port is made with. */
class RecordedPorts final : public pp::delivery::PeerPorts {
public:
  /** Records, and makes none (`inner` null) or `inner`'s (which outlives this). */
  explicit RecordedPorts(pp::delivery::PeerPorts* inner = nullptr) : inner_(inner) {}

  std::vector<std::pair<std::string, pp::amp::ChannelPolicy>> made;

  std::shared_ptr<pp::delivery::PeerPort> Port(const std::string& protocol_id, pp::amp::ChannelPolicy policy) override {
    made.emplace_back(protocol_id, policy);
    return inner_ ? inner_->Port(protocol_id, std::move(policy)) : nullptr;
  }
  std::optional<pp::amp::AmpGuest> Guest() const override { return inner_ ? inner_->Guest() : std::nullopt; }
  void Prefetch(const std::string& peer_id) override {
    if (inner_) {
      inner_->Prefetch(peer_id);
    }
  }

private:
  pp::delivery::PeerPorts* inner_;
};

/**
 * The broadcast protocols' wire as released peers (pp-dude release/app-1.1, pp-node release/10.1) see it: class
 * Control, JSON up to Amp's chat stream limit, an 8 s read timeout, no keepalive tier; a request channel reads once
 * (the reply ends it), a served one is kept open for the reply.
 */
inline void ExpectReleasedRpcPolicy(const pp::amp::ChannelPolicy& got, const bool read_once, const std::string& where) {
  EXPECT_EQ(got.cls, pp::amp::ChannelClass::Control) << where;
  EXPECT_EQ(got.read_once, read_once) << where;
  EXPECT_EQ(got.max_message_bytes, pp::amp::AmpChannelLimits::kMaxChatStreamJsonBytes) << where;
  EXPECT_EQ(got.read_timeout, std::chrono::milliseconds(8000)) << where;
  EXPECT_EQ(got.keepalive, pp::amp::KeepaliveTier::None) << where;
}

/** `start(done)`, then drive the harness until `done` was told (bounded): its answer, or none. */
template <typename T, typename Harness>
std::optional<Roe<T>> DriveUntilAnswered(Harness& harness,
                                         const std::function<void(std::function<void(Roe<T>)>)>& start,
                                         const size_t max_rounds = 20000) {
  auto answer = std::make_shared<std::optional<Roe<T>>>();
  start([answer](Roe<T> value) { *answer = std::move(value); });
  harness.PumpUntil([answer]() { return answer->has_value(); }, max_rounds);
  return std::move(*answer);
}

} // namespace pbr::broadcast_test
