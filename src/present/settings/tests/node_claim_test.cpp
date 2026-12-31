// The owner's claim of a new node (own-node-screens on5, ON007; pp-specs CLAIM.md), against a node played in memory:
// the claim code read, the request card, the node's operator key made once (ON009: one per node), the certificate
// signed for the node naming the account as owner, `claim` with the code's secret, then the node added by the link it
// answers with; each refusal in words; a linked device claims nothing; a lost answer is found again, after a restart
// too; one account claims two nodes.
#include "present/settings/NodeClaim.h"

#include "i18n/LocalizationService.h"
#include "core/crypto/CryptoConstants.h"
#include "core/crypto/CryptoUtil.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/crypto/TypedBlob.h"
#include "core/net/RelayLink.h"
#include "core/net/certificate/RelayCertificate.h"
#include "core/net/certificate/RelayOwnership.h"
#include "core/people/card/Card.h"
#include "common/ValueJson.h"
#include "crypto/PeerId.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

using pp::core::CardRelayHost;

constexpr int64_t kNowMs = 1796342400000;
const std::string kSecret = "q3Vb0xM2cYp8N4dKe7TgWA";

void LoadLocales() {
#ifdef PP_BROWSER_ASSETS_DIR
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
#endif
  LocalizationService::Instance().SetPreferredLanguage("en");
}

struct Key {
  MlDsaKeyPair pair;
  ByteVector typed;

  static Key Of(const uint8_t seed) {
    Key key;
    key.pair = MlDsa::GenerateKeyPairFromSeed(ByteVector(pp::crypto::kMlDsa65SeedBytes, seed)).value();
    key.typed = TypedSigningPublicKey(key.pair.public_key).value();
    return key;
  }
  std::string PeerId() const { return pp::crypto::PeerIdFromMlDsaPublicKey(pair.public_key).value(); }
};

/**
 * A new node, in memory: its request card, `claim` as CLAIM.md's node checks it (the certificate read as its clients
 * will, naming the claiming account), and `relay_identity` once claimed.
 */
class FakeNode : public IRelayTransport {
public:
  enum class Answer { kClaim, kInvalidSecret, kInvalidCertificate, kBusy, kLoseTheAnswer, kRefuseRequest, kNone };

  FakeNode(const uint8_t seed, std::vector<std::string> bindings = {"amp"})
      : transport_(Key::Of(seed)), signing_(Key::Of(static_cast<uint8_t>(seed + 1))), bindings_(std::move(bindings)) {}

  std::string PeerId() const { return transport_.PeerId(); }
  std::string Addr() const { return "/ip4/192.168.1.20/udp/18517/adp/2/p2p/" + PeerId(); }
  /** The claim code it shows. */
  std::string Code() const {
    return EncodeNodeClaimCode(NodeClaimCode{.peer_id = PeerId(), .secret = kSecret, .addrs = {Addr()}, .relays = {}})
        .value();
  }

