// The attachment slot as its own part (AttachmentSends), driven through a fake host with no messaging behind it: a pick
// goes only to the chat it was armed in, a refused send releases a picked file (never a picture queue's) and reports
// once, a finished recording is never thrown away (kept behind the chip's Retry / Discard), preparing holds the slot
// until it ends, and the panel's reset clears the chip. (The send itself: AttachmentUploadExit and the source pins in
// pending_upload_rows_test.cpp; the voice line: VoiceSendQueueTest.)
#include "present/chat/AttachmentSends.h"

#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeSendsHost : public AttachmentSendsHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return true; }
  bool MessagingReady() const override { return true; }
  uint64_t MessagingSession() const override { return 1; }
  const std::string& ActiveThreadId() const override { return thread; }
  void SyncDisplayFromThread() override { ++display_syncs; }
  bool InAiComposerContext() const override { return false; }
  bool SendSlotBusy() const override { return busy; }
  bool SendRefusedWhileHeld(const std::string& thread_id) override {
    held_asked.push_back(thread_id);
    return held;
  }
  void SyncComposerInputState() override { ++composer_syncs; }
  void SendsScrollToLatest() override {}
  void UpdateSidebarPreview(const std::string&) override {}
  bool SendsPreviewOpen() const override { return false; }
  void SendsVoiceRefresh() override {}
  ui::Element* SendsPageRoot() const override { return nullptr; }

  std::string thread = "chat-1";
  bool busy = false;
  bool held = false;
  int display_syncs = 0;
  int composer_syncs = 0;
  std::vector<std::string> held_asked;
};

