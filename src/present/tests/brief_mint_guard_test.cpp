// The AI home's guest key after an in-app profile reset (a new, empty, unregistered profile): the new profile mints for
// itself or gets the key the old one had, a failure the banner showed is retried by the next user action (once), and a
// restore brings its own key.
#include "present/GuestKeyCarry.h"
#include "present/chat/BriefMintGuard.h"

#include <gtest/gtest.h>

namespace pp::dude::present {
namespace {

LocalIdentity Identity(const bool registered, const std::string& registered_key, const std::string& guest_key) {
  LocalIdentity identity;
  identity.registered = registered;
  identity.account_id = registered ? "account:test" : "account:fresh";
  identity.backend_llm_api_key = SecretText(registered_key);
  identity.backend_llm_guest_api_key = SecretText(guest_key);
  return identity;
}

TEST(BriefMintGuardTest, OneAttemptPerUserActionAndAResetForgetsIt) {
  BriefMintGuard guard;
  EXPECT_TRUE(guard.Begin());
  EXPECT_FALSE(guard.Begin()) << "no loop: the attempt is spent";
  guard.Forget(); // the profile was reset: the new one has no key and no attempt
  EXPECT_TRUE(guard.Begin()) << "the new profile mints once";
  EXPECT_FALSE(guard.Begin());
}

TEST(BriefMintGuardTest, AShownFailureIsRetriedByTheNextActionOnceNotAtOnce) {
  BriefMintGuard guard;
  ASSERT_TRUE(guard.Begin());
  // A 429 ended it and the banner was refreshed (which asks for a key: still spent), then the guard reopens.
  EXPECT_FALSE(guard.Begin()) << "the refresh after the failure does not start another mint";
  guard.ReopenAfterShownFailure();
  EXPECT_TRUE(guard.Begin()) << "the next send tap / unlock tries once more";
  EXPECT_FALSE(guard.Begin());
}

TEST(GuestKeyCarryTest, TheGuestKeyOfAnUnregisteredIdentityIsCarried) {
  EXPECT_TRUE(GuestKeyToCarry(Identity(false, "", "guest-key")).has_value());
  EXPECT_FALSE(GuestKeyToCarry(Identity(false, "", "")).has_value()) << "nothing to carry: the new profile mints";
  EXPECT_FALSE(GuestKeyToCarry(Identity(true, "registered-key", "")).has_value());
  EXPECT_FALSE(GuestKeyToCarry(Identity(true, "registered-key", "guest-key")).has_value())
      << "a registered key beside it: that account's own";
  EXPECT_FALSE(GuestKeyToCarry(std::nullopt).has_value());
}

TEST(GuestKeyCarryTest, TheCarriedKeyGoesOnlyIntoAnEmptyUnregisteredIdentity) {
  EXPECT_TRUE(CarriedKeyFitsIdentity(Identity(false, "", ""))) << "the new profile after a reset";
  EXPECT_FALSE(CarriedKeyFitsIdentity(Identity(true, "restored-key", ""))) << "a restore / link: its own key";
  EXPECT_FALSE(CarriedKeyFitsIdentity(Identity(true, "", ""))) << "registered: the registration brings the key";
  EXPECT_FALSE(CarriedKeyFitsIdentity(Identity(false, "", "minted-meanwhile"))) << "a key came meanwhile: kept";
  EXPECT_FALSE(CarriedKeyFitsIdentity(std::nullopt));
}

} // namespace
} // namespace pp::dude::present
