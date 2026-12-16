#include "view/contacts/AddFromSearchDecision.h"

#include <gtest/gtest.h>
#include "view/types/Names.h"

namespace pp::dude::view {

TEST(AddFromSearchDecisionTest, KnownContactWinsOverEverything) {
  EXPECT_EQ(DecideAddFromSearch(true, true), AddFromSearchDecision::AlreadyContact);
  EXPECT_EQ(DecideAddFromSearch(false, true), AddFromSearchDecision::AlreadyContact);
}

TEST(AddFromSearchDecisionTest, NameSearchAsksFirst) {
  EXPECT_EQ(DecideAddFromSearch(false, false), AddFromSearchDecision::ConfirmByName);
}

TEST(AddFromSearchDecisionTest, ExactIdAddsDirectly) {
  EXPECT_EQ(DecideAddFromSearch(true, false), AddFromSearchDecision::AddDirect);
}

} // namespace pp::dude::view