class AttachmentSendsTest : public ::testing::Test {
protected:
  void SetUp() override {
    sends_.SetReleasePick([this](const std::string& path) { released_.push_back(path); });
    dir_ = std::filesystem::temp_directory_path() / ("attachment-sends-test-" + util::GenerateUuid());
    std::filesystem::create_directories(dir_);
  }
  void TearDown() override {
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  /** A finished recording with bytes in it (a Retry could send it). */
  std::string Recording(const std::string& name) {
    const std::string path = (dir_ / name).string();
    std::ofstream(path) << "opus";
    return path;
  }

  FakeSendsHost host_;
  ChatScreenState chat_;
  AttachmentSends sends_{host_, chat_};
  std::vector<std::string> released_;
  std::filesystem::path dir_;
};

TEST_F(AttachmentSendsTest, APickGoesOnlyToTheChatItWasArmedIn) {
  const uint64_t first = sends_.ArmPick();
  EXPECT_TRUE(sends_.PickWaiting());
  EXPECT_TRUE(sends_.PickCurrent(first));
  EXPECT_EQ(sends_.TakePickResult(first, {"a.jpg"}), std::optional<std::string>("chat-1"));
  EXPECT_TRUE(released_.empty()) << "taken: the send releases it later";

  const uint64_t second = sends_.ArmPick();
  host_.thread = "chat-2"; // another chat opened while the system copied the file
  EXPECT_EQ(sends_.TakePickResult(second, {"b.jpg"}), std::nullopt);
  EXPECT_EQ(released_, (std::vector<std::string>{"b.jpg"})) << "a result that cannot go is released, never kept";
}

TEST_F(AttachmentSendsTest, AStalePickResultIsReleased) {
  const uint64_t old = sends_.ArmPick();
  (void)sends_.ArmPick(); // a new picker opening replaces it
  EXPECT_FALSE(sends_.PickCurrent(old));
  EXPECT_EQ(sends_.TakePickResult(old, {"late.jpg"}), std::nullopt);
  EXPECT_EQ(released_, (std::vector<std::string>{"late.jpg"}));
}

TEST_F(AttachmentSendsTest, AHeldChatSendsNothingReleasesThePickAndReportsOnce) {
  host_.held = true;
  int reports = 0;
  sends_.StartAttachmentUpload("pick.jpg", OutgoingPickSource::Photo, /*voice_file=*/false, "chat-1",
                               PendingUploadKind::Picture, /*pick_serial=*/0,
                               [&reports](AttachmentSendOutcome) { ++reports; });
  EXPECT_EQ(host_.held_asked, (std::vector<std::string>{"chat-1"}));
  EXPECT_EQ(released_, (std::vector<std::string>{"pick.jpg"}));
  EXPECT_EQ(reports, 1);
  EXPECT_FALSE(chat_.attachment_uploading);
  EXPECT_TRUE(sends_.Rows().Queue().Items().empty()) << "no bubble for a send that never started";
}

TEST_F(AttachmentSendsTest, ARefusedSendReleasesAPickButNeverAPictureQueuesFile) {
  // No messaging behind the host: the send is refused.
  int reports = 0;
  sends_.StartAttachmentUpload("pick.jpg", OutgoingPickSource::File, /*voice_file=*/false, "chat-1",
                               PendingUploadKind::File, 0, [&reports](AttachmentSendOutcome) { ++reports; });
  EXPECT_EQ(released_, (std::vector<std::string>{"pick.jpg"}));
  sends_.StartAttachmentUpload(
      "queued.jpg", OutgoingPickSource::Photo, /*voice_file=*/false, "chat-1", PendingUploadKind::Picture, 0,
      [&reports](AttachmentSendOutcome) { ++reports; },
      /*from_picture_queue=*/true);
  EXPECT_EQ(released_, (std::vector<std::string>{"pick.jpg"})) << "the queue releases its own files, once";
  EXPECT_EQ(reports, 2);
  EXPECT_TRUE(host_.held_asked.size() == 1) << "a queue's item is not asked again (its Send was)";
}

TEST_F(AttachmentSendsTest, AFinishedRecordingIsKeptBehindTheChipUntilDiscarded) {
  const std::string path = Recording("voice-1500.m4a");
  sends_.EnqueueVoiceSend(path, "chat-1"); // no messaging: it cannot go now
  EXPECT_TRUE(std::filesystem::exists(path)) << "never thrown away";
  EXPECT_EQ(sends_.VoiceFilesInUse(), (std::vector<std::string>{path})) << "the recording folder's sweep keeps it";
  EXPECT_TRUE(chat_.attachment_failed) << "the open chat's chip offers Retry / Discard";
  EXPECT_EQ(std::string(chat_.attachment_draft_name.c_str()), "voice-1500.m4a");

  sends_.OnDiscardAttachmentSend();
  EXPECT_FALSE(std::filesystem::exists(path));
  EXPECT_TRUE(sends_.VoiceFilesInUse().empty());
  EXPECT_FALSE(chat_.attachment_failed);
  EXPECT_TRUE(std::string(chat_.attachment_draft_name.c_str()).empty());
}

TEST_F(AttachmentSendsTest, ARecordingOfAnotherChatWaitsWithoutTheChip) {
  const std::string path = Recording("voice-900.m4a");
  sends_.EnqueueVoiceSend(path, "chat-2");
  EXPECT_EQ(sends_.VoiceFilesInUse(), (std::vector<std::string>{path}));
  EXPECT_FALSE(chat_.attachment_failed) << "the chip belongs to the chat the recording is for";
  sends_.OnDiscardAttachmentSend();
  EXPECT_TRUE(std::filesystem::exists(path)) << "this chat's Discard is not that chat's";
}

TEST_F(AttachmentSendsTest, PreparingHoldsTheSlotUntilItEnds) {
  sends_.BeginAttachmentPreparing("clip.mov");
  EXPECT_TRUE(chat_.attachment_preparing);
  EXPECT_EQ(std::string(chat_.attachment_draft_name.c_str()), "clip.mov");
  EXPECT_GT(host_.composer_syncs, 0) << "the composer follows the slot";
  sends_.EndAttachmentPreparing();
  EXPECT_FALSE(chat_.attachment_preparing);

  host_.busy = true; // another attachment holds the slot
  sends_.BeginAttachmentPreparing("other.mov");
  EXPECT_FALSE(chat_.attachment_preparing);
}

TEST_F(AttachmentSendsTest, AbandoningThePickEndsPreparing) {
  (void)sends_.ArmPick();
  sends_.BeginAttachmentPreparing({});
  ASSERT_TRUE(chat_.attachment_preparing);
  sends_.AbandonPick();
  EXPECT_FALSE(sends_.PickWaiting());
  EXPECT_FALSE(chat_.attachment_preparing);
}

TEST_F(AttachmentSendsTest, ACancelWithNothingInFlightDoesNothing) {
  sends_.OnCancelAttachmentSend();
  sends_.OnCancelAttachmentSend("pending-upload-7");
  EXPECT_FALSE(chat_.attachment_cancelling);
  EXPECT_TRUE(std::string(chat_.attachment_status.c_str()).empty());
}

TEST_F(AttachmentSendsTest, ThePanelResetClearsTheChip) {
  const std::string path = Recording("voice-300.m4a");
  sends_.EnqueueVoiceSend(path, "chat-1");
  ASSERT_TRUE(chat_.attachment_failed);
  sends_.ResetPanel();
  EXPECT_FALSE(chat_.attachment_failed);
  EXPECT_FALSE(chat_.attachment_uploading);
  EXPECT_TRUE(std::string(chat_.attachment_status.c_str()).empty());
  EXPECT_TRUE(std::string(chat_.attachment_draft_name.c_str()).empty());
  EXPECT_EQ(sends_.VoiceFilesInUse(), (std::vector<std::string>{path})) << "the recording itself stays for Retry";
}

TEST_F(AttachmentSendsTest, ForgetAllEndsThePickAndDropsTheBubbles) {
  (void)sends_.ArmPick();
  sends_.ForgetAll();
  EXPECT_FALSE(sends_.PickWaiting());
  EXPECT_TRUE(sends_.Rows().Queue().Items().empty());
  EXPECT_FALSE(sends_.VideoWaitsForPoster());
}

} // namespace
} // namespace pp::dude::present
