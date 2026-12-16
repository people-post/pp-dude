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

#include <algorithm>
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
constexpr const char* kFull = "operator_key_full";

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

Roe<OperatorKey> OperatorKey::FromRecoverySeed(const ByteVector& recovery_seed, const std::string& peer_id) {
  if (peer_id.empty()) {
    return Error("operator key: no node");
  }
  // ON009: pp-cpp-core v7.4.0's DeriveRelayOperatorSeed(seed, peer_id) (HKDF info `relay-operator:` + the PeerId)
  // replaces this context-free derivation, which gives every node one key; this branch does not merge until then. An
  // empty PeerId is refused already, as that call refuses it.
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

Roe<ByteVector> OperatorKeyStore::Seal(const ByteVector& dek, const std::string& profile_id, const Kept& kept) {
  std::vector<Value> keys;
  keys.reserve(kept.keys.size());
  for (const NodeKey& node : kept.keys) {
    Object inner;
    inner.set("kind", kKeyKind);
    inner.set("version", kKeyVersion);
    inner.set("note", kKeyNote);
    inner.set("seed_b64", Base64Encode(node.key.seed));
    inner.set("public_key_b64", Base64Encode(node.key.typed_public_key));
    Object entry;
    entry.set("peer_id", node.peer_id);
    entry.set("key", std::move(inner));
    keys.push_back(ObjectValue(std::move(entry)));
  }
  Object json;
  json.set("schema_version", kSchemaVersion);
  json.set("account_id", kept.account_id);
  json.set("keys", makeArray(std::move(keys)));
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
  const Array* entries = json->getArray("keys");
  if (entries == nullptr) {
    return Error("operator_key.enc holds no operator keys");
  }
  // OPERATOR_FILES.md: a key `version` it does not know is refused (a newer app's key: the whole file kept, never
  // written over), looked for in every entry before any entry is read.
  for (const Value& entry : entries->elements) {
    const Object* node = asObject(entry);
    const Object* inner = node != nullptr ? node->getObject("key") : nullptr;
    if (inner != nullptr && inner->getString("kind").value_or("") == kKeyKind &&
        inner->getIf<int64_t>("version").value_or(0) != kKeyVersion) {
      return Error(kNewerApp);
    }
  }
  Kept kept{.account_id = json->getString("account_id").value_or(""), .keys = {}};
  for (const Value& entry : entries->elements) {
    const Object* node = asObject(entry);
    const std::string peer_id = node != nullptr ? node->getString("peer_id").value_or("") : std::string();
    const Object* inner = node != nullptr ? node->getObject("key") : nullptr;
    if (peer_id.empty() || inner == nullptr || inner->getString("kind").value_or("") != kKeyKind) {
      return Error("operator_key.enc holds an entry that is no node's operator key");
    }
    if (std::any_of(kept.keys.begin(), kept.keys.end(),
                    [&peer_id](const NodeKey& listed) { return listed.peer_id == peer_id; })) {
      return Error("operator_key.enc holds a node twice");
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
    kept.keys.push_back(NodeKey{.peer_id = peer_id, .key = std::move(*key)});
  }
  return kept;
}

Roe<OperatorKey> OperatorKeyStore::ForNode(const std::string& account_id, const std::string& peer_id,
                                           std::optional<ByteVector> recovery_seed) {
  if (!recovery_seed) {
    return GetOrCreate(account_id, peer_id);
  }
  auto key = account_id.empty() ? Roe<OperatorKey>(Error("operator key: no account"))
                                : OperatorKey::FromRecoverySeed(*recovery_seed, peer_id);
  Wipe(*recovery_seed);
  return key;
}

Roe<OperatorKey> OperatorKeyStore::GetOrCreate(const std::string& account_id, const std::string& peer_id) {
  if (account_id.empty()) {
    return Error("operator key: no account");
  }
  if (peer_id.empty()) {
    return Error("operator key: no node");
  }
  // One caller at a time: two first claims at once must not make two keys, or lose one.
  static std::mutex create_mutex;
  std::lock_guard create(create_mutex);
  auto dek = HeldDek(mutex_, dek_);
  if (!dek) {
    return dek.error();
  }
  const std::string path = PathFor(engine_.ProfileDataDir());
  Kept kept{.account_id = account_id, .keys = {}};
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
    auto opened = Open(*dek, engine_.ProfileId(), blob);
    if (opened && opened->account_id == account_id) {
      for (NodeKey& node : opened->keys) {
        if (node.peer_id == peer_id) {
          Wipe(*dek);
          return std::move(node.key);
        }
      }
      kept.keys = std::move(opened->keys); // this account's other nodes: kept beside the new one
    } else if (!opened && opened.error().message == kNewerApp) {
      Wipe(*dek);
      return opened.error();
    }
    // Else another account's keys (the profile holds another account now), or a file that does not open: a new list.
  }
  if (kept.keys.size() >= kMaxNodes) {
    Wipe(*dek);
    return Error(kFull);
  }
  auto key = OperatorKey::New();
  if (!key) {
    Wipe(*dek);
    return key.error();
  }
  kept.keys.push_back(NodeKey{.peer_id = peer_id, .key = *key});
  auto blob = Seal(*dek, engine_.ProfileId(), kept);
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
