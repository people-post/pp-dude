#include "present/settings/NodeClaim.h"

#include "present/settings/NodeRelays.h"
#include "i18n/LocalizationService.h"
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
#include "present/types/Names.h"

namespace pp::dude::present {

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
// The node relay add's code for a relay already in the list (core's RelayListProblem).
constexpr char kAlreadyListed[] = "relay_already_listed";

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

/**
 * After the node said `already_claimed` (to `claim`, or to `claim_request`: CLAIM.md answers both so once claimed),
 * whose it is (CLAIM.md § A lost answer): its link when its certificate is our operator set's for this node, naming
 * this account (an earlier claim of ours, its answer lost, maybe before a restart); kAlreadyClaimed when it is another
 * account's. No identity to read, or one that does not verify under our relay id: the node's answer, to try again.
 */
Roe<NodeRelayLink> ClaimedByUs(NodeClaimClient& client, const AnswerNoting& transport, const NodeClaimCode& code,
                               const RelayId& relay_id, const std::string& account_id, const int64_t now_ms) {
  const auto ours = client.ClaimedBy(code, relay_id, account_id, now_ms);
  if (!ours) {
    return Error(transport.Answered() ? kNodeInvalid : kUnreachable);
  }
  if (!ours->has_value()) {
    return Error(kAlreadyClaimed);
  }
  return **ours;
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

  // 1. The node's request card: its keys, signed by it, for the PeerId the Amp session proved. A node that answers with
  // a refusal may be claimed already (its `already_claimed`): step 2 then asks whose it is.
  const auto request = client.RequestCard(now_ms);
  if (!request && !transport->Answered()) {
    return Error(kUnreachable);
  }
  if (request) {
    const std::vector<std::string>& bindings = request->host.bindings;
    if (std::find(bindings.begin(), bindings.end(), "amp") == bindings.end()) {
      return Error(kNodeInvalid); // a node at home asks the Amp binding; an https one needs origins the app can't give
    }
  }

  // 2. The node's operator key (ON009: one per node, by the code's PeerId), its one-key set: the node's relay id is
  // that set's hash, so each node of the account has its own.
  auto key = ports_.operator_key(account->account_id, code->peer_id);
  if (!key) {
    return Error(key.error().message == kKeyNewerApp ? kKeyNewerApp : kKeyFailed);
  }
  const auto set = MakeOperatorSet(1, {key->typed_public_key});
  if (!set) {
    return Error(kKeyFailed);
  }
  const RelayId relay_id = set->Id();

  NodeRelayLink link;
  if (!request) {
    // No request card: claimed already, ours or another account's (an unclaimed node with no card to give has no
    // identity either: the node's answer, to try again).
    auto ours = ClaimedByUs(client, *transport, *code, relay_id, account->account_id, now_ms);
    if (!ours) {
      return ours.error();
    }
    return AddClaimed(*ours);
  }

  // 3. The certificate the operator key signs for the node, naming the account as owner.
  auto certificate_b64 = SignNodeCertificate(*set, *key, request->host, account->account_id, code->peer_id, now_ms);
  if (!certificate_b64) {
    return Error(certificate_b64.error().message == kNodeInvalid ? kNodeInvalid : kKeyFailed);
  }

  // 4. `claim`, with the code's one-time secret.
  const auto claimed = client.Claim(NodeClaim{.account_id = account->account_id,
                                              .public_key_b64 = account->public_key_b64,
                                              .secret = code->secret,
                                              .certificate_b64 = *certificate_b64},
                                    account->sign, now_ms);
  if (!claimed) {
    return Error(transport->Answered() ? kFailed : kUnreachable); // the claim again finds whether it took
  }
  switch (claimed->outcome) {
    case NodeClaimOutcome::kClaimed:
      link = claimed->link;
      break;
    case NodeClaimOutcome::kAlreadyClaimed: {
      auto ours = ClaimedByUs(client, *transport, *code, relay_id, account->account_id, now_ms);
      if (!ours) {
        return ours.error();
      }
      link = std::move(*ours);
      break;
    }
    case NodeClaimOutcome::kInvalidSecret:
      return Error(kInvalidSecret);
    case NodeClaimOutcome::kInvalidCertificate:
      return Error(kInvalidCertificate);
    case NodeClaimOutcome::kBusy:
      return Error(kBusy);
  }

  return AddClaimed(link);
}

Roe<std::string> NodeClaimFlow::AddClaimed(const NodeRelayLink& link) {
  // 5. Ours now: added as a pasted link is, with the person's word, which lists it in the card's owned_relays and
  // registers as its owner. This node in the list already (a claim code read again after it was added): the word goes
  // to it, and it is done. Another node listed under the same relay id is the add's refusal, said as it is.
  const auto text_link = EncodeRelayLink(link);
  if (!text_link) {
    return Error(kNodeInvalid);
  }
  if (auto added = ports_.add_node_relay(*text_link); !added) {
    if (added.error().message == kAlreadyListed && ports_.listed && ports_.listed(link)) {
      if (!ports_.confirm_owner) {
        return Error(kUnavailable);
      }
      if (auto confirmed = ports_.confirm_owner(link.relay_id); !confirmed) {
        return confirmed.error();
      }
      return *text_link;
    }
    return added.error(); // the claim code again finds the claim took, and adds it
  }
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

} // namespace pp::dude::present