  Roe<RelayAnswer> Call(const std::string_view op, const Object& body) override {
    ops.emplace_back(op);
    if (answer == Answer::kNone) {
      return Error("amp: no link to the node");
    }
    if (op == relay_op::kClaimRequest) {
      if (!installed.empty() && request_refused_once_claimed) {
        return RelayAnswer{.status = 409, .body = R"({"error":"x","code":"already_claimed"})"}; // CLAIM.md: both
      }
      if (answer == Answer::kRefuseRequest) {
        return RelayAnswer{.status = 500, .body = R"({"error":"x","code":"internal"})"};
      }
      return RelayAnswer{.status = 200, .body = R"({"card_b64":")" + RequestCardB64() + R"("})"};
    }
    if (op == relay_op::kRelayIdentity) {
      if (installed.empty()) {
        return RelayAnswer{.status = 404, .body = R"({"code":"not_found"})"};
      }
      return RelayAnswer{.status = 200,
                         .body = R"({"schema_version":2,"relay_id":")" + installed_relay_id +
                                 R"(","certificate_b64":")" + installed + R"("})"};
    }
    if (op != relay_op::kClaim) {
      return RelayAnswer{.status = 404, .body = R"({"code":"unknown_op"})"};
    }
    claims.push_back(body);
    if (!installed.empty()) {
      return RelayAnswer{.status = 409, .body = R"({"error":"x","code":"already_claimed"})"};
    }
    switch (answer) {
      case Answer::kInvalidSecret:
        return RelayAnswer{.status = 403, .body = R"({"error":"x","code":"invalid_claim_secret"})"};
      case Answer::kInvalidCertificate:
        return RelayAnswer{.status = 400, .body = R"({"error":"x","code":"invalid_claim_certificate"})"};
      case Answer::kBusy:
        return RelayAnswer{.status = 503, .body = R"({"error":"x","code":"busy","retry_after_s":30})"};
      default:
        break;
    }
    // The node's checks (CLAIM.md steps 2–4): the secret, the certificate for this node, the owner.
    const std::string certificate_b64 = body.getString("certificate_b64").value_or("");
    const auto check = ReceiveRelayCertificateB64(certificate_b64, RelayId{}, kNowMs, kRelayCertificateVersion2);
    if (body.getString("secret").value_or("") != kSecret) {
      return RelayAnswer{.status = 403, .body = R"({"error":"x","code":"invalid_claim_secret"})"};
    }
    if (!check.accepted() || check.certificate->audience_peer_id != PeerId() ||
        RelayCertificateOwner(*check.certificate) != body.getString("account_id")) {
      return RelayAnswer{.status = 400, .body = R"({"error":"x","code":"invalid_claim_certificate"})"};
    }
    installed = certificate_b64;
    installed_relay_id = check.certificate->relay_id.ToString();
    if (answer == Answer::kLoseTheAnswer) {
      answer = Answer::kClaim;
      return Error("amp: the answer timed out");
    }
    const std::string link = EncodeRelayLink(NodeRelayLink{.peer_id = PeerId(),
                                                           .relay_id = check.certificate->relay_id,
                                                           .addrs = {Addr()},
                                                           .relays = relays_in_link})
                                 .value();
    return RelayAnswer{.status = 200,
                       .body = R"({"relay_id":")" + installed_relay_id + R"(","link":")" + link + R"("})"};
  }

  Answer answer = Answer::kClaim;
  /** Once claimed, `claim_request` says already_claimed too (CLAIM.md); false: a node that still gives its card. */
  bool request_refused_once_claimed = true;
  std::vector<std::string> ops;
  std::vector<Object> claims;
  std::string installed;
  std::string installed_relay_id;
  /** The relays the node's link names (LINK.md `relays`). */
  std::vector<std::string> relays_in_link;

private:
  std::string RequestCardB64() const {
    const CardRelayHost host{.peer_id = PeerId(),
                             .transport_key = transport_.typed,
                             .signing_key = signing_.typed,
                             .bindings = bindings_,
                             .issued_at = kNowMs};
    const auto secret = signing_.pair.secret_key;
    const CardRelayHost signed_host = SignCardRelayHost("home node", host, [&](const ByteVector& bytes) {
                                        return MlDsa::Sign(secret, bytes);
                                      }).value();
    const std::string file = CardFileJson(pp::core::Card{.name = "home node", .entries = {signed_host}}).value();
    return Base64Encode(ByteVector(file.begin(), file.end()));
  }

  Key transport_;
  Key signing_;
  std::vector<std::string> bindings_;
};

const Key& Account() {
  static const Key key = Key::Of(0x63);
  return key;
}

std::string AccountId() {
  return AccountIdFromMlDsaPublicKey(Account().pair.public_key).value();
}

NodeClaimAccount TheAccount() {
  return NodeClaimAccount{.account_id = AccountId(),
                          .public_key_b64 = Base64Encode(Account().typed),
                          .sign = [](const std::vector<uint8_t>& bytes) -> Roe<std::string> {
                            auto signature =
                                MlDsa::Sign(Account().pair.secret_key, ByteVector(bytes.begin(), bytes.end()));
                            if (!signature) {
                              return signature.error();
                            }
                            return Base64Encode(*signature);
                          }};
}

