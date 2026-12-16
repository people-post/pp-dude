#pragma once

#include "core/crypto/CryptoTypes.h"
#include "core/crypto/IDekConsumer.h"
#include "common/Error.h"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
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
   * The account's operator key its recovery seed derives (own-node-screens ON008): pp-cpp-core's
   * RecoveryKeys::relay_operator_seed, its key (FromSeed). The same seed always gives the same key.
   */
  static Roe<OperatorKey> FromRecoverySeed(const ByteVector& recovery_seed);
};

/**
 * The account's relay operator key (own-node-screens ON008; one operator key may certify all of an account's nodes,
 * pp-specs CLAIM.md). An account with a recovery seed derives it (ForAccount): never written, backed up by the phrase.
 * Only an account minted without one (before M023) keeps a random key in `{profile}/operator_key.enc`, under the
 * profile DEK (FileCipher, AAD purpose "operator-key"). Plaintext, schema_version 1:
 *
 *   {"schema_version": 1, "account_id": "account:…", "key": <OPERATOR_FILES.md's operator key JSON>}
 *
 * Made at the account's first claim of a node, then reused by each later claim; it has no backup. It never leaves the
 * device: only its public key does, in the certificates it signs. A DEK consumer like ConfigSecretsStore. A newer app's file (a newer `schema_version`, or a key `version` this
 * build does not read) is refused and never written over; a file of another account (a profile now holding another
 * account) or one that does not open is written over by a new key.
 */
class OperatorKeyStore : public IDekConsumer {
public:
  static constexpr int64_t kSchemaVersion = 1;

  explicit OperatorKeyStore(const ProfileSecretsEngine& engine);
  ~OperatorKeyStore() override;

  Roe<void> SetDek(ByteVector dek) override;
  void ClearDek() override;

  /**
   * The operator key of `account_id`: derived from `recovery_seed` when the account has one (nothing read or written;
   * the vault may be locked; the seed is wiped after), else GetOrCreate's. Blocks (disk, without a seed): a worker.
   */
  Roe<OperatorKey> ForAccount(const std::string& account_id, std::optional<ByteVector> recovery_seed);

  /**
   * The sealed operator key of `account_id` (an account with no recovery seed), made and kept (atomically) the first
   * time. Refused: the vault is locked
   * ("operator_key_locked"), a newer app's file ("operator_key_newer_app"), a write that failed. Blocks (disk): a
   * worker.
   */
  Roe<OperatorKey> GetOrCreate(const std::string& account_id);

  static std::string PathFor(const std::string& profile_data_dir);

  /** What a sealed file holds. */
  struct Kept {
    std::string account_id;
    OperatorKey key;
  };
  /** Pure codec, for tests and GetOrCreate. */
  static Roe<ByteVector> Seal(const ByteVector& dek, const std::string& profile_id, const std::string& account_id,
                              const OperatorKey& key);
  /** Refused with "operator_key_newer_app" for a newer app's file; any other error: it does not open or read. */
  static Roe<Kept> Open(const ByteVector& dek, const std::string& profile_id, const ByteVector& blob);

private:
  const ProfileSecretsEngine& engine_;
  mutable std::mutex mutex_;
  ByteVector dek_;
};

} // namespace pbr
