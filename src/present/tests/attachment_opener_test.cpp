// A chat's attachments opened, saved or shared as their own part (AttachmentOpener), driven through a fake host with
// no messaging: the rows remembered as drawn are the open chat's only, rebuilt by each draw; with no messaging a tap,
// an open, a save or a share does nothing. (The open itself reads the message through messaging: the wiring tests
// cover it.)
#include "delivery/ChatPayloadCodec.h"
#include "present/chat/AttachmentOpener.h"

#include <gtest/gtest.h>

#include "common/runtime/AppRuntime.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeOpenerHost : public AttachmentOpenerHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return true; }
  const std::string& ActiveThreadId() const override { return active; }
  void SyncDisplayFromThread() override { ++syncs; }
  void ShowConfirm(const std::string& title, const std::string&, std::function<void(bool)>, bool) override {
    confirms.push_back(title);
  }
  bool OpenerOpensAiPicture(const std::string& message_id) override {
    ai_pictures.push_back(message_id);
    return true;
  }
  bool OpenerPlaysSoundFiles() const override { return false; }
  bool OpenerElsewhereNoteSeen() const override { return note_seen; }
  void OpenerMarkElsewhereNoteSeen() override { note_seen = true; }
  void OpenerOfferCardFile(const std::string&, const std::string&, std::function<void()>) override {}

  std::string active = "chat-1";
  bool note_seen = false;
  int syncs = 0;
  std::vector<std::string> confirms, ai_pictures;
};

ThreadMessage FileMessage(const std::string& id, const std::string& filename, const std::string& mime) {
  ContentRef fields;
  fields.url = "https://blobs.example/" + id;
  fields.mime = mime;
  fields.filename = filename;
  fields.byte_length = 2048;
  fields.content_hash.assign(32, 0x11);
  fields.content_key.assign(32, 0x22);
  fields.blob_nonce.assign(24, 0x33);
  ThreadMessage message;
  message.id = id;
  message.payload_json = ChatPayloadCodec::AttachmentFieldsToJson(fields);
  return message;
}

class AttachmentOpenerTest : public ::testing::Test {
protected:
  FakeOpenerHost host_;
  ShellFeedbackPorts feedback_;
  ReaderPagePorts readers_;
  AttachmentOpener opener_{host_, feedback_, readers_};
};

TEST_F(AttachmentOpenerTest, TheRowsRememberedAreTheOpenChatsAndEachDrawRebuildsThem) {
  EXPECT_FALSE(opener_.DrawnOf("m1").has_value()) << "nothing drawn yet";
  opener_.BeginDrawing("chat-1");
  TranscriptAttachmentView ready;
  ready.state = AttachmentDownloadState::Ready;
  opener_.Remember(FileMessage("m1", "report.pdf", "application/pdf"), ready, /*voice_bubbles=*/false,
                   /*voice_max_seconds=*/60);
  const std::optional<DrawnAttachment> drawn = opener_.DrawnOf("m1");
  ASSERT_TRUE(drawn.has_value());
  EXPECT_TRUE(drawn->ready);
  EXPECT_EQ(drawn->mime, "application/pdf");
  EXPECT_EQ(drawn->suggested_name, "report.pdf");

  host_.active = "chat-2"; // another chat is open: the rows drawn for chat-1 decide nothing
  EXPECT_FALSE(opener_.DrawnOf("m1").has_value());
  host_.active = "chat-1";
  opener_.BeginDrawing("chat-1"); // the next draw of the same chat: a row no longer drawn is gone
  EXPECT_FALSE(opener_.DrawnOf("m1").has_value());
}

TEST_F(AttachmentOpenerTest, WithNoMessagingItsTapsDoNothing) {
  opener_.Tap("m1");
  opener_.Open("m1");
  opener_.OpenPicture("m1");
  opener_.SaveAs("m1");
  opener_.Share("m1", {10, 20});
  opener_.OpenCardFile("m1");
  EXPECT_FALSE(opener_.CardFileFaceOf("m1").has_value()) << "no card read without messaging";
  EXPECT_EQ(host_.syncs, 0);
  EXPECT_TRUE(host_.confirms.empty());
  EXPECT_TRUE(host_.ai_pictures.empty()) << "checked for messaging first";
}

// A window of many card files is drawn again once, after the last read ends, not once per file; a file read before is
// not read again.
TEST_F(AttachmentOpenerTest, ManyCardFilesReadForOneDrawAreOneRedraw) {
  AppRuntime::Initialize(AppRuntimeConfig{});
  std::atomic<int> reads{0};
  opener_.SetCardFileReadForTest([&reads](const std::string&, const std::string&) -> std::optional<std::string> {
    ++reads;
    return std::string(); // no card in it: the file card stays
  });
  for (int i = 0; i < 12; ++i) {
    EXPECT_FALSE(opener_.CardFileFaceOf("card-" + std::to_string(i)).has_value()) << "read on a worker first";
  }
  ASSERT_TRUE(AppRuntime::DrainWorkersThenUI());
  AppRuntime::RunUITasks();
  EXPECT_EQ(reads.load(), 12);
  EXPECT_EQ(host_.syncs, 1) << "one redraw for the twelve";

  for (int i = 0; i < 12; ++i) {
    EXPECT_FALSE(opener_.CardFileFaceOf("card-" + std::to_string(i)).has_value()) << "kept: not a card";
  }
  ASSERT_TRUE(AppRuntime::DrainWorkersThenUI());
  AppRuntime::RunUITasks();
  EXPECT_EQ(reads.load(), 12) << "read once";
  EXPECT_EQ(host_.syncs, 1);
  AppRuntime::Shutdown();
}

} // namespace
} // namespace pp::dude::present
