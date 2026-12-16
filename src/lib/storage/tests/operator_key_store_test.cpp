// The relay operator key (own-node-screens ON008): derived from the account's recovery seed by pp-cpp-core, never
// written; only for an account with no seed, operator_key.enc under the profile DEK, made once per account and reused,
// never readable in the file, refused (and kept) when a newer app wrote it.
#include "lib/storage/OperatorKeyStore.h"

#include "core/crypto/CryptoConstants.h"
#include "core/crypto/CryptoUtil.h"
#include "core/crypto/FileCipher.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/crypto/RecoverySeed.h"
#include "core/crypto/TypedBlob.h"
#include "common/AtomicFileWrite.h"
#include "common/ValueJson.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

namespace pbr {
namespace {

const std::string kAccount = "account:ann";
const std::string kProfile = "profile-a";

ByteVector Dek(const uint8_t fill) {
  return ByteVector(kDataEncryptionKeySize, fill);
}

ByteVector Seed(const uint8_t fill) {
  return ByteVector(32, fill);
}

std::string Text(const ByteVector& bytes) {
  return std::string(bytes.begin(), bytes.end());
}

/** `json` sealed as the store seals its file (for files this build would not write). */
ByteVector SealJson(const Object& json, const std::string& profile_id = kProfile) {
  const std::string text = DumpJson(json);
  return FileCipher::Encrypt(Dek(1), ByteVector(text.begin(), text.end()),
                             FileCipher::BuildAad("operator-key", profile_id))
      .value();
}

Object KeyJson(const OperatorKey& key, const int64_t version = 1) {
  Object inner;
  inner.set("kind", "pp-relay-operator-key");
  inner.set("version", version);
  inner.set("seed_b64", Base64Encode(key.seed));
  inner.set("public_key_b64", Base64Encode(key.typed_public_key));
  return inner;
}

TEST(OperatorKeyStoreTest, TheKeyComesFromItsSeed) {
  const OperatorKey a = OperatorKey::FromSeed(Seed(7)).value();
  const OperatorKey b = OperatorKey::FromSeed(Seed(7)).value();
  EXPECT_EQ(a.typed_public_key, b.typed_public_key);
  EXPECT_EQ(a.secret_key, b.secret_key);
  EXPECT_EQ(a.typed_public_key.size(), a.public_key.size() + 1) << "the algorithm id, then the key";
  EXPECT_FALSE(static_cast<bool>(OperatorKey::FromSeed(ByteVector(31, 7)))) << "a seed is 32 bytes";
  EXPECT_NE(OperatorKey::New().value().seed, OperatorKey::New().value().seed);
}

/** A fixed recovery seed: 0x00, 0x01, … 0x1f. */
ByteVector FixedRecoverySeed() {
  ByteVector seed(32);
  for (size_t i = 0; i < seed.size(); ++i) {
    seed[i] = static_cast<uint8_t>(i);
  }
  return seed;
}

// The app's operator key is core's derivation, nothing of its own: the relay operator seed of the recovery seed
// (pp-cpp-core RecoveryKeys), its ML-DSA key. The same seed, the same key; not the account key (its own label).
// pp-specs' recovery_seed_vectors.json is not at a pinned tag yet; once it is, its operator public key belongs here.
TEST(OperatorKeyStoreTest, TheOperatorKeyIsCoresDerivationOfTheRecoverySeed) {
  const ByteVector seed = FixedRecoverySeed();
  const OperatorKey key = OperatorKey::FromRecoverySeed(seed).value();
  const pp::core::RecoveryKeys keys = pp::core::DeriveRecoveryKeys(seed).value();
  const MlDsaKeyPair expected = MlDsa::GenerateKeyPairFromSeed(keys.relay_operator_seed).value();
  EXPECT_EQ(key.seed, keys.relay_operator_seed);
  EXPECT_EQ(key.public_key, expected.public_key);
  EXPECT_EQ(key.typed_public_key, TypedSigningPublicKey(expected.public_key).value());

  const OperatorKey again = OperatorKey::FromRecoverySeed(seed).value();
  EXPECT_EQ(again.typed_public_key, key.typed_public_key);
  EXPECT_EQ(again.secret_key, key.secret_key);

  const MlDsaKeyPair account = MlDsa::GenerateKeyPairFromSeed(keys.account_ml_dsa_seed).value();
  EXPECT_NE(key.public_key, account.public_key) << "apart from the account key";
  ByteVector other = seed;
  other[0] ^= 1;
  EXPECT_NE(OperatorKey::FromRecoverySeed(other).value().typed_public_key, key.typed_public_key);
}

// The codec round-trips, binds to the DEK and the profile, and never shows the seed.
TEST(OperatorKeyStoreTest, SealAndOpenRoundTripBoundToDekAndProfile) {
  const OperatorKey key = OperatorKey::FromSeed(Seed(9)).value();
  const ByteVector blob = OperatorKeyStore::Seal(Dek(1), kProfile, kAccount, key).value();
  EXPECT_EQ(Text(blob).find(Base64Encode(key.seed)), std::string::npos) << "the seed must not be readable";
  EXPECT_EQ(Text(blob).find("pp-relay-operator-key"), std::string::npos) << "sealed whole";

  auto opened = OperatorKeyStore::Open(Dek(1), kProfile, blob);
  ASSERT_TRUE(static_cast<bool>(opened)) << opened.error().message;
  EXPECT_EQ(opened->account_id, kAccount);
  EXPECT_EQ(opened->key.seed, key.seed);
  EXPECT_EQ(opened->key.typed_public_key, key.typed_public_key);

  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(2), kProfile, blob))) << "other DEK";
  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), "profile-b", blob))) << "other profile";
}