/** The app around the flow: which device, the node reached, the operator keys made (one per node), the links added. */
struct App {
  bool main_device = true;
  std::shared_ptr<FakeNode> node;
  int keys_made = 0;
  int key_asks = 0;
  std::map<std::string, OperatorKey> keys;
  std::vector<std::string> added;
  std::optional<Error> add_refuses;
  /** The relays the person's word went to as listed already (ConfirmOwner). */
  std::vector<RelayId> confirmed;

  /** The node `link` names is in `added` (its relay id and PeerId). */
  bool Listed(const NodeRelayLink& link) const {
    return std::any_of(added.begin(), added.end(), [&link](const std::string& text) {
      const auto listed = FindRelayLink(text);
      return listed && listed->relay_id == link.relay_id && listed->peer_id == link.peer_id;
    });
  }

  NodeClaimPorts Ports() {
    return NodeClaimPorts{.main_device = [this]() { return main_device; },
                          .account = []() -> Roe<NodeClaimAccount> { return TheAccount(); },
                          .operator_key = [this](const std::string&, const std::string& peer_id) -> Roe<OperatorKey> {
                            ++key_asks;
                            if (!keys.contains(peer_id)) {
                              keys.emplace(peer_id, OperatorKey::New().value());
                              ++keys_made;
                            }
                            return keys.at(peer_id);
                          },
                          .transport = [this](const NodeClaimCode& code) -> std::shared_ptr<IRelayTransport> {
                            return node && code.peer_id == node->PeerId() ? node : nullptr;
                          },
                          .add_node_relay = [this](const std::string& link) -> Roe<void> {
                            if (add_refuses) {
                              const Error refused = *add_refuses;
                              add_refuses.reset();
                              return refused;
                            }
                            if (const auto adding = FindRelayLink(link); adding && Listed(*adding)) {
                              return Error("relay_already_listed");
                            }
                            added.push_back(link);
                            return {};
                          },
                          .listed = [this](const NodeRelayLink& link) { return Listed(link); },
                          .confirm_owner = [this](const RelayId& relay_id) -> Roe<void> {
                            confirmed.push_back(relay_id);
                            return {};
                          },
                          .now_ms = []() { return kNowMs; }};
  }
};

/** The certificate a claim carried, read as the node's clients read it. */
RelayCertificate CertificateOf(const Object& claim) {
  const auto check = ReceiveRelayCertificateB64(claim.getString("certificate_b64").value_or(""), RelayId{}, kNowMs,
                                                kRelayCertificateVersion2);
  EXPECT_TRUE(check.accepted()) << check.detail;
  return *check.certificate;
}

TEST(NodeClaimTest, TheClaimCertifiesTheNodeForTheAccountAndAddsItByTheLinkItAnswers) {
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  app.node->relays_in_link = {Key::Of(0x70).PeerId(), Key::Of(0x71).PeerId()};
  NodeClaimFlow flow(app.Ports());

  const auto claimed = flow.Claim("My node shows: " + app.node->Code());
  ASSERT_TRUE(static_cast<bool>(claimed)) << claimed.error().message;
  EXPECT_EQ(app.node->ops,
            (std::vector<std::string>{std::string(relay_op::kClaimRequest), std::string(relay_op::kClaim)}));

  // What the node got: the code's secret, the account, and a certificate signed by the operator key alone.
  ASSERT_EQ(app.node->claims.size(), 1u);
  const Object& claim = app.node->claims[0];
  EXPECT_EQ(claim.getString("secret"), kSecret);
  EXPECT_EQ(claim.getString("account_id"), AccountId());
  EXPECT_EQ(claim.getString("audience"), app.node->PeerId());
  const RelayCertificate certificate = CertificateOf(claim);
  EXPECT_EQ(certificate.body.version, kRelayCertificateVersion2);
  EXPECT_EQ(certificate.body.Bindings(), kRelayBindingAmp);
  EXPECT_TRUE(certificate.body.origins.empty());
  EXPECT_EQ(certificate.body.sequence, 1u);
  EXPECT_EQ(certificate.audience_peer_id, app.node->PeerId());
  EXPECT_EQ(RelayCertificateOwner(certificate), AccountId());
  ASSERT_EQ(app.keys_made, 1);
  const OperatorKey& key = app.keys.at(app.node->PeerId());
  EXPECT_EQ(certificate.set_in_force.keys, (std::vector<ByteVector>{key.typed_public_key}));
  EXPECT_EQ(certificate.relay_id, MakeOperatorSet(1, {key.typed_public_key}).value().Id());

  // Then the node is added by the link it answered: its relay id, its relays (LINK.md), as the add returns.
  ASSERT_EQ(app.added.size(), 1u);
  EXPECT_EQ(*claimed, app.added[0]);
  const auto link = FindRelayLink(app.added[0]);
  ASSERT_TRUE(static_cast<bool>(link)) << link.error().message;
  EXPECT_EQ(link->peer_id, app.node->PeerId());
  EXPECT_EQ(link->relay_id, certificate.relay_id);
  EXPECT_EQ(link->relays, app.node->relays_in_link);
}

