// What a person is told about a card file that names nobody to message (present/CardFileNote.h).
#include "present/CardFileNote.h"

#include "core/crypto/CryptoUtil.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/TypedBlob.h"
#include "core/people/AvatarGlyph.h"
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
  EXPECT_NE(note.body.find("Owner ledger key · " + fingerprint), std::string::npos) << note.body;
  EXPECT_NE(note.body.find("Fee ledger key · " + fingerprint), std::string::npos) << note.body;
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

CardEntryView Entry(const std::string& type, const CardEntryStatus status, const std::string& fingerprint,
                    const std::string& role = {}) {
  CardEntryView entry;
  entry.type = type;
  entry.status = status;
  entry.fingerprint = fingerprint;
  entry.role = role;
  entry.account_id = type == "messaging" ? "acct-" + fingerprint : "";
  return entry;
}

// A card that names someone to message draws as that person: its account card's nickname first, else the card's.
TEST_F(CardFileNoteTest, AnAccountsCardIsDrawnAsThePerson) {
  CardView view{.name = "Ana (work)", .entries = {Entry("messaging", CardEntryStatus::Verified, "1a2b-3c4d")}};
  view.entries[0].verified_nickname = "Ana";
  std::optional<TranscriptCardFile> face = CardFileFace(view);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->kind, TranscriptCardFile::Kind::Account);
  EXPECT_EQ(face->title, "Ana");
  EXPECT_FALSE(face->letter.empty());

  view.entries[0].verified_nickname.reset();
  face = CardFileFace(view);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->title, "Ana (work)");

  view.name.clear();
  face = CardFileFace(view);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->title, "Card file");
}

// The face is the first messaging entry's alone, as the tap adds it: its name, photo and colour are never another
// entry's, however that one checks out.
TEST_F(CardFileNoteTest, TheFaceIsTheFirstPersonsEntryAlone) {
  const CardFilePerson person{.stable_id = [](const std::string& account_id) { return "row-seed-" + account_id; },
                              .photo = [](const std::string& account_id) { return "/photos/" + account_id + ".png"; }};
  CardEntryView bo = Entry("messaging", CardEntryStatus::Verified, "9f8e-7d6c");
  bo.verified_nickname = "Bo";
  CardView view{.name = "Ana", .entries = {Entry("messaging", CardEntryStatus::Hint, "1a2b-3c4d"), bo}};
  view.verified_name = "Bo"; // the card's first verified nickname, whichever entry has it
  std::optional<TranscriptCardFile> face = CardFileFace(view, person);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->title, "Ana");
  EXPECT_TRUE(face->photo.empty()) << "the first entry is not checked";
  EXPECT_EQ(face->tone, MakeAvatarGlyph("Ana", "").tone);

  view.entries[0].status = CardEntryStatus::Verified;
  view.entries[0].verified_nickname = "";
  face = CardFileFace(view, person);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->title, "Ana") << "its own nickname is empty: the card's name, not another entry's";
  EXPECT_EQ(face->photo, "/photos/acct-1a2b-3c4d.png");
  EXPECT_EQ(face->tone, MakeAvatarGlyph("Ana", "row-seed-acct-1a2b-3c4d").tone);
}

// A checked card takes the person's colour and photo as their contact row has them; an unchecked one borrows neither.
TEST_F(CardFileNoteTest, OnlyACheckedCardLooksLikeTheKnownPerson) {
  const CardFilePerson person{.stable_id = [](const std::string& account_id) { return "row-seed-" + account_id; },
                              .photo = [](const std::string& account_id) { return "/photos/" + account_id + ".png"; }};
  CardView view{.name = "Ana", .entries = {Entry("messaging", CardEntryStatus::Verified, "1a2b-3c4d")}};
  std::optional<TranscriptCardFile> face = CardFileFace(view, person);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->photo, "/photos/acct-1a2b-3c4d.png");
  EXPECT_EQ(face->tone, MakeAvatarGlyph("Ana", "row-seed-acct-1a2b-3c4d").tone);

  view.entries[0].status = CardEntryStatus::Hint; // its account card not checked
  face = CardFileFace(view, person);
  ASSERT_TRUE(face);
  EXPECT_TRUE(face->photo.empty());
  EXPECT_EQ(face->tone, MakeAvatarGlyph("Ana", "").tone);
}

// A card of keys shows its first key (its role in words) and how many more it holds; left-out keys are not counted.
TEST_F(CardFileNoteTest, ACardOfKeysShowsItsFirstKeyAndCountsTheRest) {
  const CardView view{.name = "Desk",
                      .entries = {Entry("messaging", CardEntryStatus::Dropped, "dead-beef"),
                                  Entry("ledger-key", CardEntryStatus::Dropped, "0000-0000", "admin"),
                                  Entry("ledger-key", CardEntryStatus::Verified, "1a2b-3c4d", "owner"),
                                  Entry("ledger-key", CardEntryStatus::Skipped, "5e6f-7a8b", "unknown"),
                                  Entry("relay-host", CardEntryStatus::Verified, "9c0d-1e2f"),
                                  Entry("ledger-key", CardEntryStatus::Unsigned, "3a4b-5c6d", "fee"),
                                  Entry("ledger-account", CardEntryStatus::Hint, "")}};
  const std::optional<TranscriptCardFile> face = CardFileFace(view);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->kind, TranscriptCardFile::Kind::KeysOnly);
  EXPECT_EQ(face->title, "Desk");
  EXPECT_EQ(face->fingerprint, "1a2b-3c4d");
  EXPECT_EQ(face->role, "Owner");
  EXPECT_EQ(face->more_keys, 2);

  const CardView relay{.entries = {Entry("relay-host", CardEntryStatus::Verified, "9c0d-1e2f")}};
  const std::optional<TranscriptCardFile> relay_face = CardFileFace(relay);
  ASSERT_TRUE(relay_face);
  EXPECT_EQ(relay_face->title, "Card file");
  EXPECT_EQ(relay_face->role, "Relay host");
  EXPECT_EQ(relay_face->more_keys, 0);
}

// No one to message and no key to show (a ledger account alone, all left out): the plain file card stays.
TEST_F(CardFileNoteTest, ACardWithNothingToShowKeepsTheFileCard) {
  EXPECT_FALSE(CardFileFace(CardView{.name = "Desk", .entries = {Entry("ledger-account", CardEntryStatus::Hint, "")}}));
  EXPECT_FALSE(CardFileFace(
      CardView{.name = "Desk", .entries = {Entry("ledger-key", CardEntryStatus::Dropped, "1a2b-3c4d", "owner")}}));
  EXPECT_FALSE(CardFileFace(CardView{}));
}

// A card file as written reads into the face its keys give; one that does not read gives none.
TEST_F(CardFileNoteTest, ACardFileReadsIntoItsFace) {
  const Card card{.name = "Ledger desk",
                  .entries = {SignedKey("Ledger desk", "owner"), SignedKey("Ledger desk", "fee")}};
  const std::optional<CardView> view = ReadCardFileView(CardFileJson(card).value(), kNowMs);
  ASSERT_TRUE(view);
  const std::optional<TranscriptCardFile> face = CardFileFace(*view);
  ASSERT_TRUE(face);
  EXPECT_EQ(face->fingerprint, TypedKeyFingerprint(Holder().typed).value());
  EXPECT_EQ(face->role, "Owner");
  EXPECT_EQ(face->more_keys, 1);
  EXPECT_FALSE(ReadCardFileView("{not json", kNowMs));
}

} // namespace
} // namespace pp::dude::present