// The plaintext is schema-versioned, and its key is OPERATOR_FILES.md's: a newer schema or key version is a newer
// app's file; a public key that is not the seed's, or no schema_version, does not read.
TEST(OperatorKeyStoreTest, VersionsAndTheSeedsPublicKeyAreChecked) {
  const OperatorKey key = OperatorKey::FromSeed(Seed(9)).value();
  const OperatorKey other = OperatorKey::FromSeed(Seed(10)).value();
  const auto file = [&](const int64_t schema, const Object& inner) {
    Object json;
    if (schema > 0) {
      json.set("schema_version", schema);
    }
    json.set("account_id", kAccount);
    json.set("key", inner);
    return SealJson(json);
  };

  auto newer = OperatorKeyStore::Open(Dek(1), kProfile, file(2, KeyJson(key)));
  ASSERT_FALSE(static_cast<bool>(newer));
  EXPECT_EQ(newer.error().message, "operator_key_newer_app");
  auto newer_key = OperatorKeyStore::Open(Dek(1), kProfile, file(1, KeyJson(key, 2)));
  ASSERT_FALSE(static_cast<bool>(newer_key));
  EXPECT_EQ(newer_key.error().message, "operator_key_newer_app");

  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), kProfile, file(0, KeyJson(key)))));
  Object mismatched = KeyJson(key);
  mismatched.set("public_key_b64", Base64Encode(other.typed_public_key));
  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), kProfile, file(1, mismatched))));

  Object no_public = KeyJson(key);
  no_public.erase("public_key_b64");
  Object unknown = KeyJson(key);
  unknown.set("later", "ignored");
  EXPECT_TRUE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), kProfile, file(1, no_public))));
  EXPECT_TRUE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), kProfile, file(1, unknown))));
}

class OperatorKeyStoreFileTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp_operator_key_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    auto initialized = engine_.Initialize(dir_.string());
    ASSERT_TRUE(static_cast<bool>(initialized)) << initialized.error().message;
  }
  void TearDown() override {
    engine_.Shutdown();
    std::filesystem::remove_all(dir_);
  }
  std::string Path() const { return OperatorKeyStore::PathFor(dir_.string()); }
  ByteVector FileBytes() const {
    std::ifstream in(Path(), std::ios::binary);
    return ByteVector(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  std::filesystem::path dir_;
  ProfileSecretsEngine engine_;
};

// Locked: refused. Unlocked: the first call makes the key and keeps it sealed; later calls (and a store opened again)
// give the same key back.
TEST_F(OperatorKeyStoreFileTest, MadeOnceThenReused) {
  OperatorKeyStore store(engine_);
  auto locked = store.GetOrCreate(kAccount);
  ASSERT_FALSE(static_cast<bool>(locked));
  EXPECT_EQ(locked.error().message, "operator_key_locked");
  EXPECT_FALSE(std::filesystem::exists(Path()));

  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  const OperatorKey first = store.GetOrCreate(kAccount).value();
  ASSERT_TRUE(std::filesystem::exists(Path()));
  EXPECT_EQ(Text(FileBytes()).find(Base64Encode(first.seed)), std::string::npos) << "sealed";
  EXPECT_EQ(store.GetOrCreate(kAccount).value().typed_public_key, first.typed_public_key);

  OperatorKeyStore again(engine_);
  ASSERT_TRUE(static_cast<bool>(again.SetDek(Dek(1))));
  EXPECT_EQ(again.GetOrCreate(kAccount).value().seed, first.seed);

  store.ClearDek();
  EXPECT_FALSE(static_cast<bool>(store.GetOrCreate(kAccount))) << "locked again";
}

// An account with a recovery seed derives its key: nothing is written, and the vault need not be open. One without a
// seed (minted before M023) gets the sealed random key.
TEST_F(OperatorKeyStoreFileTest, ASeededAccountDerivesItsKeyAndWritesNothing) {
  OperatorKeyStore store(engine_);
  const ByteVector seed = FixedRecoverySeed();
  const OperatorKey derived = OperatorKey::FromRecoverySeed(seed).value();
  EXPECT_EQ(store.ForAccount(kAccount, seed).value().typed_public_key, derived.typed_public_key) << "locked: derived";
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  EXPECT_EQ(store.ForAccount(kAccount, seed).value().typed_public_key, derived.typed_public_key);
  EXPECT_FALSE(std::filesystem::exists(Path())) << "the derived key is never written";

  const OperatorKey sealed = store.ForAccount(kAccount, std::nullopt).value();
  ASSERT_TRUE(std::filesystem::exists(Path()));
  EXPECT_NE(sealed.typed_public_key, derived.typed_public_key);
  EXPECT_EQ(store.GetOrCreate(kAccount).value().seed, sealed.seed);
  EXPECT_FALSE(static_cast<bool>(store.ForAccount("", seed))) << "no account";
}

// A newer app's file is refused and left as it is; another account's, or one that does not open, is written over.
TEST_F(OperatorKeyStoreFileTest, ANewerAppsFileIsKeptAnotherAccountsIsReplaced) {
  OperatorKeyStore store(engine_);
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  const OperatorKey ann = store.GetOrCreate(kAccount).value();
  const OperatorKey bob = store.GetOrCreate("account:bob").value();
  EXPECT_NE(bob.seed, ann.seed);
  EXPECT_EQ(store.GetOrCreate("account:bob").value().seed, bob.seed);

  Object newer;
  newer.set("schema_version", int64_t{2});
  newer.set("account_id", kAccount);
  newer.set("key", KeyJson(ann));
  const ByteVector newer_file = SealJson(newer, engine_.ProfileId());
  ASSERT_TRUE(static_cast<bool>(AtomicFileWrite::Write(Path(), newer_file)));
  auto refused = store.GetOrCreate(kAccount);
  ASSERT_FALSE(static_cast<bool>(refused));
  EXPECT_EQ(refused.error().message, "operator_key_newer_app");
  EXPECT_EQ(FileBytes(), newer_file) << "never written over";

  ASSERT_TRUE(static_cast<bool>(AtomicFileWrite::Write(Path(), std::string("not sealed"))));
  EXPECT_TRUE(static_cast<bool>(store.GetOrCreate(kAccount)));
  EXPECT_TRUE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), engine_.ProfileId(), FileBytes())));
}

} // namespace
} // namespace pbr