// ON009: each node is certified by its own operator key, asked by the PeerId its claim code carries, so each has its
// own relay id.
TEST(NodeClaimTest, EachNodeOfTheAccountHasItsOwnOperatorKey) {
  App app;
  NodeClaimFlow flow(app.Ports());
  app.node = std::make_shared<FakeNode>(0x41);
  const std::string first_peer = app.node->PeerId();
  ASSERT_TRUE(static_cast<bool>(flow.Claim(app.node->Code())));
  const RelayId first = CertificateOf(app.node->claims[0]).relay_id;
  app.node = std::make_shared<FakeNode>(0x51);
  ASSERT_TRUE(static_cast<bool>(flow.Claim(app.node->Code())));
  const RelayId second = CertificateOf(app.node->claims[0]).relay_id;
  EXPECT_NE(second, first) << "another operator set";
  EXPECT_EQ(first, MakeOperatorSet(1, {app.keys.at(first_peer).typed_public_key}).value().Id());
  EXPECT_EQ(second, MakeOperatorSet(1, {app.keys.at(app.node->PeerId()).typed_public_key}).value().Id());
  EXPECT_EQ(app.keys_made, 2);
  EXPECT_EQ(app.key_asks, 2);
  EXPECT_EQ(app.added.size(), 2u);
}

TEST(NodeClaimTest, ALinkedDeviceClaimsNothing) {
  LoadLocales();
  App app;
  app.main_device = false;
  app.node = std::make_shared<FakeNode>(0x61);
  NodeClaimFlow flow(app.Ports());
  const auto claimed = flow.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(claimed));
  EXPECT_EQ(NodeClaimFailureText(claimed.error()), "Only your main device can change your relays.");
  EXPECT_TRUE(app.node->ops.empty()) << "the node hears nothing";
  EXPECT_EQ(app.key_asks, 0) << "no operator key is made";
  EXPECT_TRUE(app.added.empty());
}

