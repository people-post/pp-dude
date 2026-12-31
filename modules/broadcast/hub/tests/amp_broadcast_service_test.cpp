#include "broadcast/hub/AmpBroadcastTransport.h"
#include "broadcast/hub/AmpBroadcastRpcClient.h"

#include "broadcast/hub/tests/broadcast_port_test_support.h"
#include "broadcast/BroadcastJoinTicket.h"
#include "core/types/ProtocolIds.h"
#include "mesh/testing/mesh_test_harness.h"

#include "core/crypto/CryptoUtil.h"
#include "core/crypto/MlDsa.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "broadcast/types/Names.h"

namespace pp::broadcast {
namespace {

ByteVector TestKeyBytes(uint8_t seed) {
  ByteVector bytes(32);
  for (size_t i = 0; i < bytes.size(); ++i) {
    bytes[i] = static_cast<uint8_t>(seed + static_cast<uint8_t>(i));
  }
  return bytes;
}

class AmpBroadcastTransportTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto created = mesh::test::AmpMeshHarness::Create();
    ASSERT_TRUE(static_cast<bool>(created));
    harness_ = std::move(*created);

    // Opens go by PeerId (the mesh's ports do): each side knows the other's address under it.
    ASSERT_TRUE(static_cast<bool>(harness_->runtime_a->RegisterEndpoint(harness_->peer_id_b, harness_->ma_b)));
    ASSERT_TRUE(static_cast<bool>(harness_->runtime_b->RegisterEndpoint(harness_->peer_id_a, harness_->ma_a)));
    harness_->runtime_a->SetAcceptInbound(true);

    auto keys_a = MlDsa::GenerateKeyPair();
    auto keys_b = MlDsa::GenerateKeyPair();
    ASSERT_TRUE(keys_a);
    ASSERT_TRUE(keys_b);
    pk_a_ = keys_a->public_key;
    sk_a_ = keys_a->secret_key;
    pk_b_ = keys_b->public_key;

    // No worker: requests are answered inline on the io lane.
    a_svc_ = std::make_unique<AmpBroadcastTransport>(
        broadcast_test::AmpPort(*harness_->runtime_a, kRpcBroadcastProtocolId, AmpBroadcastTransport::PortPolicy()));
    b_svc_ = std::make_unique<AmpBroadcastTransport>(
        broadcast_test::AmpPort(*harness_->runtime_b, kRpcBroadcastProtocolId, AmpBroadcastTransport::PortPolicy()));
    // B asks (viewer / relay candidate); A serves (publisher / hop).
    b_client_ = std::make_unique<AmpBroadcastRpcClient>(
        broadcast_test::AmpPort(*harness_->runtime_b, kRpcBroadcastProtocolId, AmpBroadcastRpcClient::OpenPolicy()),
        BroadcastPeerReach::Everyone());

    auto resolve = [this](const std::string& peer_id) -> std::optional<ByteVector> {
      if (peer_id == "publisher-a") {
        return pk_a_;
      }
      if (peer_id == "publisher-b") {
        return pk_b_;
      }
      return std::nullopt;
    };
    a_svc_->SetPublisherKeyResolver(resolve);
    b_svc_->SetPublisherKeyResolver(resolve);
    a_svc_->SetPublisherSecretResolver([this]() -> std::optional<ByteVector> { return sk_a_; });
    a_svc_->SetNowMsResolver([]() { return int64_t{1'900'000'000'000}; });
    b_svc_->SetNowMsResolver([]() { return int64_t{1'900'000'000'000}; });

    AmpBroadcastTransport::LiveProgramKey live;
    live.publisher_peer_id = "publisher-a";
    live.media_key_bytes = TestKeyBytes(0x40);
    live.media_epoch = 1;
    live.media_key_id = "mk:test";
    live.hop_peer_id = "hop-1";
    live.expires_at_ms = 2'000'000'000'000;
    a_svc_->PutLiveProgramKey("show-1", "live:show-1", live);

