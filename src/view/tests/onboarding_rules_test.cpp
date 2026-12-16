#include "view/onboarding/OnboardingRules.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include "view/types/Names.h"

using namespace pp::dude::view;

// The new-account page is the name page only: for an identity that is ready and not registered yet.
TEST(OnboardingRulesTest, StartsAtNameOnlyForAFreshUnregisteredIdentity) {
  EXPECT_EQ(OnboardingStartStep({.identity_ready = true}), OnboardingStep::Name);
}

TEST(OnboardingRulesTest, ARegisteredAccountHasNoPageToAnswer) {
  EXPECT_EQ(OnboardingStartStep({.identity_ready = true, .registered = true}), OnboardingStep::None);
}

TEST(OnboardingRulesTest, NeverBeforeTheIdentityIsReady) {
  EXPECT_EQ(OnboardingStartStep({.identity_ready = false}), OnboardingStep::None);
  EXPECT_EQ(OnboardingStartStep({.identity_ready = false, .registered = true}), OnboardingStep::None);
}

TEST(OnboardingRulesTest, StepKeys) {
  EXPECT_STREQ(OnboardingStepKey(OnboardingStep::Name), "name");
  EXPECT_STREQ(OnboardingStepKey(OnboardingStep::None), "");
}

// The fresh identity's placeholder nickname is not offered as a typed name: the field starts empty (grey hint).
TEST(OnboardingRulesTest, TheNameFieldStartsEmptyForThePlaceholderNickname) {
  EXPECT_EQ(OnboardingNameFieldStart("user"), "");
  EXPECT_EQ(OnboardingNameFieldStart("Ann"), "Ann");
  EXPECT_EQ(OnboardingNameFieldStart(""), "");
}

// The continue button of the name step stays off while the field is empty.
TEST(OnboardingRulesTest, TheRegisterButtonIsOffWhileTheNameIsEmpty) {
  std::ifstream in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views/onboarding.rml");
  std::stringstream rml;
  rml << in.rdbuf();
  EXPECT_TRUE(OnboardingNameIsBlank(""));
  EXPECT_TRUE(OnboardingNameIsBlank("  \t\n"));
  EXPECT_FALSE(OnboardingNameIsBlank(" Ann "));
  EXPECT_NE(rml.str().find("data-attrif-disabled=\"busy || name_blank\""), std::string::npos);
  // ...and it looks off too: the attribute alone draws nothing on this engine's buttons.
  EXPECT_NE(rml.str().find("data-class-onboarding-off=\"busy || name_blank\""), std::string::npos);
  std::ifstream css_in(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "themes/components.rcss");
  std::stringstream css;
  css << css_in.rdbuf();
  const size_t rule = css.str().find("\n.onboarding-off {");
  ASSERT_NE(rule, std::string::npos);
  EXPECT_NE(css.str().substr(rule, 60).find("opacity: 0.4"), std::string::npos);
}
