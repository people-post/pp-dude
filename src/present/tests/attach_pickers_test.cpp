// The ways a file comes in as their own part (AttachPickers), on a real attachment slot and picture queue, driven
// through one fake screen: every entry that would open a picker or the camera is refused while messaging is not there,
// while another attachment holds the slot, while a message is being edited or the composer is off, and the camera
// also where it is not offered — no pick is armed and nothing is asked of the screen. (The menus' entries:
// PlusContactCardMenusTest; the wiring: the source pins in pending_upload_rows_test.cpp.)
#include "present/chat/AttachPickers.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeScreen : public AttachmentSendsHost, public PictureSendsHost, public AttachPickersHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return ready; }
  bool MessagingReady() const override { return ready; }
  uint64_t MessagingSession() const override { return 1; }
  const std::string& ActiveThreadId() const override { return thread; }
  void SyncDisplayFromThread() override {}
  bool InAiComposerContext() const override { return ai; }
  bool SendSlotBusy() const override { return busy; }
  bool SendRefusedWhileHeld(const std::string& thread_id) override {
    held_asked.push_back(thread_id);
    return true;
  }
  void SyncComposerInputState() override {}
  void SendsScrollToLatest() override {}
  void UpdateSidebarPreview(const std::string&) override {}
  bool SendsPreviewOpen() const override { return false; }
  void SendsVoiceRefresh() override {}
  ui::Element* SendsPageRoot() const override { return nullptr; }
  void SyncShellSessions() override {}
  bool IsAiThread(const std::string&) const override { return false; }
  std::string ThreadTitleFor(const std::string&) override { return {}; }
  void QueueTextureRelease(std::vector<std::string>) override {}
  void PicturesToast(const std::string&) override {}
  void PicturesPutTextBack(const std::string&, const std::string&) override {}
  void PicturesSendAi(const std::string&, const std::string&, const std::string&, std::function<void(bool)>) override {}
  bool PicturesMayStartAi(const std::string&) override { return true; }
  bool PickersTouchPlatform() const override { return false; }
  std::vector<ContextMenuAction> PickersAiAttachMenu() override {
    ++ai_menus;
    return {};
  }
  void PickersAttachAiImage() override { ++ai_images; }
  void OpenContactCardPicker(const std::string& thread_id) override { cards.push_back(thread_id); }

  std::string thread = "chat-1";
  bool ready = true;
  bool ai = false;
  bool busy = false;
  int ai_menus = 0;
  int ai_images = 0;
  std::vector<std::string> held_asked, cards;
};

/** The drop / paste part is not driven here. */
class NoIntake : public AttachDropPasteHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  const std::string& ActiveThreadId() const override { return thread_; }
  bool InAiComposerContext() const override { return false; }
  uint64_t MessagingSession() const override { return 1; }
  AttachState IntakeState() const override { return {}; }
  std::string IntakeChatId() const override { return thread_; }
  bool IntakeOpenItems(const std::string&, std::vector<AttachPlannedItem>) override { return false; }
  bool IntakeChatPaneContains(DropUiPoint) const override { return false; }
  void IntakeToast(const std::string&) override {}

private:
  std::string thread_ = "chat-1";
};

class AttachPickersTest : public ::testing::Test {
protected:
  void SetUp() override {
    chat_.show_attach_button = true;
    chat_.show_capture = true;
  }

  /** Nothing was opened, armed or asked. */
  void ExpectNothingHappened() {
    EXPECT_FALSE(sends_.PickWaiting());
    EXPECT_FALSE(chat_.attachment_preparing);
    EXPECT_EQ(screen_.ai_menus, 0);
    EXPECT_EQ(screen_.ai_images, 0);
    EXPECT_TRUE(screen_.held_asked.empty());
    EXPECT_TRUE(screen_.cards.empty());
  }

  FakeScreen screen_;
  ChatScreenState chat_;
  NoIntake no_intake_;
  AttachDropPaste intake_{no_intake_, chat_};
  AttachmentSends sends_{screen_, chat_};
  PictureSends pictures_{screen_, sends_};
  AttachPickers pickers_{screen_, chat_, sends_, pictures_, intake_};
};

TEST_F(AttachPickersTest, NothingOpensWithoutMessaging) {
  screen_.ready = false;
  pickers_.OnAttachFile();
  pickers_.OnAttachCapture();
  ExpectNothingHappened();
}

TEST_F(AttachPickersTest, NothingOpensWithoutTheConversationsBehindTheScreen) {
  // Messaging is said to be ready but no facade is there yet (a reset in between): still nothing.
  pickers_.OnAttachFile();
  pickers_.OnAttachCapture();
  ExpectNothingHappened();
}

TEST_F(AttachPickersTest, TheCameraIsRefusedWhereItIsNotOfferedOrWhileBusyOrEditing) {
  chat_.show_capture = false;
  pickers_.OnAttachCapture();
  chat_.show_capture = true;
  screen_.busy = true;
  pickers_.OnAttachCapture();
  screen_.busy = false;
  chat_.editing_message = true;
  pickers_.OnAttachCapture();
  chat_.editing_message = false;
  screen_.ai = true; // an AI conversation has no camera of its own
  pickers_.OnAttachCapture();
  ExpectNothingHappened();
}

TEST_F(AttachPickersTest, ThePlusIsRefusedWhileBusyEditingOrTheComposerIsOff) {
  screen_.busy = true;
  pickers_.OnAttachFile();
  screen_.busy = false;
  chat_.editing_message = true;
  pickers_.OnAttachFile();
  chat_.editing_message = false;
  chat_.composer_input_disabled = true;
  pickers_.OnAttachFile();
  chat_.composer_input_disabled = false;
  chat_.show_attach_button = false; // a dissolved group: no "+"
  pickers_.OnAttachFile();
  ExpectNothingHappened();
}

} // namespace
} // namespace pp::dude::present