    a_svc_->SetHopAttachResolver([](const std::string&, const std::string&) {
      AmpBroadcastTransport::HopAttachContext hop;
      hop.free_viewer_slots = 1;
      hop.self_peer_id = "hop-a";
      return hop;
    });
    a_svc_->SetHopSlotWinResolver([](const std::string&, const std::string&, const std::string&) {
      AmpBroadcastTransport::HopSlotWinContext hop;
      hop.free_child_slots = 0;
      hop.candidate_on_whitelist = true;
      hop.demotable_viewer_peer_ids = {"viewer-piped"};
      hop.max_demotions = 1;
      return hop;
    });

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
    b_client_.reset();
    a_svc_.reset();
    b_svc_.reset();
    harness_.reset();
  }

  /** B's request to A, the harness driven until it is answered. */
  Roe<BroadcastTicketResponse> RequestTicket(const BroadcastTicketRequest& req) {
    return Answer<BroadcastTicketResponse>([&](auto done) { b_client_->RequestTicketAsync(A(), req, done); });
  }
  Roe<BroadcastViewerAttachResult> RequestViewerAttach(const BroadcastViewerAttachRequest& req) {
    return Answer<BroadcastViewerAttachResult>([&](auto done) { b_client_->RequestViewerAttachAsync(A(), req, done); });
  }
  Roe<BroadcastRelaySlotWinResult> RequestRelaySlotWin(const BroadcastRelaySlotWinRequest& req) {
    return Answer<BroadcastRelaySlotWinResult>([&](auto done) { b_client_->RequestRelaySlotWinAsync(A(), req, done); });
  }
  template <typename T>
  Roe<T> Answer(const std::function<void(std::function<void(Roe<T>)>)>& start) {
    auto answer = broadcast_test::DriveUntilAnswered<T>(*harness_, start);
    return answer ? std::move(*answer) : Roe<T>(Error("no answer while the harness ran"));
  }
  const std::string& A() const { return harness_->peer_id_a; }

  std::unique_ptr<mesh::test::AmpMeshHarness> harness_;
  std::unique_ptr<AmpBroadcastTransport> a_svc_;
  std::unique_ptr<AmpBroadcastTransport> b_svc_;
  std::unique_ptr<AmpBroadcastRpcClient> b_client_;
  ByteVector pk_a_;
  ByteVector pk_b_;
  ByteVector sk_a_;
};

TEST_F(AmpBroadcastTransportTest, RequestTicketRoundTripMintsSignedTicket) {
  BroadcastTicketRequest req;
  req.program_id = "show-1";
  req.join_handle = "live:show-1";
  req.viewer_peer_id = "viewer-1";

  auto resp = RequestTicket(req);
  ASSERT_TRUE(resp) << resp.error().message;
  EXPECT_TRUE(resp->ok) << resp->error;
  ASSERT_TRUE(resp->ticket.has_value());
  EXPECT_EQ(resp->ticket->viewer_peer_id, "viewer-1");
  EXPECT_EQ(resp->ticket->program_id, "show-1");
  EXPECT_FALSE(resp->ticket->signature_b64.empty());

  auto verified = VerifyBroadcastJoinTicket(*resp->ticket, pk_a_, 1'900'000'000'000, "viewer-1");
  ASSERT_TRUE(verified) << verified.error().message;
}