// Each refusal CLAIM.md names, and each way the claim cannot start, in words: never a code.
TEST(NodeClaimTest, EachRefusalIsInWords) {
  LoadLocales();
  struct Case {
    FakeNode::Answer answer;
    std::string words;
  };
  for (const Case& c :
       std::vector<Case>{{FakeNode::Answer::kInvalidSecret,
                          "That claim code is old or wrong. Read the code your node shows now and try again."},
                         {FakeNode::Answer::kInvalidCertificate,
                          "Your node refused what this app sent. That's a problem in the app: please report it."},
                         {FakeNode::Answer::kBusy, "Your node is busy. Try again in a minute."},
                         {FakeNode::Answer::kNone,
                          "Your node didn't answer. Check that it's on and that this device is on the same "
                          "network, then try again."}}) {
    App app;
    app.node = std::make_shared<FakeNode>(0x61);
    app.node->answer = c.answer;
    NodeClaimFlow flow(app.Ports());
    const auto claimed = flow.Claim(app.node->Code());
    ASSERT_FALSE(static_cast<bool>(claimed));
    EXPECT_EQ(NodeClaimFailureText(claimed.error()), c.words) << claimed.error().message;
    EXPECT_TRUE(app.added.empty());
  }

  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  NodeClaimFlow flow(app.Ports());
  const auto words = [&](const std::string& text) {
    const auto claimed = flow.Claim(text);
    EXPECT_FALSE(static_cast<bool>(claimed));
    return claimed ? std::string() : NodeClaimFailureText(claimed.error());
  };
  EXPECT_EQ(words("pp-node-claim-v1:not-json"),
            "That isn't a whole claim code. Paste all of it, starting with pp-node-claim-v1:, or scan it again.");
  EXPECT_EQ(words(FakeNode(0x31).Code()), "Not connected yet. Try again in a moment.") << "no way to the node now";

  NodeClaimPorts no_transport = app.Ports();
  no_transport.transport = nullptr;
  NodeClaimFlow unavailable(std::move(no_transport));
  const auto refused = unavailable.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(refused));
  EXPECT_EQ(NodeClaimFailureText(refused.error()), "This version of the app can't set up a new node yet.");

  // A node asking an https binding cannot be certified by the app (it has no origin to give).
  App https;
  https.node = std::make_shared<FakeNode>(0x61, std::vector<std::string>{"https"});
  NodeClaimFlow flow_https(https.Ports());
  const auto https_claimed = flow_https.Claim(https.node->Code());
  ASSERT_FALSE(static_cast<bool>(https_claimed));
  EXPECT_EQ(NodeClaimFailureText(https_claimed.error()),
            "Your node's answer didn't check out. Make sure the code is the one your node shows, then try again.");
  EXPECT_TRUE(https.node->claims.empty());

  for (const char* code : {"node_claim_unavailable", "node_claim_key_failed", "operator_key_newer_app",
                           "node_claim_already_claimed", "node_claim_failed", "node_claim_not_connected"}) {
    const std::string text = NodeClaimFailureText(Error(code));
    EXPECT_EQ(text.find('_'), std::string::npos) << code << " → " << text;
  }
}

// CLAIM.md § A lost answer: the claim is made again; the node says already_claimed and its identity's certificate is
// our operator set's for this node, naming this account, so the claim took: the link is the code's with the relay id,
// and the node is added.
TEST(NodeClaimTest, ALostAnswerIsFoundAgainAndTheNodeAdded) {
  LoadLocales();
  for (const bool request_refused : {true, false}) {
    SCOPED_TRACE(request_refused ? "claim_request says already_claimed" : "claim says already_claimed");
    App app;
    app.node = std::make_shared<FakeNode>(0x61);
    app.node->answer = FakeNode::Answer::kLoseTheAnswer;
    app.node->request_refused_once_claimed = request_refused;
    NodeClaimFlow flow(app.Ports());
    const auto lost = flow.Claim(app.node->Code());
    ASSERT_FALSE(static_cast<bool>(lost));
    EXPECT_EQ(NodeClaimFailureText(lost.error()),
              "Your node didn't answer. Check that it's on and that this device is "
              "on the same network, then try again.");
    EXPECT_FALSE(app.node->installed.empty()) << "the node took it";

    const auto again = flow.Claim(app.node->Code());
    ASSERT_TRUE(static_cast<bool>(again)) << again.error().message;
    EXPECT_EQ(app.node->claims.size(), request_refused ? 1u : 2u) << "no second claim to a node that says it's claimed";
    EXPECT_EQ(app.node->ops.back(), std::string(relay_op::kRelayIdentity));
    ASSERT_EQ(app.added.size(), 1u);
    const auto link = FindRelayLink(app.added[0]);
    ASSERT_TRUE(static_cast<bool>(link));
    EXPECT_EQ(link->relay_id.ToString(), app.node->installed_relay_id);
    EXPECT_EQ(link->addrs, std::vector<std::string>{app.node->Addr()}) << "the code's addresses";
  }
}

