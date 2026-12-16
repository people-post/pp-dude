// The relay operator keys (own-node-screens ON008, ON009: one per node): derived from the account's recovery seed by
// pp-cpp-core, never written; only for an account with no seed, operator_key.enc under the profile DEK, a key made once
// per node and reused, never readable in the file, refused (and kept) when a newer app wrote it.
#include "storage/OperatorKeyStore.h"

#include "core/crypto/CryptoConstants.h"
#include "core/crypto/CryptoUtil.h"
#include "core/crypto/FileCipher.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "core/crypto/RecoverySeed.h"
#include "core/crypto/TypedBlob.h"
#include "common/AtomicFileWrite.h"
#include "common/ValueJson.h"
#include "crypto/PeerId.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

const std::string kAccount = "account:ann";
const std::string kProfile = "profile-a";
/** A node's PeerId, in PeerId form (core v7.4.0's per-node derivation refuses any other). */
std::string NodePeerId(const uint8_t fill) {
  const auto pair = MlDsa::GenerateKeyPairFromSeed(ByteVector(32, fill)).value();
  return pp::crypto::PeerIdFromMlDsaPublicKey(pair.public_key).value();
}
const std::string kNode = NodePeerId(0x41);
const std::string kOtherNode = NodePeerId(0x51);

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

/** A file's plaintext: `schema` (0: none), the account, and one entry per (PeerId, key JSON). */
Object FileJson(const int64_t schema, const std::vector<std::pair<std::string, Object>>& keys,
                const std::string& account_id = kAccount) {
  Object json;
  if (schema > 0) {
    json.set("schema_version", schema);
  }
  json.set("account_id", account_id);
  std::vector<Value> entries;
  for (const auto& [peer_id, inner] : keys) {
    Object entry;
    entry.set("peer_id", peer_id);
    entry.set("key", inner);
    entries.push_back(ObjectValue(std::move(entry)));
  }
  json.set("keys", makeArray(std::move(entries)));
  return json;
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

// The app's operator key is core's derivation, nothing of its own (ON009): the node's operator seed of the recovery
// seed (pp-cpp-core DeriveRelayOperatorSeed, the PeerId in it), its ML-DSA key. The same seed and node, the same key;
// another node, another key; not the account key. Core's tests hold pp-specs' per-node vectors.
TEST(OperatorKeyStoreTest, TheOperatorKeyIsCoresDerivationOfTheRecoverySeed) {
  const ByteVector seed = FixedRecoverySeed();
  const OperatorKey key = OperatorKey::FromRecoverySeed(seed, kNode).value();
  const pp::core::RecoveryKeys keys = pp::core::DeriveRecoveryKeys(seed).value();
  const ByteVector node_seed = pp::core::DeriveRelayOperatorSeed(seed, kNode).value();
  const MlDsaKeyPair expected = MlDsa::GenerateKeyPairFromSeed(node_seed).value();
  EXPECT_EQ(key.seed, node_seed);
  EXPECT_EQ(key.public_key, expected.public_key);
  EXPECT_EQ(key.typed_public_key, TypedSigningPublicKey(expected.public_key).value());
  EXPECT_NE(OperatorKey::FromRecoverySeed(seed, kOtherNode).value().typed_public_key, key.typed_public_key)
      << "a key per node";

  const OperatorKey again = OperatorKey::FromRecoverySeed(seed, kNode).value();
  EXPECT_EQ(again.typed_public_key, key.typed_public_key);
  EXPECT_EQ(again.secret_key, key.secret_key);

  const MlDsaKeyPair account = MlDsa::GenerateKeyPairFromSeed(keys.account_ml_dsa_seed).value();
  EXPECT_NE(key.public_key, account.public_key) << "apart from the account key";
  ByteVector other = seed;
  other[0] ^= 1;
  EXPECT_NE(OperatorKey::FromRecoverySeed(other, kNode).value().typed_public_key, key.typed_public_key);
  EXPECT_FALSE(static_cast<bool>(OperatorKey::FromRecoverySeed(seed, ""))) << "no node";
}

// The codec round-trips every node's key, binds to the DEK and the profile, and never shows a seed or a PeerId.
TEST(OperatorKeyStoreTest, SealAndOpenRoundTripBoundToDekAndProfile) {
  const OperatorKey key = OperatorKey::FromSeed(Seed(9)).value();
  const OperatorKey other = OperatorKey::FromSeed(Seed(10)).value();
  const OperatorKeyStore::Kept kept{.account_id = kAccount,
                                    .keys = {{.peer_id = kNode, .key = key}, {.peer_id = kOtherNode, .key = other}}};
  const ByteVector blob = OperatorKeyStore::Seal(Dek(1), kProfile, kept).value();
  EXPECT_EQ(Text(blob).find(Base64Encode(key.seed)), std::string::npos) << "the seed must not be readable";
  EXPECT_EQ(Text(blob).find("pp-relay-operator-key"), std::string::npos) << "sealed whole";
  EXPECT_EQ(Text(blob).find(kNode), std::string::npos) << "sealed whole";

  auto opened = OperatorKeyStore::Open(Dek(1), kProfile, blob);
  ASSERT_TRUE(static_cast<bool>(opened)) << opened.error().message;
  EXPECT_EQ(opened->account_id, kAccount);
  ASSERT_EQ(opened->keys.size(), 2u);
  EXPECT_EQ(opened->keys[0].peer_id, kNode);
  EXPECT_EQ(opened->keys[0].key.seed, key.seed);
  EXPECT_EQ(opened->keys[0].key.typed_public_key, key.typed_public_key);
  EXPECT_EQ(opened->keys[1].peer_id, kOtherNode);
  EXPECT_EQ(opened->keys[1].key.seed, other.seed);

  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(2), kProfile, blob))) << "other DEK";
  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), "profile-b", blob))) << "other profile";
}