// A peer outside the address-disclosure audience is asked over a link that is up, and never dialled: with nothing to
// make a link, the request never leaves although B holds A's address; with a reach, the link it makes comes first (a
// relay circuit in the product; here the harness's own link), then the request goes over it; once linked, no reach.
TEST_F(AmpBroadcastTransportTest, APeerOutsideTheAudienceIsAskedOnlyOverALinkThatIsUp) {
  BroadcastTicketRequest req;
  req.program_id = "show-1";
  req.join_handle = "live:show-1";
  req.viewer_peer_id = "viewer-1";
  const auto port = [this]() {
    return broadcast_test::AmpPort(*harness_->runtime_b, kRpcBroadcastProtocolId, AmpBroadcastRpcClient::OpenPolicy());
  };

  AmpBroadcastRpcClient link_only(port(), BroadcastPeerReach{});
  auto refused =
      Answer<BroadcastTicketResponse>([&](auto done) { link_only.RequestTicketAsync(A(), req, std::move(done)); });
  ASSERT_FALSE(refused) << "no link and no reach: the request does not leave";
  harness_->PumpBoth();
  EXPECT_FALSE(harness_->runtime_b->IsConnected(A())) << "nothing dialled the peer";

  int reaches = 0;
  BroadcastPeerReach outside;
  outside.allows_direct = [](const std::string& /*peer_id*/) { return false; };
  outside.reach_device = [this, &reaches](const std::string& peer_id, std::function<void(bool reached)> done) {
    ++reaches;
    EXPECT_EQ(peer_id, A());
    EXPECT_FALSE(harness_->runtime_b->IsConnected(peer_id)) << "the reach comes before any open";
    harness_->runtime_b->EnsureAssociation(
        peer_id, [done = std::move(done)](const pp::amp::LinkRoe& linked) { done(static_cast<bool>(linked)); });
  };
  AmpBroadcastRpcClient relayed(port(), outside);
  auto ticket =
      Answer<BroadcastTicketResponse>([&](auto done) { relayed.RequestTicketAsync(A(), req, std::move(done)); });
  ASSERT_TRUE(ticket) << ticket.error().message;
  EXPECT_TRUE(ticket->ok) << ticket->error;
  EXPECT_EQ(reaches, 1);

  auto again =
      Answer<BroadcastTicketResponse>([&](auto done) { relayed.RequestTicketAsync(A(), req, std::move(done)); });
  ASSERT_TRUE(again) << again.error().message;
  EXPECT_TRUE(again->ok) << again->error;
  EXPECT_EQ(reaches, 1) << "a peer linked now is asked over the link";

  BroadcastPeerReach unreached = outside;
  unreached.reach_device = [](const std::string& /*peer_id*/, std::function<void(bool reached)> done) { done(false); };
  AmpBroadcastRpcClient failed(port(), unreached);
  auto nobody = Answer<BroadcastTicketResponse>(
      [&](auto done) { failed.RequestTicketAsync(harness_->peer_id_a + "-elsewhere", req, std::move(done)); });
  EXPECT_FALSE(nobody) << "a reach that fails sends nothing";
}

// A media-relay hop is no person's device: asked for admission or a slot, it is reached as a service, whoever the
// audience holds (attaching to it for the media reaches it so too); a publisher outside it is not dialled.
TEST_F(AmpBroadcastTransportTest, AHopIsAskedAsAServiceWhateverTheAudience) {
  AmpBroadcastRpcClient nobody_inside(
      broadcast_test::AmpPort(*harness_->runtime_b, kRpcBroadcastProtocolId, AmpBroadcastRpcClient::OpenPolicy()),
      BroadcastPeerReach{});
  BroadcastViewerAttachRequest admission;
  admission.program_id = "show-1";
  admission.join_handle = "live:show-1";
  admission.viewer_peer_id = "viewer-1";
  admission.ticket_json = "{}";
  auto asked = Answer<BroadcastViewerAttachResult>(
      [&](auto done) { nobody_inside.RequestViewerAttachAsync(A(), admission, std::move(done)); });
  ASSERT_TRUE(asked) << asked.error().message;
  EXPECT_TRUE(harness_->runtime_b->IsConnected(A())) << "the hop was dialled";
  EXPECT_NE(asked->action, BroadcastLadderViewerAction::Admit) << "no valid ticket: answered, not admitted";
}

