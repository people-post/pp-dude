#pragma once

#include "lib/storage/OperatorKeyStore.h"
#include "core/net/NodeClaimCode.h"
#include "core/net/RelayAudience.h"
#include "core/net/RelayTransport.h"
#include "common/Error.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include "common/PbrCompat.h"

namespace pbr {

/** The account that claims a node: the owner its certificate names, and the key that signs `claim`. */
struct NodeClaimAccount {
  /** `account:…`. */
  std::string account_id;
  /** The account's typed ML-DSA public key, standard base64 (its hash is `account_id`). */
  std::string public_key_b64;
  /** Signs with the account key (the relay signer's signature, standard base64). */
  RelayAuthSigner sign;
};

/** What the claim needs of the app. Each port blocks at most on disk or the network: the claim runs on a worker. */
struct NodeClaimPorts {
  /** This device is the account's main device: only it changes the relay list, so only it claims. */
  std::function<bool()> main_device;
  /** The account claiming (an error: none yet, or messaging is not up). */
  std::function<Roe<NodeClaimAccount>()> account;
  /** The account's operator key, made and kept the first time (OperatorKeyStore::GetOrCreate). */
  std::function<Roe<OperatorKey>(const std::string& account_id)> operator_key;
  /**
   * Relay calls over Amp to the node `code` names (its PeerId, at its address hints and relays); null while there is
   * none (the mesh is not up). Unset: this build has no way to reach an unclaimed node (the claim is not offered).
   */
  std::function<std::shared_ptr<IRelayTransport>(const NodeClaimCode& code)> transport;
  /** Adds the claimed node by its link, as a pasted link is added (AddNodeRelay): ours now, so as its owner. */
  std::function<Roe<void>(const std::string& link)> add_node_relay;
  /** Unix ms (empty: the system clock). */
  std::function<int64_t()> now_ms;
};

/**
 * The owner's claim of a new node (pp-specs CLAIM.md; pp-node home-node HN005; own-node-screens ON007): the claim code
 * read from My relays' Add field, the node's request card (`claim_request`), the account's operator key (made the first
 * time), a certificate the operator key signs for the node naming the account as owner (version 2, the Amp binding),
 * `claim` with the code's secret; then the link the node answers with is added as a node relay of ours (AddNodeRelay
 * puts it in the card's `owned_relays` and registers as its owner).
 *
 * A claim whose answer was lost is sent again with the same certificate, so that when the node then says
 * `already_claimed` its identity shows the claim took (CLAIM.md § A lost answer; NodeClaimClient::ClaimTook compares the
 * certificate's bytes). The certificate is kept, in memory, until the node is added.
 *
 * Refusals are errors with a code (`node_claim_*`, or the add's), worded by NodeClaimFailureText. Blocking: a worker;
 * one claim at a time.
 */
class NodeClaimFlow {
public:
  explicit NodeClaimFlow(NodeClaimPorts ports);

  /** Claims the node whose claim code is in `text` and adds it; the link added. */
  Roe<std::string> Claim(const std::string& text);

private:
  /** A certificate sent to a node whose claim was not answered for sure (or whose add did not finish). */
  struct Sent {
    std::string account_id;
    ByteVector transport_key;
    ByteVector signing_key;
    std::string certificate_b64;
  };

  int64_t NowMs() const;

  NodeClaimPorts ports_;
  std::mutex mutex_;
  /** By the node's PeerId. */
  std::map<std::string, Sent> sent_;
};

/**
 * What a refused claim says: each refusal CLAIM.md names, an unreadable code, an unreachable node, a node whose answer
 * does not check out, the operator key not kept, a linked device; anything else as the node relay add words it
 * (NodeRelayFailureText). Never a raw code.
 */
std::string NodeClaimFailureText(const Error& error);

} // namespace pbr