// The claim code read again once the node is ours and listed (the claim done, the page not yet updated, or a node kept
// before the person was asked): done again, not an error, the list unchanged, and the person's word goes to the node
// listed (the add leaves a listed relay as it is).
TEST(NodeClaimTest, AClaimCodeReadAgainAfterTheNodeWasAddedIsDone) {
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  NodeClaimFlow flow(app.Ports());
  const auto first = flow.Claim(app.node->Code());
  ASSERT_TRUE(static_cast<bool>(first)) << first.error().message;
  const auto again = flow.Claim(app.node->Code());
  ASSERT_TRUE(static_cast<bool>(again)) << again.error().message;
  EXPECT_EQ(FindRelayLink(*again)->relay_id, FindRelayLink(*first)->relay_id);
  EXPECT_EQ(app.added.size(), 1u);
  EXPECT_EQ(app.node->claims.size(), 1u);
  EXPECT_EQ(app.confirmed, std::vector<RelayId>{FindRelayLink(*first)->relay_id}) << "the yes is kept";
}

// The add refusing a second node as listed already (a list that keys node relays by relay id alone, and one operator
// key for two nodes, as before ON009, gives them one relay id): not mistaken for this node being listed, the refusal
// stands.
TEST(NodeClaimTest, AnotherNodeListedUnderTheSameRelayIdIsNotTakenForThisOne) {
  App app;
  NodeClaimPorts ports = app.Ports();
  const OperatorKey shared = OperatorKey::New().value();
  ports.operator_key = [&shared](const std::string&, const std::string&) -> Roe<OperatorKey> { return shared; };
  ports.add_node_relay = [&app](const std::string& link) -> Roe<void> {
    const auto adding = FindRelayLink(link);
    for (const std::string& listed : app.added) {
      if (adding && FindRelayLink(listed)->relay_id == adding->relay_id) {
        return Error("relay_already_listed");
      }
    }
    app.added.push_back(link);
    return {};
  };
  NodeClaimFlow flow(std::move(ports));
  app.node = std::make_shared<FakeNode>(0x41);
  ASSERT_TRUE(static_cast<bool>(flow.Claim(app.node->Code())));
  app.node = std::make_shared<FakeNode>(0x51);
  const auto second = flow.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(second));
  EXPECT_EQ(second.error().message, "relay_already_listed");
  EXPECT_EQ(app.added.size(), 1u);
  EXPECT_TRUE(app.confirmed.empty()) << "the word goes to no other node";
}

// An unclaimed node that refuses its request card (no identity either): its answer did not check out, to try again.
TEST(NodeClaimTest, ANodeThatRefusesItsRequestCardIsNotClaimed) {
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  app.node->answer = FakeNode::Answer::kRefuseRequest;
  NodeClaimFlow flow(app.Ports());
  const auto claimed = flow.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(claimed));
  EXPECT_EQ(claimed.error().message, "node_claim_node_invalid");
  EXPECT_TRUE(app.node->claims.empty());
  EXPECT_TRUE(app.added.empty());
}

// The answer lost, then the app restarted: a new flow, nothing remembered, a new certificate (other bytes) in the
// claim. The node's certificate still names this account under its operator set, so the claim is ours.
TEST(NodeClaimTest, ALostAnswerIsFoundAfterARestart) {
  LoadLocales();
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  app.node->answer = FakeNode::Answer::kLoseTheAnswer;
  app.node->request_refused_once_claimed = false; // the claim goes again, with a new certificate
  {
    NodeClaimFlow before(app.Ports());
    ASSERT_FALSE(static_cast<bool>(before.Claim(app.node->Code())));
  }
  ASSERT_FALSE(app.node->installed.empty()) << "the node took it";

  NodeClaimPorts ports = app.Ports();
  ports.now_ms = []() { return kNowMs + 3600000; };
  NodeClaimFlow after(std::move(ports));
  const auto again = after.Claim(app.node->Code());
  ASSERT_TRUE(static_cast<bool>(again)) << again.error().message;
  ASSERT_EQ(app.node->claims.size(), 2u);
  EXPECT_NE(app.node->claims[0].getString("certificate_b64"), app.node->claims[1].getString("certificate_b64"))
      << "a new certificate: the one sent before is gone";
  ASSERT_EQ(app.added.size(), 1u);
  const auto link = FindRelayLink(app.added[0]);
  ASSERT_TRUE(static_cast<bool>(link));
  EXPECT_EQ(link->peer_id, app.node->PeerId());
  EXPECT_EQ(link->relay_id.ToString(), app.node->installed_relay_id);
}

