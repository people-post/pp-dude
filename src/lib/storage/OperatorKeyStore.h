#pragma once

#include "core/crypto/CryptoTypes.h"
#include "core/crypto/IDekConsumer.h"
#include "common/Error.h"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "common/PbrCompat.h"

namespace pbr {

/**
 * A relay operator key (pp-specs contracts/relay/OPERATOR_FILES.md § The operator key): one ML-DSA-65 key from a
 * 32-byte seed. Its secret parts are wiped when it goes.
 */
struct OperatorKey {
  /** The seed: the key's secret, the only part kept. */
  ByteVector seed;
  /** Raw ML-DSA-65 keys, derived from the seed. */
  ByteVector public_key;
  ByteVector secret_key;
  /** The typed public key (algorithm id, then the key): what an operator set lists. */
  ByteVector typed_public_key;

  OperatorKey() = default;
  OperatorKey(const OperatorKey&) = default;
  OperatorKey(OperatorKey&&) = default;
  OperatorKey& operator=(const OperatorKey&) = default;
  OperatorKey& operator=(OperatorKey&&) = default;
  ~OperatorKey();

  /** The key of `seed` (32 bytes). */
  static Roe<OperatorKey> FromSeed(const ByteVector& seed);
  /** A new key from 32 random bytes. */
  static Roe<OperatorKey> New();
  /**
   * The operator key the recovery seed derives for the node `peer_id` (own-node-screens ON009: one per node, the PeerId
   * the claim code carries). The same seed and node always give the same key. Until pp-cpp-core v7.4.0 it is core's
   * derivation without the PeerId, one key for every node (ON009: not merged before).
   */
  static Roe<OperatorKey> FromRecoverySeed(const ByteVector& recovery_seed, const std::string& peer_id);
};

/**
 * The relay operator keys of an account's nodes (own-node-screens ON009: one key per node, chosen by the node's PeerId
 * at claim; a relay id is its operator set's hash, so a key shared by two nodes would give them one relay id). An
 * account with a recovery seed derives each (ForNode): never written, backed up by the phrase. Only an account minted
 * without one (before M023) keeps a random key per node in `{profile}/operator_key.enc`, under the profile DEK
 * (FileCipher, AAD purpose "operator-key"). Plaintext, schema_version 1:
 *
 *   {"schema_version": 1, "account_id": "account:…",
 *    "keys": [{"peer_id": "…", "key": <OPERATOR_FILES.md's operator key JSON>}, …]}
 *
 * A node's key is made at its first claim, then reused by a claim of it again; it has no backup. It never leaves the
 * device: only its public key does, in the certificates it signs. A DEK consumer like ConfigSecretsStore. A newer app's
 * file (a newer `schema_version`, or any key `version` this build does not read) is refused and never written over; a
 * file of another account (a profile now holding another account) or one that does not open is written over by a new
 * list.
 */
class OperatorKeyStore : public IDekConsumer {
public:
  static constexpr int64_t kSchemaVersion = 1;
  /** The most nodes the sealed file keeps keys for: one more is refused ("operator_key_full"). */
  static constexpr size_t kMaxNodes = 64;

  explicit OperatorKeyStore(const ProfileSecretsEngine& engine);
  ~OperatorKeyStore() override;

  Roe<void> SetDek(ByteVector dek) override;
  void ClearDek() override;

  /**
   * The operator key of the node `peer_id` of `account_id`: derived from `recovery_seed` when the account has one
   * (nothing read or written; the vault may be locked; the seed is wiped after), else GetOrCreate's. Blocks (disk,
   * without a seed): a worker.
   */
  Roe<OperatorKey> ForNode(const std::string& account_id, const std::string& peer_id,
                           std::optional<ByteVector> recovery_seed);

  /**
   * The sealed operator key of the node `peer_id` of `account_id` (an account with no recovery seed), made and kept
   * (atomically, beside the account's other nodes' keys) the first time. Refused: the vault is locked
   * ("operator_key_locked"), a newer app's file ("operator_key_newer_app"), kMaxNodes kept already
   * ("operator_key_full"), a write that failed. Blocks (disk): a worker.
   */
  Roe<OperatorKey> GetOrCreate(const std::string& account_id, const std::string& peer_id);

  static std::string PathFor(const std::string& profile_data_dir);

  /** One node's key. */
  struct NodeKey {
    std::string peer_id;
    OperatorKey key;
  };
  /** What a sealed file holds. */
  struct Kept {
    std::string account_id;
    std::vector<NodeKey> keys;
  };
  /** Pure codec, for tests and GetOrCreate. */
  static Roe<ByteVector> Seal(const ByteVector& dek, const std::string& profile_id, const Kept& kept);
  /**
   * Refused with "operator_key_newer_app" for a newer app's file; any other error: it does not open or read (a key
   * entry that does not read, a node twice).
   */
  static Roe<Kept> Open(const ByteVector& dek, const std::string& profile_id, const ByteVector& blob);

private:
  const ProfileSecretsEngine& engine_;
  mutable std::mutex mutex_;
  ByteVector dek_;
};

} // namespace pbr
