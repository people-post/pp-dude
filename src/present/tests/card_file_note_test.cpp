// What a person is told about a card file that names nobody to message (present/CardFileNote.h).
#include "present/CardFileNote.h"

#include "core/crypto/CryptoUtil.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/TypedBlob.h"
#include "core/people/card/Card.h"
#include "crypto/PeerId.h"
#include "i18n/LocalizationService.h"
#include "view/ViewSystem.h"

#include <gtest/gtest.h>

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr int64_t kNowMs = 1796342400000;

struct Key {
  MlDsaKeyPair pair;
  ByteVector typed;

  static Key Of(const uint8_t seed) {
    Key key;
    key.pair = MlDsa::GenerateKeyPairFromSeed(ByteVector(pp::crypto::kMlDsa65SeedBytes, seed)).value();
    key.typed = TypedSigningPublicKey(key.pair.public_key).value();
    return key;
  }
  CardSignFn Signer() const {
    return [secret = pair.secret_key](const ByteVector& bytes) { return MlDsa::Sign(secret, bytes); };
  }
};

const Key& Holder() {
  static const Key key = Key::Of(0x61);
  return key;
}

CardLedgerKey SignedKey(const std::string& name, const std::string& role) {
  return SignCardLedgerKey(name, CardLedgerKey{.role = role, .public_key = Holder().typed, .issued_at = kNowMs},
                           Holder().Signer())
      .value();
}

class CardFileNoteTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
  }
  // The language is the process's: the next suite finds it as it was.
  void TearDown() override { LocalizationService::Instance().SetPreferredLanguage("en"); }
};

TEST(CardFileLooksTest, OnlyAJsonObjectLooksLikeACardFile) {
  EXPECT_TRUE(LooksLikeCardFile("{\"format\":\"pp-card\"}"));
  EXPECT_TRUE(LooksLikeCardFile("  \n{}"));
  EXPECT_FALSE(LooksLikeCardFile("pp-card-v1:abc"));
  EXPECT_FALSE(LooksLikeCardFile("pp://join/abc"));
  EXPECT_FALSE(LooksLikeCardFile(""));
}

// A card of keys says whose keys they are and what each is for, with the fingerprint people compare.
TEST_F(CardFileNoteTest, ACardOfKeysSaysWhatEachKeyIsFor) {
  const std::string name = "Ledger desk";
  const Card card{.name = name, .entries = {SignedKey(name, "owner"), SignedKey(name, "fee")}};
  const std::string file = CardFileJson(card).value();
  const std::string fingerprint = TypedKeyFingerprint(Holder().typed).value();

  const CardFileNote note = NoteOfCardFile(file, kNowMs);
  EXPECT_TRUE(note.readable);
  EXPECT_EQ(note.shown, 2u);
  EXPECT_EQ(note.dropped, 0u);
  EXPECT_EQ(note.skipped, 0u);
  EXPECT_EQ(note.title, "Keys of Ledger desk");
  EXPECT_NE(note.body.find("Ledger key for owner · " + fingerprint), std::string::npos) << note.body;
  EXPECT_NE(note.body.find("Ledger key for fee · " + fingerprint), std::string::npos) << note.body;
  EXPECT_NE(note.body.find("not a way to message someone"), std::string::npos) << note.body;
}

// A key whose signature is not over the card's name is left out, and the note says one was.
TEST_F(CardFileNoteTest, AKeyThatDoesNotCheckOutIsCountedNotShown) {
  const Card signed_card{.name = "Desk", .entries = {SignedKey("Desk", "owner"), SignedKey("Desk", "fee")}};
  std::string file = CardFileJson(signed_card).value();
  // The second entry's role changed after it was signed: its signature no longer verifies.
  const size_t fee = file.rfind("\"fee\"");
  ASSERT_NE(fee, std::string::npos);
  file.replace(fee, 5, "\"miner\"");

  const CardFileNote note = NoteOfCardFile(file, kNowMs);
  EXPECT_TRUE(note.readable);
  EXPECT_EQ(note.shown, 1u);
  EXPECT_EQ(note.dropped, 1u);
  EXPECT_NE(note.body.find("1 entry left out"), std::string::npos) << note.body;
  EXPECT_EQ(note.body.find("miner"), std::string::npos) << "a dropped entry is not worded";
}

// Anything that does not read as a card file says so, in words, never the reader's reason.
TEST_F(CardFileNoteTest, AFileThatDoesNotReadSaysSo) {
  for (const std::string& text :
       {std::string("{\"format\":\"something-else\"}"), std::string("{not json"), std::string()}) {
    const CardFileNote note = NoteOfCardFile(text, kNowMs);
    EXPECT_FALSE(note.readable) << text;
    EXPECT_EQ(note.title, "Card file");
    EXPECT_EQ(note.body, "This card file can't be read.");
  }
}

// The holder's name is data: it is shown as written, in the title only.
TEST_F(CardFileNoteTest, TheHoldersNameIsShownAsWritten) {
  const std::string name = "<b>{name}</b>";
  const Card card{.name = name, .entries = {SignedKey(name, "owner")}};
  const CardFileNote note = NoteOfCardFile(CardFileJson(card).value(), kNowMs);
  ASSERT_TRUE(note.readable);
  EXPECT_EQ(note.title, "Keys of <b>{name}</b>");
}

// Every role core reads has a word in both languages.
TEST_F(CardFileNoteTest, EveryRoleHasAWord) {
  for (const char* language : {"en", "zh-Hans"}) {
    LocalizationService::Instance().SetPreferredLanguage(language);
    for (const char* role : {"admin", "recovery", "reserve", "registrar", "fee", "recycle", "beacon", "miner",
                             "producer", "owner", "operator"}) {
      ASSERT_TRUE(IsKnownCardLedgerKeyRole(role)) << role;
      const std::string key = std::string("card.role.") + role;
      EXPECT_NE(ViewText(key), key) << language << " " << role;
    }
  }
}

} // namespace
} // namespace pp::dude::present
