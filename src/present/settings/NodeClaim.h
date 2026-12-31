#pragma once

#include "storage/OperatorKeyStore.h"
#include "core/net/NodeClaimCode.h"
#include "core/net/RelayLink.h"
#include "core/net/RelayAudience.h"
#include "core/net/RelayTransport.h"
#include "common/Error.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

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
  /**
   * The operator key of the account's node `peer_id` (own-node-screens ON009: one per node, by the PeerId the claim
   * code carries): derived from the account's recovery seed, or for an account with none made and kept at the node's
   * first claim (OperatorKeyStore::ForNode).
   */
  std::function<Roe<OperatorKey>(const std::string& account_id, const std::string& peer_id)> operator_key;
  /**
   * Relay calls over Amp to the node `code` names (its PeerId, at its address hints and relays); null while there is
   * none (the mesh is not up). Unset: this build has no way to reach an unclaimed node (the claim is not offered).
   */
  std::function<std::shared_ptr<IRelayTransport>(const NodeClaimCode& code)> transport;
  /**
   * Adds the claimed node by its link, as a pasted link is added (AddNodeRelay), with the person's word that it is
   * theirs (the claim runs only after it): ours now, so as its owner.
   */
  std::function<Roe<void>(const std::string& link)> add_node_relay;
  /**
   * This very node (the link's relay id and PeerId) is in our node relay list already: a claim code read again once
   * the node was added is done. Unset: never.
   */
  std::function<bool(const NodeRelayLink& link)> listed;
  /** The person's word for our node `relay_id` kept already (a claim code read again): it is theirs. */
  std::function<Roe<void>(const RelayId& relay_id)> confirm_owner;
  /** Unix ms (empty: the system clock). */
  std::function<int64_t()> now_ms;
};

/**
 * The owner's claim of a new node (pp-specs CLAIM.md; pp-node home-node HN005; own-node-screens ON007): the claim code
 * read from My relays' Add field, the node's request card (`claim_request`), the node's own operator key (ON009;
 * made at its first claim), a certificate the operator key signs for the node naming the account as owner (version 2,
 * the Amp binding), `claim` with the code's secret; then the link the node answers with is added as a node relay of
 * ours with the person's word (AddNodeRelay puts it in the card's `owned_relays` and registers as its owner).
 *
 * A claim whose answer was lost is simply made again: the node says `already_claimed` (to `claim_request` already, as
 * CLAIM.md has a claimed node answer both), and its identity shows whether the claim took, by the owner its certificate
 * names (CLAIM.md § A lost answer; NodeClaimClient::ClaimedBy). Nothing is kept between claims, so a claim lost before a
 * restart is found the same way; the node already in the list is done.
 *
 * Refusals are errors with a code (`node_claim_*`, or the add's), worded by NodeClaimFailureText. Blocking: a worker;
 * one claim at a time.
 */
class NodeClaimFlow {
public:
  explicit NodeClaimFlow(NodeClaimPorts ports);

  /**
   * Claims the node whose claim code is in `text` and adds it; the link added. Called only after the person said the
   * node is theirs (pp-specs CLAIM.md: asked before `claim`); the add carries that word.
   */
  Roe<std::string> Claim(const std::string& text);

private:
  int64_t NowMs() const;
  /** The claimed node added by its link (step 5); the link added. */
  Roe<std::string> AddClaimed(const NodeRelayLink& link);

  NodeClaimPorts ports_;
  std::mutex mutex_;
};

/**
 * What a refused claim says: each refusal CLAIM.md names, an unreadable code, an unreachable node, a node whose answer
 * does not check out, the operator key not kept, a linked device; anything else as the node relay add words it
 * (NodeRelayFailureText). Never a raw code.
 */
std::string NodeClaimFailureText(const Error& error);

} // namespace pp::dude::present
