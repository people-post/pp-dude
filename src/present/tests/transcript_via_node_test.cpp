// own-node-screens on3: a message a node relay carried says so before its time ("Via your node · 12:34"), after the
// route icon — in a text bubble and an attachment's time alike; never while its send mark shows, never on a control
// line, and nothing when no words are given.
#include "i18n/LocalizationService.h"
#include "view/chat/MessageTimeLabel.h"
#include "present/chat/TranscriptRml.h"
#include "delivery/ChatPayloadCodec.h"
#include "messaging/TranscriptAssembly.h"
#include "messaging/types/TranscriptViews.h"

#include <gtest/gtest.h>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr int64_t kNoon = 1'800'000'000'000;

TranscriptRow Ours(const std::string& id, const ChatContentType type = ChatContentType::Text) {
  TranscriptRow row;
  row.message.id = id;
  row.message.thread_id = "t";
  row.message.sender_contact_id = kLocalSelfContactId;
  row.message.content_type = type;
  row.message.text = "hi";
  row.message.timestamp = kNoon;
  row.message.transport = MessageTransport::Relay;
  row.message.relays = {"node-relay:01"};
  return row;
}

TranscriptRow File(const std::string& id) {
  TranscriptRow row = Ours(id, ChatContentType::Attachment);
  ContentRef fields;
  fields.mime = "application/pdf";
  fields.filename = "notes.pdf";
  fields.byte_length = 25000;
  fields.url = "https://example.invalid/blob";
  fields.content_hash.assign(32, 1);
  fields.content_key.assign(32, 2);
  fields.blob_nonce.assign(24, 3);
  row.message.payload_json = ChatPayloadCodec::AttachmentFieldsToJson(fields);
  return row;
}

TranscriptFacts Facts(const SendMark mark = SendMark::None) {
  TranscriptFacts facts;
  facts.attachment = [](const ThreadMessage&) {
    TranscriptAttachmentView view;
    view.state = AttachmentDownloadState::Ready;
    view.local_path = "/tmp/notes.pdf";
    return view;
  };
  facts.send_mark = [mark](const ThreadMessage&) { return mark; };
  return facts;
}

/** The words a node relay's message gets here: "Via your node" for the key of ours, none for any other. */
std::string ViaOurNode(const ThreadMessage& message) {
  return message.relays == std::vector<std::string>{"node-relay:01"} ? "Via your node" : std::string();
}

std::string Rml(const TranscriptRow& row, const TranscriptFacts& facts, const ViaNodeLabel& via = ViaOurNode) {
  const auto rows = RenderTranscript({row}, facts, std::nullopt, via);
  return rows.empty() ? std::string() : std::string(rows[0].content_rml.c_str());
}

class TranscriptViaNodeTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
  }
};

TEST_F(TranscriptViaNodeTest, ATextBubbleSaysItBeforeItsTimeAfterTheRouteIcon) {
  const std::string rml = Rml(Ours("m1"), Facts());
  const size_t time = rml.find("<div class=\"bubble-time\">");
  const size_t icon = rml.find("route-relay.svg");
  const size_t via = rml.find("<span class=\"route-via\">Via your node · </span>");
  ASSERT_NE(time, std::string::npos) << rml;
  ASSERT_NE(via, std::string::npos) << rml;
  EXPECT_LT(time, icon);
  EXPECT_LT(icon, via);
  EXPECT_NE(rml.find(MessageClockLabel(kNoon), via), std::string::npos) << "the time follows";
}

TEST_F(TranscriptViaNodeTest, AnAttachmentsTimeSaysItToo) {
  const std::string rml = Rml(File("f1"), Facts());
  EXPECT_NE(rml.find("chat-attachment-clock"), std::string::npos) << rml;
  EXPECT_NE(rml.find("Via your node · "), std::string::npos) << rml;
}

TEST_F(TranscriptViaNodeTest, NotWhileTheSendMarkShows) {
  for (const SendMark mark : {SendMark::Queued, SendMark::Failed}) {
    EXPECT_EQ(Rml(Ours("m1"), Facts(mark)).find("route-via"), std::string::npos);
  }
}

TEST_F(TranscriptViaNodeTest, NothingWithoutWords) {
  TranscriptRow https = Ours("m1");
  https.message.relays = {"https://relay.example"};
  EXPECT_EQ(Rml(https, Facts()).find("route-via"), std::string::npos);
  EXPECT_EQ(Rml(Ours("m1"), Facts(), {}).find("route-via"), std::string::npos) << "no labeler: no words";
  EXPECT_NE(Rml(Ours("m1"), Facts(), {}).find("route-relay.svg"), std::string::npos) << "the route icon stays";
}

TEST_F(TranscriptViaNodeTest, TheWordsAreEscaped) {
  const std::string rml = Rml(Ours("m1"), Facts(), [](const ThreadMessage&) { return std::string("Via <b>'s node"); });
  EXPECT_NE(rml.find("Via &lt;b&gt;"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("<b>"), std::string::npos);
}

} // namespace
} // namespace pp::dude::present
