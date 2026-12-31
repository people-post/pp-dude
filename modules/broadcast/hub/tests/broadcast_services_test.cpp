// The live-broadcast services a node runs on the mesh: publish a tip, push it, the follower holds it.
#include "broadcast/hub/BroadcastServices.h"

#include "broadcast/hub/tests/broadcast_port_test_support.h"
#include "broadcast/PeerAnnounceCodec.h"
#include "core/crypto/MlDsa.h"
#include "mesh/testing/mesh_test_harness.h"

#include <gtest/gtest.h>
#include "broadcast/types/Names.h"

namespace pp::broadcast {
namespace {

class BroadcastServicesTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto created = mesh::test::AmpMeshHarness::Create();
    ASSERT_TRUE(static_cast<bool>(created));
    harness_ = std::move(*created);
    // Opens go by PeerId (the mesh's ports do): each side knows the other's address under it.
    ASSERT_TRUE(static_cast<bool>(harness_->runtime_a->RegisterEndpoint(harness_->peer_id_b, harness_->ma_b)));
    ASSERT_TRUE(static_cast<bool>(harness_->runtime_b->RegisterEndpoint(harness_->peer_id_a, harness_->ma_a)));
    auto keys = MlDsa::GenerateKeyPair();
    ASSERT_TRUE(keys);
    keys_ = *keys;
    ports_a_ = pp::peer_rpc::AmpPeerPorts(*harness_->runtime_a);
    ports_b_ = pp::peer_rpc::AmpPeerPorts(*harness_->runtime_b);
  }

  void TearDown() override {
    a_.reset();
    b_.reset();
    ports_a_.reset();
    ports_b_.reset();
    harness_.reset();
  }

  std::unique_ptr<BroadcastServices> Make(bool a_side, bool can_publish) {
    BroadcastServicesDeps deps;
    deps.ports = a_side ? ports_a_.get() : ports_b_.get();
    deps.reach = BroadcastPeerReach::Everyone();
    deps.publisher_key = [this](const std::string& peer_id) -> std::optional<std::vector<uint8_t>> {
      return peer_id == "publisher-a" ? std::optional<std::vector<uint8_t>>(keys_.public_key) : std::nullopt;
    };
    if (can_publish) {
      deps.local_peer_id = "publisher-a";
      deps.device_secret = [this]() -> std::optional<std::vector<uint8_t>> { return keys_.secret_key; };
    }
    return std::make_unique<BroadcastServices>(std::move(deps));
  }

  static PeerAnnouncePublisher::Draft GoLive(const std::string& topic) {
    PeerAnnouncePublisher::Draft draft;
    draft.topic_id = topic;
    draft.program_id = "show-1";
    draft.state = PeerAnnounceState::Live;
    draft.join_handle = "session-1";
    draft.body = "now live";
    return draft;
  }

  /** Publish on `from` and push to `to_peer_id`, the harness driven until the ack (or a failure) is in. */
  Roe<PeerAnnounceTipAck> PublishAndPush(BroadcastServices& from, const std::string& to_peer_id,
                                         const PeerAnnouncePublisher::Draft& draft) {
    auto ack = broadcast_test::DriveUntilAnswered<PeerAnnounceTipAck>(
        *harness_, [&](auto done) { from.PublishAndPushAsync(to_peer_id, draft, 1'000, done); });
    return ack ? std::move(*ack) : Roe<PeerAnnounceTipAck>(Error("no ack while the harness ran"));
  }

  std::unique_ptr<mesh::test::AmpMeshHarness> harness_;
  // Amp's ports on the harness's runtimes (comms' AmpPeerPorts): each side's node.
  std::unique_ptr<pp::peer_rpc::PeerPorts> ports_a_;
  std::unique_ptr<pp::peer_rpc::PeerPorts> ports_b_;
  MlDsaKeyPair keys_;
  std::unique_ptr<BroadcastServices> a_;
  std::unique_ptr<BroadcastServices> b_;
};

TEST_F(BroadcastServicesTest, APushedTipReachesTheFollowersFeedAndNotifications) {
  a_ = Make(true, true);
  b_ = Make(false, false);
  auto topic = MakePeerAnnounceTopicId("publisher-a", "live");
  ASSERT_TRUE(topic);

  auto ack = PublishAndPush(*a_, harness_->peer_id_b, GoLive(*topic));
  ASSERT_TRUE(ack) << ack.error().message;
  EXPECT_TRUE(ack->ok) << ack->error;

  auto mine = a_->LatestTip("publisher-a", *topic, "show-1");
  ASSERT_TRUE(mine) << "the publisher's own feed holds it";
  auto theirs = b_->LatestTip("publisher-a", *topic, "show-1");
  ASSERT_TRUE(theirs);
  EXPECT_EQ(theirs->signature_b64, mine->signature_b64);
  EXPECT_EQ(b_->Notifications().Size(), 1u) << "a live program is news for the follower";
}

TEST_F(BroadcastServicesTest, WithoutADeviceIdentityItCannotPublish) {
  b_ = Make(false, false);
  auto topic = MakePeerAnnounceTopicId("publisher-a", "live");
  ASSERT_TRUE(topic);
  EXPECT_FALSE(b_->PublishTip(GoLive(*topic)));
  EXPECT_FALSE(PublishAndPush(*b_, harness_->peer_id_a, GoLive(*topic)));
}

// The services' ports, as released peers see them: the peer-announce and broadcast RPC protocols, each made with the
// released open policy (what a push or a ticket request opens with; a peer's channel is served on it).
TEST_F(BroadcastServicesTest, TheServicesServeTheReleasedProtocolsWithTheReleasedPolicy) {
  broadcast_test::RecordedPorts ports(ports_a_.get());
  BroadcastServicesDeps deps;
  deps.ports = &ports;
  a_ = std::make_unique<BroadcastServices>(std::move(deps));
  ASSERT_EQ(ports.made.size(), 2u);
  EXPECT_EQ(ports.made[0].first, "/pp/rpc/peer-announce/1.0.0");
  broadcast_test::ExpectReleasedRpcPolicy(ports.made[0].second, true, "peer-announce");
  EXPECT_EQ(ports.made[1].first, "/pp/rpc/broadcast/1.0.0");
  broadcast_test::ExpectReleasedRpcPolicy(ports.made[1].second, true, "broadcast");

  // A rewire's new ports: the same protocols and policies again.
  a_->Attach(ports);
  ASSERT_EQ(ports.made.size(), 4u);
  EXPECT_EQ(ports.made[2].first, "/pp/rpc/peer-announce/1.0.0");
  EXPECT_EQ(ports.made[3].first, "/pp/rpc/broadcast/1.0.0");
}

TEST_F(BroadcastServicesTest, AfterARewireThePushIsServedOnTheNewPorts) {
  a_ = Make(true, true);
  b_ = Make(false, false);
  // B's services move onto new ports (a rewire detaches a mesh's old ones): A's push still lands.
  auto rewired = pp::peer_rpc::AmpPeerPorts(*harness_->runtime_b);
  b_->Attach(*rewired);
  auto topic = MakePeerAnnounceTopicId("publisher-a", "live");
  ASSERT_TRUE(topic);
  auto ack = PublishAndPush(*a_, harness_->peer_id_b, GoLive(*topic));
  ASSERT_TRUE(ack) << ack.error().message;
  EXPECT_TRUE(ack->ok) << ack->error;
  EXPECT_TRUE(b_->LatestTip("publisher-a", *topic, "show-1"));
}

} // namespace
} // namespace pp::broadcast
