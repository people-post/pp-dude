#include "feature/settings/NodeClaim.h"

#include "feature/settings/NodeRelays.h"
#include "foundation/i18n/LocalizationService.h"
#include "core/crypto/CryptoUtil.h"
#include "core/net/NodeClaimClient.h"
#include "core/net/RelayLink.h"
#include "core/net/certificate/RelayCertificate.h"
#include "core/net/certificate/RelayOwnership.h"

#include <sodium.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <utility>
#include <vector>

namespace pbr {

namespace {

constexpr char kCodeUnreadable[] = "node_claim_code_unreadable";
constexpr char kNotMainDevice[] = "relay_list_not_main_device";
constexpr char kUnavailable[] = "node_claim_unavailable";
constexpr char kNotConnected[] = "node_claim_not_connected";
constexpr char kUnreachable[] = "node_claim_unreachable";
constexpr char kNodeInvalid[] = "node_claim_node_invalid";
constexpr char kAlreadyClaimed[] = "node_claim_already_claimed";
constexpr char kInvalidSecret[] = "node_claim_invalid_secret";
constexpr char kInvalidCertificate[] = "node_claim_invalid_certificate";
constexpr char kBusy[] = "node_claim_busy";
constexpr char kKeyFailed[] = "node_claim_key_failed";
constexpr char kKeyNewerApp[] = "operator_key_newer_app";
constexpr char kFailed[] = "node_claim_failed";

/** The node's transport, noting whether its last call was answered (no answer: unreachable, not refused). */
class AnswerNoting : public IRelayTransport {
public:
  explicit AnswerNoting(std::shared_ptr<IRelayTransport> inner) : inner_(std::move(inner)) {}
  Roe<RelayAnswer> Call(const std::string_view op, const Object& body) override {
    auto answer = inner_->Call(op, body);
    answered_ = static_cast<bool>(answer);
    return answer;
  }
  bool Answered() const { return answered_; }

private:
  std::shared_ptr<IRelayTransport> inner_;
  bool answered_ = false;
};

/**
 * The certificate the operator key signs for the node `host` describes (pp-specs CLAIM.md § `claim`, step 3): version 2
 * with the Amp binding and no origin, sequence 1, certifying the node's own transport and signing keys, its `owner`
 * entry naming `account_id`. Read back as the node and its clients will read it before it goes: a request card whose
 * keys do not give `peer_id` is the node's error, not ours.
 */
Roe<std::string> SignNodeCertificate(const OperatorSet& set, const OperatorKey& key, const CardRelayHost& host,
                                     const std::string& account_id, const std::string& peer_id, const int64_t now_ms) {
  auto owner = WithRelayOwner({}, account_id);
  if (!owner) {
    return owner.error();
  }
  const RelayCertificateBody body{.version = kRelayCertificateVersion2,
                                  .founding = set,
                                  .changes = {},
                                  .sequence = 1,
                                  .issued_at = now_ms,
                                  .expires_at = 0,
                                  .origins = {},
                                  .transport_key = host.transport_key,
                                  .signing_key = host.signing_key,
                                  .bindings = kRelayBindingAmp,
                                  .ext = std::move(*owner)};
  std::vector<OperatorSigner> signers{{.signer_index = 0, .secret_key = key.secret_key}};
  auto blob = SignRelayCertificate(body, signers);
  sodium_memzero(signers.front().secret_key.data(), signers.front().secret_key.size());
  if (!blob) {
    return blob.error();
  }
  std::string certificate_b64 = Base64Encode(*blob);
  const RelayCertificateCheck check =
      ReceiveRelayCertificateB64(certificate_b64, set.Id(), now_ms, kRelayCertificateVersion2);
  if (!check.accepted() || check.certificate->audience_peer_id != peer_id ||
      RelayCertificateOwner(*check.certificate).value_or("") != account_id) {
    return Error(kNodeInvalid);
  }
  return certificate_b64;
}

} // namespace

NodeClaimFlow::NodeClaimFlow(NodeClaimPorts ports) : ports_(std::move(ports)) {}

int64_t NodeClaimFlow::NowMs() const {
  if (ports_.now_ms) {
    return ports_.now_ms();
  }
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
      .count();
}

Roe<std::string> NodeClaimFlow::Claim(const std::string& text) {
  std::lock_guard lock(mutex_);
  const auto code = FindNodeClaimCode(text);
  if (!code) {
    return Error(kCodeUnreadable);
  }
  // Only the main device changes the relay list (the card's owned_relays): checked before the node hears anything.
  if (!ports_.main_device || !ports_.main_device()) {
    return Error(kNotMainDevice);
  }
  if (!ports_.transport || !ports_.operator_key || !ports_.add_node_relay) {
    return Error(kUnavailable);
  }
  const auto account = ports_.account ? ports_.account() : Roe<NodeClaimAccount>(Error(kNotConnected));
  if (!account || account->account_id.empty() || !account->sign) {
    return Error(kNotConnected);
  }
  std::shared_ptr<IRelayTransport> reached = ports_.transport(*code);
  if (!reached) {
    return Error(kNotConnected);
  }
  const auto transport = std::make_shared<AnswerNoting>(std::move(reached));
  NodeClaimClient client(transport, code->peer_id);
  const int64_t now_ms = NowMs();

  // 1. The node's request card: its keys, signed by it, for the PeerId the Amp session proved.
  const auto request = client.RequestCard(now_ms);
  if (!request) {
    return Error(transport->Answered() ? kNodeInvalid : kUnreachable);
  }
  const std::vector<std::string>& bindings = request->host.bindings;
  if (std::find(bindings.begin(), bindings.end(), "amp") == bindings.end()) {
    return Error(kNodeInvalid); // a node at home asks the Amp binding; an https one needs origins the app cannot give
  }

  // 2. The account's operator key (the first claim makes it), its one-key set: the node's relay id is that set's hash.
  auto key = ports_.operator_key(account->account_id);
  if (!key) {
    return Error(key.error().message == kKeyNewerApp ? kKeyNewerApp : kKeyFailed);
  }
  const auto set = MakeOperatorSet(1, {key->typed_public_key});
  if (!set) {
    return Error(kKeyFailed);
  }
  const RelayId relay_id = set->Id();

  // 3. The certificate: the one sent before when that claim was not answered for sure, else a new one.
  std::string certificate_b64;
  if (const auto sent = sent_.find(code->peer_id); sent != sent_.end() &&
                                                   sent->second.account_id == account->account_id &&
                                                   sent->second.transport_key == request->host.transport_key &&
                                                   sent->second.signing_key == request->host.signing_key) {
    certificate_b64 = sent->second.certificate_b64;
  } else {
    auto signed_certificate =
        SignNodeCertificate(*set, *key, request->host, account->account_id, code->peer_id, now_ms);
    if (!signed_certificate) {
      return Error(signed_certificate.error().message == kNodeInvalid ? kNodeInvalid : kKeyFailed);
    }
    certificate_b64 = std::move(*signed_certificate);
  }
  sent_[code->peer_id] = Sent{.account_id = account->account_id,
                              .transport_key = request->host.transport_key,
                              .signing_key = request->host.signing_key,
                              .certificate_b64 = certificate_b64};

  // 4. `claim`, with the code's one-time secret.
  const auto claimed = client.Claim(NodeClaim{.account_id = account->account_id,
                                              .public_key_b64 = account->public_key_b64,
                                              .secret = code->secret,
                                              .certificate_b64 = certificate_b64},
                                    account->sign, now_ms);
  if (!claimed) {
    return Error(transport->Answered() ? kFailed : kUnreachable); // the certificate stays: a lost answer
  }
  NodeRelayLink link;
  switch (claimed->outcome) {
    case NodeClaimOutcome::kClaimed:
      link = claimed->link;
      break;
    case NodeClaimOutcome::kAlreadyClaimed: {
      // Ours when the node holds the certificate we sent (an earlier answer lost), else another account's.
      const auto took = client.ClaimTook(*code, relay_id, certificate_b64);
      if (!took) {
        return Error(transport->Answered() ? kAlreadyClaimed : kUnreachable);
      }
      if (!took->has_value()) {
        sent_.erase(code->peer_id);
        return Error(kAlreadyClaimed);
      }
      link = **took;
      break;
    }
    case NodeClaimOutcome::kInvalidSecret:
      return Error(kInvalidSecret);
    case NodeClaimOutcome::kInvalidCertificate:
      return Error(kInvalidCertificate);
    case NodeClaimOutcome::kBusy:
      return Error(kBusy);
  }

  // 5. Ours now: added as a pasted link is, which lists it in the card's owned_relays and registers as its owner.
  const auto text_link = EncodeRelayLink(link);
  if (!text_link) {
    return Error(kNodeInvalid);
  }
  if (auto added = ports_.add_node_relay(*text_link); !added) {
    return added.error(); // the certificate stays: the claim code again finds the claim took, and adds it
  }
  sent_.erase(code->peer_id);
  return *text_link;
}

std::string NodeClaimFailureText(const Error& error) {
  static const std::map<std::string, std::string> kKeys = {
      {kCodeUnreadable, "settings.node_relays.claim.error.code_unreadable"},
      {kUnavailable, "settings.node_relays.claim.error.unavailable"},
      {kNotConnected, "settings.node_relays.error.not_ready"},
      {kUnreachable, "settings.node_relays.claim.error.unreachable"},
      {kNodeInvalid, "settings.node_relays.claim.error.node_invalid"},
      {kAlreadyClaimed, "settings.node_relays.claim.error.already_claimed"},
      {kInvalidSecret, "settings.node_relays.claim.error.invalid_secret"},
      {kInvalidCertificate, "settings.node_relays.claim.error.invalid_certificate"},
      {kBusy, "settings.node_relays.claim.error.busy"},
      {kKeyFailed, "settings.node_relays.claim.error.key"},
      {kKeyNewerApp, "settings.node_relays.claim.error.key_newer_app"},
      {kFailed, "settings.node_relays.error.other"},
  };
  if (const auto key = kKeys.find(error.message); key != kKeys.end()) {
    return Tr(key->second);
  }
  return NodeRelayFailureText(error);
}

} // namespace pbr
