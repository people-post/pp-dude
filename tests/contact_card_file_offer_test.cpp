// A card file opened, dropped or tapped in a chat always says something: one that names nobody to message (a card of
// keys) or does not read gets a note, never silence (present/CardFileNote.h, ContactsController::OfferInvite).
#include "present/contacts/ContactsController.h"

#include "core/crypto/CryptoUtil.h"
#include "core/crypto/MlDsa.h"
#include "core/crypto/TypedBlob.h"
#include "core/people/card/Card.h"
#include "common/Utilities.h"
#include "crypto/PeerId.h"
#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pbr {
namespace {

struct Alert {
  std::string title;
  std::string body;
  std::string action; // the second button's label; empty: OK only
  std::function<void()> on_action;
};

std::string KeyCardFile(const std::string& name) {
  const pp::core::MlDsaKeyPair pair =
      pp::core::MlDsa::GenerateKeyPairFromSeed(ByteVector(pp::crypto::kMlDsa65SeedBytes, 0x71)).value();
  const ByteVector typed = pp::core::TypedSigningPublicKey(pair.public_key).value();
  const pp::core::CardLedgerKey key =
      pp::core::SignCardLedgerKey(
          name, pp::core::CardLedgerKey{.role = "owner", .public_key = typed, .issued_at = pp::util::NowUnixMs()},
          [secret = pair.secret_key](const ByteVector& bytes) { return pp::core::MlDsa::Sign(secret, bytes); })
          .value();
  return pp::core::CardFileJson(pp::core::Card{.name = name, .entries = {key}}).value();
}

class ContactCardFileOfferTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() { ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR)); }

  void SetUp() override {
    LocalizationService::Instance().SetPreferredLanguage("en");
    ShellFeedbackPorts feedback;
    feedback.show_alert = [this](const std::string& title, const std::string& message, std::function<void()>,
                                 const std::string&) { alerts_.push_back({title, message, {}, {}}); };
    feedback.show_alert_with_action = [this](const std::string& title, const std::string& message, const std::string&,
                                             const std::string& alt_label, std::function<void()> on_alt) {
      alerts_.push_back({title, message, alt_label, std::move(on_alt)});
    };
    feedback.show_confirm = [this](const std::string& title, const std::string&, std::function<void(bool)>,
                                   const std::string&) { confirms_.push_back(title); };
    controller_.BindShellFeedback(feedback);
  }

  ContactsController controller_;
  std::vector<Alert> alerts_;
  std::vector<std::string> confirms_;
};

// The ledger apps' key card, opened or dropped on the app: what it holds, not silence.
TEST_F(ContactCardFileOfferTest, AKeyCardOpenedSaysWhatItHolds) {
  controller_.OfferInvite(KeyCardFile("Ledger desk"));
  ASSERT_EQ(alerts_.size(), 1u);
  EXPECT_EQ(alerts_[0].title, "Keys of Ledger desk");
  EXPECT_NE(alerts_[0].body.find("Ledger key for owner"), std::string::npos) << alerts_[0].body;
  EXPECT_TRUE(alerts_[0].action.empty()) << "a file the system opened is already saved";
  EXPECT_TRUE(confirms_.empty()) << "nobody to add";
}

// A card file that does not read says so.
TEST_F(ContactCardFileOfferTest, ACardFileThatDoesNotReadSaysSo) {
  controller_.OfferInvite("{\"format\":\"pp-card\",\"version\":1}");
  ASSERT_EQ(alerts_.size(), 1u);
  EXPECT_EQ(alerts_[0].title, "Card file");
  EXPECT_EQ(alerts_[0].body, "This card file can't be read.");
}

// A link that is not a card file is not one: no note (an unknown link is ignored, as before).
TEST_F(ContactCardFileOfferTest, ALinkThatIsNoCardFileGetsNoNote) {
  controller_.OfferInvite("pp://elsewhere/abc");
  EXPECT_TRUE(alerts_.empty());
}

// From a chat: the note offers the save it was given; a file too large to be a card (empty text) does not read.
TEST_F(ContactCardFileOfferTest, FromAChatTheNoteOffersItsSave) {
  int saves = 0;
  controller_.OfferCardFile(KeyCardFile("Desk"), "Save as…", [&saves]() { ++saves; });
  ASSERT_EQ(alerts_.size(), 1u);
  EXPECT_EQ(alerts_[0].action, "Save as…");
  ASSERT_TRUE(alerts_[0].on_action);
  alerts_[0].on_action();
  EXPECT_EQ(saves, 1);

  controller_.OfferCardFile(std::string(), {}, {});
  ASSERT_EQ(alerts_.size(), 2u);
  EXPECT_EQ(alerts_[1].body, "This card file can't be read.");
  EXPECT_TRUE(alerts_[1].action.empty());
}

} // namespace
} // namespace pbr