// A node whose certificate is our operator set's but names another account is not ours.
TEST(NodeClaimTest, ANodeOurKeyCertifiedForAnotherAccountIsNotOurs) {
  LoadLocales();
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  app.node->answer = FakeNode::Answer::kLoseTheAnswer;
  NodeClaimFlow flow(app.Ports());
  ASSERT_FALSE(static_cast<bool>(flow.Claim(app.node->Code())));
  ASSERT_FALSE(app.node->installed.empty());

  // The same operator key, another account claiming (the owner the certificate names is not it).
  const Key other = Key::Of(0x64);
  NodeClaimPorts ports = app.Ports();
  ports.account = [&other]() -> Roe<NodeClaimAccount> {
    NodeClaimAccount account = TheAccount();
    account.account_id = AccountIdFromMlDsaPublicKey(other.pair.public_key).value();
    return account;
  };
  NodeClaimFlow another(std::move(ports));
  const auto claimed = another.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(claimed));
  EXPECT_EQ(claimed.error().message, "node_claim_already_claimed");
  EXPECT_TRUE(app.added.empty());
}

// An add refused after the claim took: the claim code again finds the claim took and adds the node.
TEST(NodeClaimTest, AnAddRefusedAfterTheClaimIsDoneAgainFromTheCode) {
  LoadLocales();
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  app.add_refuses = Error("relay_list_full");
  NodeClaimFlow flow(app.Ports());
  const auto refused = flow.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(refused));
  EXPECT_EQ(NodeClaimFailureText(refused.error()), Tr("settings.relays.error.full")) << "the add's own words";
  EXPECT_TRUE(static_cast<bool>(flow.Claim(app.node->Code())));
  EXPECT_EQ(app.added.size(), 1u);
}

TEST(NodeClaimTest, ANodeAnotherAccountClaimedSaysSo) {
  LoadLocales();
  App app;
  app.node = std::make_shared<FakeNode>(0x61);
  app.node->installed = Base64Encode(ByteVector{9, 9});
  app.node->installed_relay_id = "relay:HtO2CqJvy6ZVqV-o3AqlfaXw--XK-dFS4ZqQdgzM-ak";
  NodeClaimFlow flow(app.Ports());
  const auto claimed = flow.Claim(app.node->Code());
  ASSERT_FALSE(static_cast<bool>(claimed));
  EXPECT_EQ(NodeClaimFailureText(claimed.error()),
            "This node already has an owner. If it's yours, add it with its link (pp-relay-v1:…); to set it up again, "
            "reset the node.");
  EXPECT_TRUE(app.added.empty());
}

