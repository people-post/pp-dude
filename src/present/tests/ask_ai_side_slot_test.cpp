// The wide layout's side slot for the ask-AI panel (AskAiSideSlot): opened and closed as a sheet would be, with an id
// standing for it, and the panel told once whoever closes it.
#include "present/chat/AskAiSideSlot.h"

#include <gtest/gtest.h>

#include <vector>

namespace pp::dude::present {
namespace {

class AskAiSideSlotTest : public ::testing::Test {
protected:
  void SetUp() override {
    navigation_.open_ask_side = [this] { return shell_opens_; };
    navigation_.close_ask_side = [this](const bool by_user) { closes_.push_back(by_user); };
  }

  ShellNavigationPorts navigation_;
  ChatScreenState chat_;
  AskAiSideSlot slot_{navigation_, chat_};
  bool shell_opens_ = true;
  std::vector<bool> closes_;
  int closed_ = 0;
};

TEST_F(AskAiSideSlotTest, OpensWithItsIdAndTellsThePanelOnceWhenItCloses) {
  EXPECT_EQ(slot_.Open([this] { ++closed_; }), AskAiSideSlot::kLayerId);
  EXPECT_TRUE(slot_.IsOpen());
  EXPECT_TRUE(chat_.ask_ai_side_open);
  EXPECT_TRUE(slot_.Close(AskAiSideSlot::kLayerId));
  ASSERT_EQ(closes_.size(), 1u);
  EXPECT_FALSE(closes_[0]) << "not the user's own close";
  EXPECT_EQ(closed_, 0) << "the panel hears it from the shell's change";
  slot_.OnChanged(false);
  slot_.OnChanged(false);
  EXPECT_EQ(closed_, 1);
  EXPECT_FALSE(slot_.IsOpen());
  EXPECT_FALSE(chat_.ask_ai_side_open);
}

TEST_F(AskAiSideSlotTest, ALayerThatIsNotTheSlotIsLeftToTheCaller) {
  EXPECT_FALSE(slot_.Close(3));
  (void)slot_.Open({});
  EXPECT_FALSE(slot_.Close(3));
  EXPECT_FALSE(slot_.Close(-1));
  EXPECT_TRUE(closes_.empty());
}

TEST_F(AskAiSideSlotTest, NothingOpensWhenTheShellCannot) {
  shell_opens_ = false;
  EXPECT_EQ(slot_.Open([this] { ++closed_; }), -1);
  EXPECT_FALSE(slot_.IsOpen());
  EXPECT_FALSE(chat_.ask_ai_side_open);
}

TEST_F(AskAiSideSlotTest, TheTopBarsCloseIsTheUsersOwn) {
  (void)slot_.Open({});
  slot_.CloseAsUser([this] { (void)slot_.Close(AskAiSideSlot::kLayerId); });
  ASSERT_EQ(closes_.size(), 1u);
  EXPECT_TRUE(closes_[0]);
  (void)slot_.Close(AskAiSideSlot::kLayerId);
  EXPECT_FALSE(closes_.back()) << "only that one close";
}

TEST_F(AskAiSideSlotTest, AvailableOnlyWithRoomAndASlot) {
  EXPECT_TRUE(slot_.Available(true));
  EXPECT_FALSE(slot_.Available(false));
  navigation_.open_ask_side = nullptr;
  EXPECT_FALSE(slot_.Available(true));
}

} // namespace
} // namespace pp::dude::present
