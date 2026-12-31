#include "broadcast/hub/AmpPeerAnnounceTransport.h"

#include "broadcast/PeerAnnounceCodec.h"
#include "broadcast/PeerAnnounceKeyResolve.h"
#include "broadcast/PeerAnnouncePublisher.h"
#include "core/people/PeerSigningKeyStore.h"
#include "broadcast/hub/tests/broadcast_port_test_support.h"
#include "core/types/ProtocolIds.h"
#include "mesh/testing/mesh_test_harness.h"

#include "core/crypto/CryptoUtil.h"
#include "core/crypto/TypedBlob.h"
#include "core/crypto/MlDsa.h"
#include "crypto/PeerId.h"

#include "core/directory/DirectoryCodecs.h"

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>

#include "broadcast/types/Names.h"

namespace pp::broadcast {
namespace {

class AmpPeerAnnounceTransportTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto created = mesh::test::AmpMeshHarness::Create();
    ASSERT_TRUE(static_cast<bool>(created));
    harness_ = std::move(*created);

    // Opens go by PeerId (the mesh's ports do): each side knows the other's address under it.
    ASSERT_TRUE(static_cast<bool>(harness_->runtime_a->RegisterEndpoint(harness_->peer_id_b, harness_->ma_b)));
    ASSERT_TRUE(static_cast<bool>(harness_->runtime_b->RegisterEndpoint(harness_->peer_id_a, harness_->ma_a)));

    auto keys_a = MlDsa::GenerateKeyPair();
    auto keys_b = MlDsa::GenerateKeyPair();
    ASSERT_TRUE(keys_a);
    ASSERT_TRUE(keys_b);
    pk_a_ = keys_a->public_key;
    pk_b_ = keys_b->public_key;
    sk_a_ = keys_a->secret_key;

    auto resolve = [this](const std::string& peer_id) -> std::optional<std::vector<uint8_t>> {
      if (peer_id == "publisher-a") {
        return pk_a_;
      }
      if (peer_id == "publisher-b") {
        return pk_b_;
      }
      return std::nullopt;
    };

    // No worker: pushes are ingested inline on the io lane.
    a_svc_ = std::make_unique<AmpPeerAnnounceTransport>(
        broadcast_test::AmpPort(*harness_->runtime_a, kRpcPeerAnnounceProtocolId,
                                AmpPeerAnnounceTransport::PortPolicy()),
        BroadcastPeerReach::Everyone(), feed_a_, AmpPeerAnnounceTransport::WorkerPost{}, resolve);
    b_svc_ = std::make_unique<AmpPeerAnnounceTransport>(
        broadcast_test::AmpPort(*harness_->runtime_b, kRpcPeerAnnounceProtocolId,
                                AmpPeerAnnounceTransport::PortPolicy()),
        BroadcastPeerReach::Everyone(), feed_b_, AmpPeerAnnounceTransport::WorkerPost{}, resolve);
    a_svc_->Start();
    b_svc_->Start();
  }

  void TearDown() override {
    if (a_svc_) {
      a_svc_->Stop();
    }
    if (b_svc_) {
      b_svc_->Stop();
    }
    a_svc_.reset();
    b_svc_.reset();
    harness_.reset();
  }

  /** A pushes `tip` to B, the harness driven until B's ack (or a failure) is in. */
  Roe<PeerAnnounceTipAck> PushTipToB(const PeerAnnounceTip& tip) {
    auto ack = broadcast_test::DriveUntilAnswered<PeerAnnounceTipAck>(
        *harness_, [&](auto done) { a_svc_->PushTipAsync(harness_->peer_id_b, tip, done); });
    return ack ? std::move(*ack) : Roe<PeerAnnounceTipAck>(Error("no ack while the harness ran"));
  }

  std::unique_ptr<mesh::test::AmpMeshHarness> harness_;
  PeerAnnounceFeed feed_a_;
  PeerAnnounceFeed feed_b_;
  std::unique_ptr<AmpPeerAnnounceTransport> a_svc_;
  std::unique_ptr<AmpPeerAnnounceTransport> b_svc_;
  std::vector<uint8_t> pk_a_;
  std::vector<uint8_t> pk_b_;
  std::vector<uint8_t> sk_a_;
};