/** A profile's own OperatorKeyStore, unlocked, in a directory of its own (removed after). */
class ProfileStore {
public:
  explicit ProfileStore(const std::string& name)
      : dir_(std::filesystem::temp_directory_path() /
             ("pp_node_claim_" + name + "_" + std::to_string(reinterpret_cast<uintptr_t>(this)))) {
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    EXPECT_TRUE(static_cast<bool>(engine_.Initialize(dir_.string())));
    store = std::make_unique<OperatorKeyStore>(engine_);
    EXPECT_TRUE(static_cast<bool>(store->SetDek(ByteVector(kDataEncryptionKeySize, 3))));
  }
  ~ProfileStore() {
    store.reset();
    engine_.Shutdown();
    std::filesystem::remove_all(dir_);
  }
  std::string Path() const { return OperatorKeyStore::PathFor(dir_.string()); }
  std::string File() const {
    std::ifstream in(Path(), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  std::unique_ptr<OperatorKeyStore> store;

private:
  std::filesystem::path dir_;
  ProfileSecretsEngine engine_;
};

// With the profile's own store, an account with no recovery seed: the node's key is made at its first claim, sealed
// in operator_key.enc, and a claim of it again signs with the same key (the same relay id).
TEST(NodeClaimTest, TheOperatorKeyIsMadeOnceAndKeptSealed) {
  ProfileStore profile("once");
  OperatorKeyStore& store = *profile.store;
  App app;
  NodeClaimPorts ports = app.Ports();
  ports.operator_key = [&store](const std::string& account_id, const std::string& peer_id) {
    return store.ForNode(account_id, peer_id, std::nullopt);
  };
  NodeClaimFlow flow(std::move(ports));
  app.node = std::make_shared<FakeNode>(0x41);
  app.node->request_refused_once_claimed = false;
  ASSERT_TRUE(static_cast<bool>(flow.Claim(app.node->Code())));
  const RelayCertificate first = CertificateOf(app.node->claims[0]);
  ASSERT_TRUE(std::filesystem::exists(profile.Path()));
  const std::string file = profile.File();
  EXPECT_EQ(file.find("seed_b64"), std::string::npos) << "sealed";
  EXPECT_EQ(file.find(Base64Encode(first.set_in_force.keys.at(0))), std::string::npos) << "sealed whole";

  // The node reset and claimed again: the same key, the same relay id.
  app.node->installed.clear();
  app.added.clear();
  ASSERT_TRUE(static_cast<bool>(flow.Claim(app.node->Code())));
  ASSERT_EQ(app.node->claims.size(), 2u);
  EXPECT_EQ(CertificateOf(app.node->claims[1]).relay_id, first.relay_id);
}

// ON009, end to end with the profile's own store: one account claims two nodes; each gets its own key, so its own
// relay id, and both are added (a list of one node relay per relay id refused the second under one key).
TEST(NodeClaimTest, OneAccountClaimsTwoNodes) {
  ProfileStore profile("two");
  OperatorKeyStore& store = *profile.store;
  App app;
  NodeClaimPorts ports = app.Ports();
  ports.operator_key = [&store](const std::string& account_id, const std::string& peer_id) {
    return store.ForNode(account_id, peer_id, std::nullopt);
  };
  ports.add_node_relay = [&app](const std::string& link) -> Roe<void> { // one node relay per relay id
    const auto adding = FindRelayLink(link);
    for (const std::string& listed : app.added) {
      if (!adding || FindRelayLink(listed)->relay_id == adding->relay_id) {
        return Error("relay_already_listed");
      }
    }
    app.added.push_back(link);
    return {};
  };
  NodeClaimFlow flow(std::move(ports));
  const auto first_node = std::make_shared<FakeNode>(0x41);
  const auto second_node = std::make_shared<FakeNode>(0x51);
  app.node = first_node;
  const auto first = flow.Claim(first_node->Code());
  ASSERT_TRUE(static_cast<bool>(first)) << first.error().message;
  app.node = second_node;
  const auto second = flow.Claim(second_node->Code());
  ASSERT_TRUE(static_cast<bool>(second)) << second.error().message;

  const RelayId first_id = CertificateOf(first_node->claims.at(0)).relay_id;
  const RelayId second_id = CertificateOf(second_node->claims.at(0)).relay_id;
  EXPECT_NE(first_id, second_id);
  ASSERT_EQ(app.added.size(), 2u);
  EXPECT_EQ(FindRelayLink(app.added[0])->relay_id, first_id);
  EXPECT_EQ(FindRelayLink(app.added[0])->peer_id, first_node->PeerId());
  EXPECT_EQ(FindRelayLink(app.added[1])->relay_id, second_id);
  EXPECT_EQ(FindRelayLink(app.added[1])->peer_id, second_node->PeerId());

  // Each node's key is kept: the first node's claim found again (its answer lost, say) under its own relay id.
  EXPECT_EQ(store.ForNode(AccountId(), first_node->PeerId(), std::nullopt).value().typed_public_key,
            CertificateOf(first_node->claims.at(0)).set_in_force.keys.at(0));
  EXPECT_EQ(store.ForNode(AccountId(), second_node->PeerId(), std::nullopt).value().typed_public_key,
            CertificateOf(second_node->claims.at(0)).set_in_force.keys.at(0));
}

} // namespace
} // namespace pp::dude::present