// The plaintext is schema-versioned, and each key is OPERATOR_FILES.md's: a newer schema or key version is a newer
// app's file; a public key that is not the seed's, no schema_version, an entry with no PeerId or a node twice does not
// read.
TEST(OperatorKeyStoreTest, VersionsAndTheSeedsPublicKeyAreChecked) {
  const OperatorKey key = OperatorKey::FromSeed(Seed(9)).value();
  const OperatorKey other = OperatorKey::FromSeed(Seed(10)).value();
  const auto file = [&](const int64_t schema, const Object& inner) {
    return SealJson(FileJson(schema, {{kNode, inner}}));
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

  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), kProfile, SealJson(FileJson(1, {{"", KeyJson(key)}})))))
      << "no PeerId";
  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(
      Dek(1), kProfile, SealJson(FileJson(1, {{kNode, KeyJson(key)}, {kNode, KeyJson(other)}})))))
      << "a node twice";
  Object old_shape;
  old_shape.set("schema_version", int64_t{1});
  old_shape.set("account_id", kAccount);
  old_shape.set("key", KeyJson(key));
  EXPECT_FALSE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), kProfile, SealJson(old_shape)))) << "no `keys`";
}

// One entry with a key version this build does not read makes the whole file a newer app's, wherever it is.
TEST(OperatorKeyStoreTest, OneNewerKeyRefusesTheWholeFile) {
  const OperatorKey key = OperatorKey::FromSeed(Seed(9)).value();
  const OperatorKey other = OperatorKey::FromSeed(Seed(10)).value();
  for (const bool newer_first : {true, false}) {
    std::vector<std::pair<std::string, Object>> keys{{kNode, KeyJson(key)}, {kOtherNode, KeyJson(other, 2)}};
    if (newer_first) {
      std::swap(keys[0], keys[1]);
    }
    auto opened = OperatorKeyStore::Open(Dek(1), kProfile, SealJson(FileJson(1, keys)));
    ASSERT_FALSE(static_cast<bool>(opened));
    EXPECT_EQ(opened.error().message, "operator_key_newer_app");
  }
  // Before an entry that does not read, too: the newer key is kept.
  Object unreadable = KeyJson(key);
  unreadable.set("seed_b64", "not base64 !");
  auto opened = OperatorKeyStore::Open(Dek(1), kProfile,
                                       SealJson(FileJson(1, {{kNode, unreadable}, {kOtherNode, KeyJson(other, 2)}})));
  ASSERT_FALSE(static_cast<bool>(opened));
  EXPECT_EQ(opened.error().message, "operator_key_newer_app");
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

// Locked: refused. Unlocked: the first call makes the node's key and keeps it sealed; later calls (and a store opened
// again) give the same key back.
TEST_F(OperatorKeyStoreFileTest, MadeOnceThenReused) {
  OperatorKeyStore store(engine_);
  auto locked = store.GetOrCreate(kAccount, kNode);
  ASSERT_FALSE(static_cast<bool>(locked));
  EXPECT_EQ(locked.error().message, "operator_key_locked");
  EXPECT_FALSE(std::filesystem::exists(Path()));

  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  const OperatorKey first = store.GetOrCreate(kAccount, kNode).value();
  ASSERT_TRUE(std::filesystem::exists(Path()));
  EXPECT_EQ(Text(FileBytes()).find(Base64Encode(first.seed)), std::string::npos) << "sealed";
  EXPECT_EQ(store.GetOrCreate(kAccount, kNode).value().typed_public_key, first.typed_public_key);

  OperatorKeyStore again(engine_);
  ASSERT_TRUE(static_cast<bool>(again.SetDek(Dek(1))));
  EXPECT_EQ(again.GetOrCreate(kAccount, kNode).value().seed, first.seed);

  store.ClearDek();
  EXPECT_FALSE(static_cast<bool>(store.GetOrCreate(kAccount, kNode))) << "locked again";
  EXPECT_FALSE(static_cast<bool>(again.GetOrCreate(kAccount, ""))) << "no node";
  EXPECT_FALSE(static_cast<bool>(again.GetOrCreate("", kNode))) << "no account";
}

// ON009: each node its own key (its own relay id), each stable, kept side by side in the one file.
TEST_F(OperatorKeyStoreFileTest, EachNodeHasItsOwnKey) {
  OperatorKeyStore store(engine_);
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  const OperatorKey a = store.GetOrCreate(kAccount, kNode).value();
  const OperatorKey b = store.GetOrCreate(kAccount, kOtherNode).value();
  EXPECT_NE(a.seed, b.seed);
  EXPECT_NE(a.typed_public_key, b.typed_public_key);
  EXPECT_EQ(store.GetOrCreate(kAccount, kNode).value().seed, a.seed) << "the first node's key kept";
  EXPECT_EQ(store.GetOrCreate(kAccount, kOtherNode).value().seed, b.seed);

  OperatorKeyStore again(engine_);
  ASSERT_TRUE(static_cast<bool>(again.SetDek(Dek(1))));
  EXPECT_EQ(again.GetOrCreate(kAccount, kNode).value().seed, a.seed);
  EXPECT_EQ(again.GetOrCreate(kAccount, kOtherNode).value().seed, b.seed);
  EXPECT_EQ(again.ForNode(kAccount, kOtherNode, std::nullopt).value().seed, b.seed) << "no seed: the sealed key";

  const auto kept = OperatorKeyStore::Open(Dek(1), engine_.ProfileId(), FileBytes()).value();
  EXPECT_EQ(kept.account_id, kAccount);
  ASSERT_EQ(kept.keys.size(), 2u);
  EXPECT_EQ(kept.keys[0].peer_id, kNode);
  EXPECT_EQ(kept.keys[1].peer_id, kOtherNode);
}

// An account with a recovery seed derives each node's key: nothing is written, and the vault need not be open. One
// without a seed (minted before M023) gets a sealed random key.
TEST_F(OperatorKeyStoreFileTest, ASeededAccountDerivesItsKeyAndWritesNothing) {
  OperatorKeyStore store(engine_);
  const ByteVector seed = FixedRecoverySeed();
  const OperatorKey derived = OperatorKey::FromRecoverySeed(seed, kNode).value();
  EXPECT_EQ(store.ForNode(kAccount, kNode, seed).value().typed_public_key, derived.typed_public_key)
      << "locked: derived";
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  EXPECT_EQ(store.ForNode(kAccount, kNode, seed).value().typed_public_key, derived.typed_public_key);
  EXPECT_EQ(store.ForNode(kAccount, kOtherNode, seed).value().typed_public_key,
            OperatorKey::FromRecoverySeed(seed, kOtherNode).value().typed_public_key);
  EXPECT_FALSE(std::filesystem::exists(Path())) << "a derived key is never written";

  const OperatorKey sealed = store.ForNode(kAccount, kNode, std::nullopt).value();
  ASSERT_TRUE(std::filesystem::exists(Path()));
  EXPECT_NE(sealed.typed_public_key, derived.typed_public_key);
  EXPECT_EQ(store.GetOrCreate(kAccount, kNode).value().seed, sealed.seed);
  EXPECT_FALSE(static_cast<bool>(store.ForNode("", kNode, seed))) << "no account";
  EXPECT_FALSE(static_cast<bool>(store.ForNode(kAccount, "", seed))) << "no node";
}

// Another account's file is replaced by a new list (the profile holds another account now): its keys go.
TEST_F(OperatorKeyStoreFileTest, AnotherAccountsFileIsReplaced) {
  OperatorKeyStore store(engine_);
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  const OperatorKey ann = store.GetOrCreate(kAccount, kNode).value();
  ASSERT_TRUE(static_cast<bool>(store.GetOrCreate(kAccount, kOtherNode)));
  const OperatorKey bob = store.GetOrCreate("account:bob", kNode).value();
  EXPECT_NE(bob.seed, ann.seed);
  EXPECT_EQ(store.GetOrCreate("account:bob", kNode).value().seed, bob.seed);
  const auto kept = OperatorKeyStore::Open(Dek(1), engine_.ProfileId(), FileBytes()).value();
  EXPECT_EQ(kept.account_id, "account:bob");
  ASSERT_EQ(kept.keys.size(), 1u) << "ann's keys gone";
  EXPECT_EQ(kept.keys[0].key.seed, bob.seed);
}

// A newer app's file is refused and left as it is (one newer key in it is enough); one that does not open is written
// over.
TEST_F(OperatorKeyStoreFileTest, ANewerAppsFileIsKeptOneThatDoesNotOpenIsReplaced) {
  OperatorKeyStore store(engine_);
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  const OperatorKey ann = store.GetOrCreate(kAccount, kNode).value();

  for (const auto& newer :
       {FileJson(2, {{kNode, KeyJson(ann)}}), FileJson(1, {{kNode, KeyJson(ann)}, {kOtherNode, KeyJson(ann, 2)}})}) {
    const ByteVector newer_file = SealJson(newer, engine_.ProfileId());
    ASSERT_TRUE(static_cast<bool>(AtomicFileWrite::Write(Path(), newer_file)));
    for (const std::string& node : {kNode, std::string("12D3KooWNodeC")}) {
      auto refused = store.GetOrCreate(kAccount, node);
      ASSERT_FALSE(static_cast<bool>(refused));
      EXPECT_EQ(refused.error().message, "operator_key_newer_app");
    }
    EXPECT_EQ(FileBytes(), newer_file) << "never written over";
  }

  ASSERT_TRUE(static_cast<bool>(AtomicFileWrite::Write(Path(), std::string("not sealed"))));
  EXPECT_TRUE(static_cast<bool>(store.GetOrCreate(kAccount, kNode)));
  EXPECT_TRUE(static_cast<bool>(OperatorKeyStore::Open(Dek(1), engine_.ProfileId(), FileBytes())));
}

// At most kMaxNodes nodes' keys: one more is refused and the file kept; the nodes already kept still get theirs.
TEST_F(OperatorKeyStoreFileTest, TheListIsCapped) {
  OperatorKeyStore store(engine_);
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(1))));
  OperatorKeyStore::Kept full{.account_id = kAccount, .keys = {}};
  for (size_t i = 0; i < OperatorKeyStore::kMaxNodes; ++i) {
    full.keys.push_back({.peer_id = "12D3KooWNode" + std::to_string(i),
                         .key = OperatorKey::FromSeed(Seed(static_cast<uint8_t>(i))).value()});
  }
  const ByteVector full_file = OperatorKeyStore::Seal(Dek(1), engine_.ProfileId(), full).value();
  ASSERT_TRUE(static_cast<bool>(AtomicFileWrite::Write(Path(), full_file)));

  auto refused = store.GetOrCreate(kAccount, "12D3KooWNodeOneMore");
  ASSERT_FALSE(static_cast<bool>(refused));
  EXPECT_EQ(refused.error().message, "operator_key_full");
  EXPECT_EQ(FileBytes(), full_file) << "kept as it was";
  EXPECT_EQ(store.GetOrCreate(kAccount, "12D3KooWNode63").value().seed, Seed(63));
  EXPECT_TRUE(static_cast<bool>(store.GetOrCreate("account:bob", "12D3KooWNodeOneMore"))) << "another account: new";
}

} // namespace
} // namespace pp::dude::storage