TEST_F(AmpPeerAnnounceTransportTest, PushTipRoundTripIngestsOnPeer) {
  auto topic = MakePeerAnnounceTopicId("publisher-a", "live");
  ASSERT_TRUE(topic);

  PeerAnnouncePublisher publisher("publisher-a", sk_a_);
  PeerAnnouncePublisher::Draft go_live;
  go_live.topic_id = *topic;
  go_live.program_id = "show-1";
  go_live.state = PeerAnnounceState::Live;
  go_live.join_handle = "session-1";
  go_live.body = "now live";
  auto tip = publisher.Publish(go_live, 1'000);
  ASSERT_TRUE(tip) << tip.error().message;

  auto ack = PushTipToB(*tip);
  ASSERT_TRUE(ack) << ack.error().message;
  EXPECT_TRUE(ack->ok) << ack->error;
  EXPECT_EQ(ack->seq, tip->seq);
  EXPECT_EQ(ack->epoch, tip->epoch);

  auto latest = feed_b_.Latest("publisher-a", *topic, "show-1");
  ASSERT_TRUE(latest);
  EXPECT_EQ(latest->body, "now live");
  EXPECT_EQ(latest->signature_b64, tip->signature_b64);
}

TEST_F(AmpPeerAnnounceTransportTest, PushTipFailsAckWhenPublisherKeyUnknown) {
  auto topic = MakePeerAnnounceTopicId("unknown-publisher", "live");
  ASSERT_TRUE(topic);

  PeerAnnouncePublisher publisher("unknown-publisher", sk_a_);
  PeerAnnouncePublisher::Draft go_live;
  go_live.topic_id = *topic;
  go_live.program_id = "show-1";
  go_live.state = PeerAnnounceState::Live;
  go_live.join_handle = "session-1";
  auto tip = publisher.Publish(go_live, 1'000);
  ASSERT_TRUE(tip) << tip.error().message;

  auto ack = PushTipToB(*tip);
  ASSERT_TRUE(ack) << ack.error().message;
  EXPECT_FALSE(ack->ok);
  EXPECT_EQ(ack->error, "unknown publisher key");
  EXPECT_FALSE(feed_b_.Latest("unknown-publisher", *topic, "show-1"));
}

TEST_F(AmpPeerAnnounceTransportTest, PushTipRoundTripWithStoreBackedResolver) {
  auto keys = MlDsa::GenerateKeyPair();
  ASSERT_TRUE(keys);
  auto peer_id = pp::crypto::PeerIdFromMlDsaPublicKey(keys->public_key);
  ASSERT_TRUE(peer_id);

  PeerSigningKeyStore store;
  PeerSigningKeyRecord record;
  record.signing_public_key_b64 =
      WriteTypedBlobB64(pp::crypto::BlobKind::kSignaturePublicKey, keys->public_key).value();
  record.source = "test";
  store.Put(ContactIdKindToString(core::ContactIdKind::PeerId), *peer_id, record);

  b_svc_->SetPublisherKeyResolver([&store](const std::string& tip_peer_id) -> std::optional<std::vector<uint8_t>> {
    return ResolvePeerAnnouncePublisherKey(
        tip_peer_id, "", {}, [&store](const std::string& kind, const std::string& value) -> std::optional<std::string> {
          auto stored = store.Get(kind, value);
          // The store holds the key typed; the announce resolver takes it raw (BroadcastParticipant does the same).
          if (!stored) {
            return std::nullopt;
          }
          const TypedRead key =
              ReadTypedBlobB64(pp::crypto::BlobKind::kSignaturePublicKey, stored->signing_public_key_b64, "key");
          return key.ok() ? std::optional<std::string>(Base64Encode(key.raw)) : std::nullopt;
        });
  });

  auto topic = MakePeerAnnounceTopicId(*peer_id, "live");
  ASSERT_TRUE(topic);
  PeerAnnouncePublisher publisher(*peer_id, keys->secret_key);
  PeerAnnouncePublisher::Draft go_live;
  go_live.topic_id = *topic;
  go_live.program_id = "show-2";
  go_live.state = PeerAnnounceState::Live;
  go_live.join_handle = "session-2";
  go_live.body = "store resolve";
  auto tip = publisher.Publish(go_live, 2'000);
  ASSERT_TRUE(tip) << tip.error().message;

  auto ack = PushTipToB(*tip);
  ASSERT_TRUE(ack) << ack.error().message;
  EXPECT_TRUE(ack->ok) << ack->error;

  auto latest = feed_b_.Latest(*peer_id, *topic, "show-2");
  ASSERT_TRUE(latest);
  EXPECT_EQ(latest->body, "store resolve");
}

// The wire as released peers see it: `/pp/rpc/peer-announce/1.0.0`, a push opened as control JSON read once, a served
// push bound to stay open for its ack.
TEST(AmpPeerAnnounceWireTest, ThePeerAnnounceRpcKeepsItsReleasedProtocolAndPolicies) {
  EXPECT_STREQ(kRpcPeerAnnounceProtocolId, "/pp/rpc/peer-announce/1.0.0");
  broadcast_test::ExpectReleasedRpcPolicy(AmpPeerAnnounceTransport::PortPolicy(), true, "a push's open");
  broadcast_test::ExpectReleasedRpcPolicy(AmpPeerAnnounceTransport::InboundPolicy(), false, "a served push");
}

TEST_F(AmpPeerAnnounceTransportTest, APushToAPeerWithNoAddressFailsAtOnce) {
  PeerAnnounceTip tip;
  tip.peer_id = "publisher-a";
  auto ack = broadcast_test::DriveUntilAnswered<PeerAnnounceTipAck>(
      *harness_, [&](auto done) { a_svc_->PushTipAsync("an-unknown-peer", tip, done); }, 1);
  ASSERT_TRUE(ack) << "answered before the mesh turned";
  EXPECT_FALSE(*ack);
}

} // namespace
} // namespace pp::broadcast