TEST_F(AmpBroadcastTransportTest, RequestViewerAttachAdmitsWithValidTicket) {
  BroadcastTicketRequest treq;
  treq.program_id = "show-1";
  treq.join_handle = "live:show-1";
  treq.viewer_peer_id = "viewer-1";
  auto tresp = RequestTicket(treq);
  ASSERT_TRUE(tresp) << tresp.error().message;
  ASSERT_TRUE(tresp->ok) << tresp->error;
  ASSERT_TRUE(tresp->ticket.has_value());

  auto ticket_json = EncodeBroadcastJoinTicketJson(*tresp->ticket);
  ASSERT_TRUE(ticket_json) << ticket_json.error().message;

  BroadcastViewerAttachRequest areq;
  areq.program_id = "show-1";
  areq.join_handle = "live:show-1";
  areq.viewer_peer_id = "viewer-1";
  areq.ticket_json = *ticket_json;
  auto aresp = RequestViewerAttach(areq);
  ASSERT_TRUE(aresp) << aresp.error().message;
  EXPECT_EQ(aresp->action, BroadcastLadderViewerAction::Admit);
  EXPECT_EQ(aresp->admitted_hop_peer_id, "hop-a");
}

TEST_F(AmpBroadcastTransportTest, RequestRelaySlotWinDemotesViewerWhenFull) {
  BroadcastRelaySlotWinRequest req;
  req.program_id = "show-1";
  req.join_handle = "live:show-1";
  req.relay_peer_id = "relay-new";
  auto resp = RequestRelaySlotWin(req);
  ASSERT_TRUE(resp) << resp.error().message;
  EXPECT_EQ(resp->action, BroadcastLadderSlotWinAction::DemoteViewersAndAdmitRelay);
  ASSERT_FALSE(resp->demote_viewer_peer_ids.empty());
  EXPECT_EQ(resp->demote_viewer_peer_ids.front(), "viewer-piped");
  EXPECT_EQ(resp->demotion_redirect_target, "relay-new");
}

// The wire as released peers see it: `/pp/rpc/broadcast/1.0.0`, a request opened as control JSON read once, a served
// request bound to stay open for its reply.
TEST(AmpBroadcastWireTest, TheBroadcastRpcKeepsItsReleasedProtocolAndPolicies) {
  EXPECT_STREQ(kRpcBroadcastProtocolId, "/pp/rpc/broadcast/1.0.0");
  broadcast_test::ExpectReleasedRpcPolicy(AmpBroadcastRpcClient::OpenPolicy(), true, "the client's open");
  broadcast_test::ExpectReleasedRpcPolicy(AmpBroadcastTransport::PortPolicy(), true, "the server's port");
  broadcast_test::ExpectReleasedRpcPolicy(AmpBroadcastTransport::InboundPolicy(), false, "a served request");
}

TEST_F(AmpBroadcastTransportTest, ARequestOpensAsClassControlAndTheServerTakesIt) {
  // A released peer opens class Control: the server's port takes it (a port refuses a class it has no policy for).
  auto probe =
      broadcast_test::AmpPort(*harness_->runtime_b, kRpcBroadcastProtocolId, AmpBroadcastRpcClient::OpenPolicy());
  ASSERT_NE(probe, nullptr);
  auto opened = broadcast_test::DriveUntilAnswered<pp::amp::PortChannel>(*harness_, [&](auto done) {
    probe->Open(A(), pp::peer_rpc::PeerReach::Full, std::chrono::milliseconds(4000), {},
                [done](mesh::MeshPortOpenRoe r) {
                  if (r) {
                    done(std::move(r.value().channel));
                  } else {
                    done(Error(r.error().message));
                  }
                });
  });
  ASSERT_TRUE(opened && *opened) << (opened ? opened->error().message : "no answer");
  EXPECT_EQ((*opened)->cls, pp::amp::ChannelClass::Control) << "opened as class Control, as released peers do";
  (*opened)->session->Close();
}

} // namespace
} // namespace pp::broadcast
