#include "view/shell/SecureScreenPolicy.h"

#include <gtest/gtest.h>

using pp::dude::view::DecideSecureScreen;

TEST(SecureScreenPolicyTest, ProtectionDefaultsToCoveringSecretPages) {
  EXPECT_TRUE(DecideSecureScreen(true, false, false, true).secret);
  EXPECT_TRUE(DecideSecureScreen(false, true, false, true).secret);
  EXPECT_FALSE(DecideSecureScreen(false, false, false, true).secret);
}

TEST(SecureScreenPolicyTest, TurningProtectionOffNeverExposesVisibleRecoveryPhrase) {
  const auto phrase = DecideSecureScreen(false, true, true, false);
  EXPECT_TRUE(phrase.secret);
  EXPECT_TRUE(phrase.legible);

  const auto no_phrase = DecideSecureScreen(false, true, false, false);
  EXPECT_FALSE(no_phrase.secret);
  EXPECT_FALSE(no_phrase.legible);
}

TEST(SecureScreenPolicyTest, PhraseCannotBeLegibleOutsideSecretPage) {
  const auto decision = DecideSecureScreen(false, false, true, false);
  EXPECT_FALSE(decision.secret);
  EXPECT_FALSE(decision.legible);
}

TEST(SecureScreenPolicyTest, ProtectionLowersOnlyAfterASecretFreeForegroundFrameIsPresented) {
  pp::dude::view::SecureScreenLatch latch;
  const auto raised = latch.Update({.secret = true, .legible = false});
  ASSERT_TRUE(raised.secret.has_value());
  EXPECT_TRUE(*raised.secret);

  EXPECT_FALSE(latch.Update({.secret = false, .legible = false}).secret.has_value());
  EXPECT_FALSE(latch.Presented({.secret = false, .legible = false}, true, false).secret.has_value());
  const auto released = latch.Presented({.secret = false, .legible = false}, true, true);
  ASSERT_TRUE(released.secret.has_value());
  EXPECT_FALSE(*released.secret);
}

TEST(SecureScreenPolicyTest, VisiblePhraseKeepsProtectionRaisedWhenTheSwitchIsOff) {
  pp::dude::view::SecureScreenLatch latch;
  EXPECT_TRUE(latch.Update({.secret = true, .legible = true}).secret.value_or(false));
  EXPECT_FALSE(latch.Presented({.secret = true, .legible = true}, true, true).secret.has_value());
  EXPECT_FALSE(latch.Presented({.secret = true, .legible = false}, true, true).secret.has_value());
  const auto released = latch.Presented({.secret = false, .legible = false}, true, true);
  ASSERT_TRUE(released.secret.has_value());
  EXPECT_FALSE(*released.secret);
}

TEST(SecureScreenPolicyTest, FailedPresentKeepsTheLastSecretFrameProtected) {
  pp::dude::view::SecureScreenLatch latch;
  latch.Update({.secret = true, .legible = true});
  const auto failed = latch.Presented({.secret = false, .legible = false}, false, true);
  EXPECT_FALSE(failed.secret.has_value());
  EXPECT_FALSE(failed.legible.has_value());
  const auto successful = latch.Presented({.secret = false, .legible = false}, true, true);
  ASSERT_TRUE(successful.secret.has_value());
  ASSERT_TRUE(successful.legible.has_value());
  EXPECT_FALSE(*successful.secret);
  EXPECT_FALSE(*successful.legible);
}
