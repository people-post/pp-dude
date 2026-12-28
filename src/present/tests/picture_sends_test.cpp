// The pictures of one pick as their own part (PictureSends), on a real attachment slot (AttachmentSends), both driven
// through one fake screen with no messaging behind it: no queue starts without messaging (the pill says why and the
// items are released), the library's late pictures of another pick are released, the batch's end ends the pick, and
// the exits are safe with no queue. (The queue itself: PictureSendQueueTest; the page: PictureSendControllerTest; the
// wiring: PictureSendWiringPinTest.)
#include "present/chat/PictureSends.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeScreen : public AttachmentSendsHost, public PictureSendsHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return true; }
  bool MessagingReady() const override { return true; }
  uint64_t MessagingSession() const override { return 1; }
  const std::string& ActiveThreadId() const override { return thread; }
  void SyncDisplayFromThread() override {}
  bool InAiComposerContext() const override { return false; }
  bool SendSlotBusy() const override { return false; }
  bool SendRefusedWhileHeld(const std::string&) override { return false; }
  void SyncComposerInputState() override { ++composer_syncs; }
  void SendsScrollToLatest() override {}
  void UpdateSidebarPreview(const std::string&) override {}
  bool SendsPreviewOpen() const override { return false; }
  void SendsVoiceRefresh() override {}
  ui::Element* SendsPageRoot() const override { return nullptr; }
  void SyncShellSessions() override {}
  bool IsAiThread(const std::string&) const override { return false; }
  std::string ThreadTitleFor(const std::string&) override { return "Ada"; }
  void QueueTextureRelease(std::vector<std::string>) override {}
  void PicturesToast(const std::string& text) override { toasts.push_back(text); }
  void PicturesPutTextBack(const std::string& thread_id, const std::string& text) override {
    put_back.push_back(thread_id + ":" + text);
  }
  void PicturesSendAi(const std::string&, const std::string&, const std::string&, std::function<void(bool)>) override {}
  bool PicturesMayStartAi(const std::string&) override { return true; }

  std::string thread = "chat-1";
  int composer_syncs = 0;
  std::vector<std::string> toasts, put_back;
};

class PictureSendsTest : public ::testing::Test {
protected:
  void SetUp() override {
    sends_.SetReleasePick([this](const std::string& path) { released_.push_back(path); });
  }

  FakeScreen screen_;
  ChatScreenState chat_;
  AttachmentSends sends_{screen_, chat_};
  PictureSends pictures_{screen_, sends_};
  std::vector<std::string> released_;
};

TEST_F(PictureSendsTest, NoQueueStartsWithoutMessagingAndThePillSaysWhy) {
  std::vector<AttachPlannedItem> items(2);
  items[0].path = "a.jpg";
  items[1].path = "b.jpg";
  EXPECT_FALSE(pictures_.OpenAttachItems("chat-1", std::move(items)));
  EXPECT_FALSE(pictures_.Active());
  EXPECT_EQ(screen_.toasts.size(), 1u);
  EXPECT_FALSE(pictures_.Page().IsOpen());
}

TEST_F(PictureSendsTest, ALatePictureOfAnotherPickIsReleased) {
  const uint64_t pick = sends_.ArmPick();
  pictures_.BeginPhotoBatch(pick, "chat-1", 1);
  pictures_.OnPhotoBatchItem(pick + 1, 0, 2, "other.jpg");
  EXPECT_EQ(released_, (std::vector<std::string>{"other.jpg"}));
  pictures_.OnPhotoBatchItem(pick, 0, 2, ""); // could not be copied: nothing to release, the rest carry on
  EXPECT_EQ(released_.size(), 1u);
}

TEST_F(PictureSendsTest, APictureOfAPickThatEndedIsReleased) {
  const uint64_t pick = sends_.ArmPick();
  pictures_.BeginPhotoBatch(pick, "chat-1", 1);
  sends_.AbandonPick(); // Cancel, the lock, the page left
  pictures_.OnPhotoBatchItem(pick, 0, 3, "first.jpg");
  EXPECT_EQ(released_, (std::vector<std::string>{"first.jpg"}));
  EXPECT_FALSE(pictures_.Active());
}

TEST_F(PictureSendsTest, ABatchThatBroughtNothingEndsThePickAndPreparing) {
  const uint64_t pick = sends_.ArmPick();
  pictures_.BeginPhotoBatch(pick, "chat-1", 1);
  pictures_.StartPickerClock();
  sends_.BeginAttachmentPreparing({});
  ASSERT_TRUE(chat_.attachment_preparing);
  pictures_.OnPhotoBatchDone(pick + 1);
  EXPECT_TRUE(sends_.PickCurrent(pick)) << "another pick's end changes nothing";
  pictures_.OnPhotoBatchDone(pick);
  EXPECT_FALSE(sends_.PickWaiting());
  EXPECT_FALSE(chat_.attachment_preparing);
}

TEST_F(PictureSendsTest, TheExitsAreSafeWithNoQueue) {
  pictures_.OnChatDeleted("chat-1");
  pictures_.OnLocked();
  pictures_.ForgetAll();
  EXPECT_FALSE(pictures_.Active());
  EXPECT_FALSE(pictures_.Page().IsOpen());
  EXPECT_TRUE(screen_.toasts.empty());
}

} // namespace
} // namespace pp::dude::present
