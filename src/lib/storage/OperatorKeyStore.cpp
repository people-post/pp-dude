#include "lib/storage/OperatorKeyStore.h"

#include "core/crypto/CryptoConstants.h"
#include "core/crypto/CryptoUtil.h"
#include "core/crypto/FileCipher.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/crypto/RecoverySeed.h"
#include "core/crypto/TypedBlob.h"
#include "core/types/PlatformLimits.h"
#include "common/AtomicFileWrite.h"
#include "common/ValueJson.h"

#include <sodium.h>

#include <filesystem>
#include <fstream>
#include <utility>

namespace pbr {

namespace {

constexpr const char* kAadPurpose = "operator-key";
constexpr const char* kFileName = "operator_key.enc";
// OPERATOR_FILES.md § The operator key: its kind and the one version this build reads.
constexpr const char* kKeyKind = "pp-relay-operator-key";
constexpr int64_t kKeyVersion = 1;
constexpr const char* kKeyNote = "A relay operator key, kept sealed by the app: its seed signs relay certificates.";
constexpr const char* kNewerApp = "operator_key_newer_app";

void Wipe(ByteVector& bytes) {
  if (!bytes.empty()) {
    sodium_memzero(bytes.data(), bytes.size());
    bytes.clear();
  }
}

/** The DEK held now (a copy, wiped by the caller), or why not. */
Roe<ByteVector> HeldDek(std::mutex& mutex, const ByteVector& dek) {
  std::lock_guard lock(mutex);
  if (dek.size() != kDataEncryptionKeySize) {
    return Error("operator_key_locked");
  }
  return dek;
}

} // namespace

OperatorKey::~OperatorKey() {
  Wipe(seed);
  Wipe(secret_key);
}

Roe<OperatorKey> OperatorKey::FromSeed(const ByteVector& seed) {
  if (seed.size() != pp::crypto::kMlDsa65SeedBytes) {
    return Error("operator key: the seed is not 32 bytes");
  }
  auto pair = MlDsa::GenerateKeyPairFromSeed(seed);
  if (!pair) {
    return pair.error();
  }
  auto typed = TypedSigningPublicKey(pair->public_key);
  if (!typed) {
    Wipe(pair->secret_key);
    return typed.error();
  }
  OperatorKey key;
  key.seed = seed;
  key.public_key = std::move(pair->public_key);
  key.secret_key = std::move(pair->secret_key);
  key.typed_public_key = std::move(*typed);
  return key;
}

Roe<OperatorKey> OperatorKey::New() {
  ByteVector seed(pp::crypto::kMlDsa65SeedBytes);
  randombytes_buf(seed.data(), seed.size());
  auto key = FromSeed(seed);
  Wipe(seed);
  return key;
}

Roe<OperatorKey> OperatorKey::FromRecoverySeed(const ByteVector& recovery_seed) {
  auto keys = pp::core::DeriveRecoveryKeys(recovery_seed);
  if (!keys) {
    return keys.error();
  }
  auto key = FromSeed(keys->relay_operator_seed);
  for (ByteVector* part : {&keys->account_ml_dsa_seed, &keys->account_ml_kem_coins, &keys->locker_key,
                           &keys->locker_signing_seed, &keys->relay_operator_seed}) {
    Wipe(*part);
  }
  return key;
}

OperatorKeyStore::OperatorKeyStore(const ProfileSecretsEngine& engine) : engine_(engine) {}

OperatorKeyStore::~OperatorKeyStore() {
  ClearDek();
}

std::string OperatorKeyStore::PathFor(const std::string& profile_data_dir) {
  return (std::filesystem::path(profile_data_dir) / kFileName).string();
}

Roe<void> OperatorKeyStore::SetDek(ByteVector dek) {
  if (dek.size() != kDataEncryptionKeySize) {
    return Error("Invalid DEK size");
  }
  std::lock_guard lock(mutex_);
  Wipe(dek_);
  dek_ = std::move(dek);
  return {};
}

void OperatorKeyStore::ClearDek() {
  std::lock_guard lock(mutex_);
  Wipe(dek_);
}

Roe<ByteVector> OperatorKeyStore::Seal(const ByteVector& dek, const std::string& profile_id,
                                       const std::string& account_id, const OperatorKey& key) {
  Object inner;
  inner.set("kind", kKeyKind);
  inner.set("version", kKeyVersion);
  inner.set("note", kKeyNote);
  inner.set("seed_b64", Base64Encode(key.seed));
  inner.set("public_key_b64", Base64Encode(key.typed_public_key));
  Object json;
  json.set("schema_version", kSchemaVersion);
  json.set("account_id", account_id);
  json.set("key", std::move(inner));
  std::string text = DumpJson(json);
  ByteVector plaintext(text.begin(), text.end());
  sodium_memzero(text.data(), text.size());
  auto sealed = FileCipher::Encrypt(dek, plaintext, FileCipher::BuildAad(kAadPurpose, profile_id));
  Wipe(plaintext);
  return sealed;
}

Roe<OperatorKeyStore::Kept> OperatorKeyStore::Open(const ByteVector& dek, const std::string& profile_id,
                                                   const ByteVector& blob) {
  auto plaintext = FileCipher::Decrypt(dek, blob, FileCipher::BuildAad(kAadPurpose, profile_id));
  if (!plaintext) {
    return plaintext.error();
  }
  std::string text(plaintext->begin(), plaintext->end());
  Wipe(*plaintext);
  const auto json = TryParseObject(text);
  sodium_memzero(text.data(), text.size());
  if (!json) {
    return Error("operator_key.enc is not a JSON object");
  }
  const auto version = json->getIf<int64_t>("schema_version");
  if (!version || *version < 1) {
    return Error("operator_key.enc has no schema_version");
  }
  if (*version > kSchemaVersion) {
    return Error(kNewerApp);
  }
  const auto inner = json->getObject("key");
  if (!inner || inner->getString("kind").value_or("") != kKeyKind) {
    return Error("operator_key.enc holds no operator key");
  }
  // OPERATOR_FILES.md: a key `version` it does not know is refused (a newer app's key: kept, never written over).
  if (inner->getIf<int64_t>("version").value_or(0) != kKeyVersion) {
    return Error(kNewerApp);
  }
  auto seed = Base64Decode(inner->getString("seed_b64").value_or(""));
  if (!seed) {
    return Error("operator_key.enc: the seed does not read");
  }
  auto key = OperatorKey::FromSeed(*seed);
  Wipe(*seed);
  if (!key) {
    return key.error();
  }
  // OPERATOR_FILES.md: a public key, when present, must be the seed's.
  if (const auto public_key = inner->getString("public_key_b64")) {
    const auto written = Base64Decode(*public_key);
    if (!written || *written != key->typed_public_key) {
      return Error("operator_key.enc: the public key is not the seed's");
    }
  }
  return Kept{.account_id = json->getString("account_id").value_or(""), .key = std::move(*key)};
}

Roe<OperatorKey> OperatorKeyStore::ForAccount(const std::string& account_id, std::optional<ByteVector> recovery_seed) {
  if (!recovery_seed) {
    return GetOrCreate(account_id);
  }
  auto key = account_id.empty() ? Roe<OperatorKey>(Error("operator key: no account"))
                                : OperatorKey::FromRecoverySeed(*recovery_seed);
  Wipe(*recovery_seed);
  return key;
}

Roe<OperatorKey> OperatorKeyStore::GetOrCreate(const std::string& account_id) {
  if (account_id.empty()) {
    return Error("operator key: no account");
  }
  // One caller at a time: two first claims at once must not make two keys.
  static std::mutex create_mutex;
  std::lock_guard create(create_mutex);
  auto dek = HeldDek(mutex_, dek_);
  if (!dek) {
    return dek.error();
  }
  const std::string path = PathFor(engine_.ProfileDataDir());
  std::error_code ec;
  if (std::filesystem::exists(path, ec)) {
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kMaxProfileJsonFileBytes) {
      Wipe(*dek);
      return Error("operator_key.enc unreadable or over the size limit");
    }
    ByteVector blob(static_cast<size_t>(size));
    std::ifstream in(path, std::ios::binary);
    if (!blob.empty() && !in.read(reinterpret_cast<char*>(blob.data()), static_cast<std::streamsize>(blob.size()))) {
      Wipe(*dek);
      return Error("Failed to read operator_key.enc");
    }
    auto kept = Open(*dek, engine_.ProfileId(), blob);
    if (kept && kept->account_id == account_id) {
      Wipe(*dek);
      return std::move(kept->key);
    }
    if (!kept && kept.error().message == kNewerApp) {
      Wipe(*dek);
      return kept.error();
    }
    // Another account's key (the profile holds another account now), or a file that does not open: a new key.
  }
  auto key = OperatorKey::New();
  if (!key) {
    Wipe(*dek);
    return key.error();
  }
  auto blob = Seal(*dek, engine_.ProfileId(), account_id, *key);
  Wipe(*dek);
  if (!blob) {
    return blob.error();
  }
  if (auto written = AtomicFileWrite::Write(path, *blob); !written) {
    return written.error();
  }
  return key;
}

} // namespace pbr
