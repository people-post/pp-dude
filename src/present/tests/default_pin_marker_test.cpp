// The default-PIN flag is written before the vault is made, not after everything worked: a kill or a failure in between
// must not leave a default-PIN vault whose `pin_is_default` was never written (the next launch would ask a PIN page for
// a PIN nobody chose). DEV/DESIGN-register-later.md.
#include "present/DefaultPinMarker.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

class DefaultPinMarkerTest : public ::testing::Test {
protected:
  void SetUp() override {
    DefaultPinMarker::Ports ports;
    ports.has_vault = [this]() { return vault_; };
    ports.read_flag = [this]() { return flag_; };
    ports.write_flag = [this](const bool value) {
      ++writes_;
      if (write_fails_) {
        return false;
      }
      flag_ = value;
      return true;
    };
    marker_.BindPorts(std::move(ports));
  }

  DefaultPinMarker marker_;
  bool vault_ = false;
  bool flag_ = false;
  bool write_fails_ = false;
  int writes_ = 0;
};

TEST_F(DefaultPinMarkerTest, TheFlagIsTrueBeforeTheVaultIsMade) {
  marker_.BeforeCreate();
  EXPECT_TRUE(flag_) << "a kill after the vault file appears finds the flag already there";
  EXPECT_FALSE(vault_);
}

TEST_F(DefaultPinMarkerTest, ACreationThatFailedWithNoVaultPutsTheFlagBack) {
  marker_.BeforeCreate();
  marker_.OnFailed();
  EXPECT_FALSE(flag_);
  EXPECT_FALSE(marker_.TakeEarlyWrite());
}

TEST_F(DefaultPinMarkerTest, AFailureAfterTheVaultWasMadeKeepsTheFlag) {
  marker_.BeforeCreate();
  vault_ = true; // the vault was made; messaging then failed
  marker_.OnFailed();
  EXPECT_TRUE(flag_) << "the vault's PIN is the default one";
  EXPECT_TRUE(marker_.TakeEarlyWrite()) << "the mode change is still announced when it finally works";
  EXPECT_FALSE(marker_.TakeEarlyWrite()) << "once";
}

TEST_F(DefaultPinMarkerTest, ARetryAfterTheRevertWritesItAgain) {
  marker_.BeforeCreate();
  marker_.OnFailed();
  marker_.BeforeCreate();
  EXPECT_TRUE(flag_);
  EXPECT_EQ(writes_, 3);
}

TEST_F(DefaultPinMarkerTest, AnExistingVaultIsNeverGuessedAt) {
  vault_ = true;
  marker_.BeforeCreate();
  EXPECT_FALSE(flag_) << "a vault of unknown PIN keeps whatever its flag says";
  EXPECT_EQ(writes_, 0);
  marker_.OnFailed();
  EXPECT_EQ(writes_, 0);
}

TEST_F(DefaultPinMarkerTest, AFlagAlreadyTrueIsNotOursToUndo) {
  flag_ = true;
  marker_.BeforeCreate();
  marker_.OnFailed();
  EXPECT_TRUE(flag_);
  EXPECT_EQ(writes_, 0);
}

TEST_F(DefaultPinMarkerTest, AWriteThatFailedLeavesNothingToUndo) {
  write_fails_ = true;
  marker_.BeforeCreate();
  write_fails_ = false;
  marker_.OnFailed();
  EXPECT_EQ(writes_, 1);
  EXPECT_FALSE(flag_);
}

} // namespace
} // namespace pp::dude::present
