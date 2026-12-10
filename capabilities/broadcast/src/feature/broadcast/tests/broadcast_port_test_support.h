#pragma once

// The broadcast transports' tests on Amp's in-memory harnesses (mesh/testing): Amp's ports on the harness's runtimes
// (AmpBroadcastPort: no mesh, no reach — a peer's registered address), driven by hand, and the wire the transports must
// keep as released peers see it.

#include "feature/broadcast/BroadcastPortRpc.h"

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

/** Amp's ports on `runtime` (which outlives every port made). */
inline BroadcastPortFn AmpPorts(pp::amp::AmpRuntime& runtime) {
  return [&runtime](const std::string& protocol_id, const pp::amp::ChannelPolicy& policy) {
    return AmpBroadcastPort(runtime, protocol_id, policy);
  };
}

/** The ports a component asked for, in order: each protocol id and the policy its port is made with. */
struct RecordedPorts {
  std::vector<std::pair<std::string, pp::amp::ChannelPolicy>> made;

  /** Records, and makes none (`inner` empty) or `inner`'s. */
  BroadcastPortFn Recording(BroadcastPortFn inner = {}) {
    return [this, inner = std::move(inner)](const std::string& protocol_id, const pp::amp::ChannelPolicy& policy) {
      made.emplace_back(protocol_id, policy);
      return inner ? inner(protocol_id, policy) : nullptr;
    };
  }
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
