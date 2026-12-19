#include "view/UserFeedback.h"
#include "view/shell/ShellFeedback.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace pbr {

// A pill that replaced ours is not taken down with it.
TEST(MicHintWithdrawTest, OnlyTheToastWithTheMessageIsTakenDown) {
  ShellState state{};
  ShellFeedback::ShowToast(state, "They may not hear you.", ToastDuration::Long, 1000.f);
  ShellFeedback::ShowToast(state, "Something else", ToastDuration::Long, 1000.f);
  ASSERT_EQ(state.toasts.size(), 2U);
  EXPECT_TRUE(ShellFeedback::DismissToastWithMessage(state, "They may not hear you."));
  ASSERT_EQ(state.toasts.size(), 1U);
  EXPECT_STREQ(state.toasts.front().message.c_str(), "Something else");
  EXPECT_FALSE(ShellFeedback::DismissToastWithMessage(state, "They may not hear you.")) << "already gone";
  EXPECT_EQ(state.toasts.size(), 1U);
}

TEST(MicHintWithdrawTest, OnAPhoneAPillThatReplacedOursStays) {
  ShellState state{};
  state.rail = false; // the capsule: one pill at a time, the new one replaces the old
  state.column_layout = ColumnLayout::Stacked;
  ShellFeedback::ShowToast(state, "They may not hear you.", ToastDuration::Long, 1000.f);
  ShellFeedback::ShowToast(state, "Message sent", ToastDuration::Short, 1500.f);
  ASSERT_EQ(state.toasts.size(), 1U);
  EXPECT_FALSE(ShellFeedback::DismissToastWithMessage(state, "They may not hear you."));
  EXPECT_EQ(state.toasts.size(), 1U) << "the other pill is not removed";
}

TEST(MicHintWithdrawTest, TheUserFeedbackPortPassesTheMessageAndNothingElse) {
  std::vector<std::string> dismissed;
  int blind_dismisses = 0;
  ShellFeedbackPorts ports;
  ports.dismiss_toast_with_message = [&dismissed](const std::string& message) { dismissed.push_back(message); };
  ports.dismiss_toast = [&blind_dismisses]() { ++blind_dismisses; };
  UserFeedback::BindPorts(std::move(ports));
  UserFeedback::DismissToastWithMessage("our pill");
  UserFeedback::BindPorts({});
  ASSERT_EQ(dismissed.size(), 1U);
  EXPECT_EQ(dismissed.front(), "our pill");
  EXPECT_EQ(blind_dismisses, 0);
}

// The call page answers a missing microphone only by words: CallController's notice case takes a pill down by its
// text and does nothing to audio.
TEST(MicHintWithdrawTest, TheWithdrawNoticeOnlyTakesDownItsOwnPill) {
  std::ifstream in(std::filesystem::path(PP_SOURCE_DIR) / "src/present/CallController.cpp", std::ios::binary);
  std::stringstream read;
  read << in.rdbuf();
  const std::string text = read.str();
  const size_t at = text.find("case CallNotice::Kind::HintWithdrawn:");
  ASSERT_NE(at, std::string::npos);
  const std::string tail = text.substr(at, 220);
  EXPECT_NE(tail.find("UserFeedback::DismissToastWithMessage(ViewText(notice.key))"), std::string::npos) << tail;
  EXPECT_EQ(tail.find("DismissToast()"), std::string::npos) << "a blind dismiss would take down another pill";
}

} // namespace pbr
