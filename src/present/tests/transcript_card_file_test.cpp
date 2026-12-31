// A downloaded card file in a chat: drawn as what it holds once the app has read it (CardFileFaces), else the file card.
#include "present/chat/TranscriptRml.h"

#include "delivery/ChatPayloadCodec.h"
#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

ThreadMessage FileMessage(const std::string& id, const std::string& name) {
  ContentRef fields;
  fields.filename = name;
  fields.mime = "application/json";
  fields.byte_length = 2000;
  fields.url = "https://example.invalid/blob";
  fields.content_hash.assign(32, 1);
  fields.content_key.assign(32, 2);
  fields.blob_nonce.assign(24, 3);
  ThreadMessage message;
  message.id = id;
  message.sender_contact_id = "contact-bea";
  message.content_type = ChatContentType::Attachment;
  message.payload_json = ChatPayloadCodec::AttachmentFieldsToJson(fields);
  message.timestamp = 1763640000000;
  message.transport = MessageTransport::Direct;
  return message;
}

class ChatCardFileFaceTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
  }

  /** The row of message `id` (a `name` file, downloaded when `ready`), drawn with `faces`. */
  std::string Draw(const std::string& name, const bool ready, const CardFileFaces& faces) {
    TranscriptRow row;
    row.message = FileMessage("m1", name);
    TranscriptFacts facts;
    facts.attachment = [ready](const ThreadMessage&) {
      TranscriptAttachmentView view;
      view.state = ready ? AttachmentDownloadState::Ready : AttachmentDownloadState::Pending;
      view.on_demand = true;
      return view;
    };
    const std::vector<MessageDisplayRow> rows = RenderTranscript({row}, facts, std::nullopt, {}, {}, faces);
    for (const MessageDisplayRow& drawn : rows) {
      if (drawn.message_id == "m1") {
        return drawn.content_rml.c_str();
      }
    }
    return {};
  }

  std::vector<std::string> asked;
  CardFileFaces Faces(std::optional<TranscriptCardFile> face) {
    return CardFileFaces{.face = [this, face](const std::string& message_id, const CardFilePerson&) {
      asked.push_back(message_id);
      return face;
    }};
  }
};

TranscriptCardFile KeysFace() {
  TranscriptCardFile face;
  face.kind = TranscriptCardFile::Kind::KeysOnly;
  face.title = "Ledger desk";
  face.fingerprint = "1a2b-3c4d-5e6f-7a8b";
  face.role = "owner";
  face.more_keys = 1;
  return face;
}

// A read card file is drawn as its keys, and a tap opens the card (not the file).
TEST_F(ChatCardFileFaceTest, AReadCardFileIsDrawnAsWhatItHolds) {
  const std::string rml = Draw("desk.ppcard", true, Faces(KeysFace()));
  EXPECT_EQ(asked, std::vector<std::string>{"m1"});
  EXPECT_NE(rml.find("open_card_file('m1')"), std::string::npos) << rml;
  EXPECT_NE(rml.find("1a2b-3c4d-5e6f-7a8b"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("open_attachment("), std::string::npos) << rml;
}

// Not read yet (or it does not read): the file card, as any file.
TEST_F(ChatCardFileFaceTest, ACardFileNotReadIsAFileCard) {
  const std::string rml = Draw("desk.ppcard", true, Faces(std::nullopt));
  EXPECT_EQ(asked, std::vector<std::string>{"m1"});
  EXPECT_EQ(rml.find("open_card_file("), std::string::npos) << rml;
  EXPECT_NE(rml.find("desk.ppcard"), std::string::npos) << rml;
}

// Nothing is read before the file is here, and no other file is asked about.
TEST_F(ChatCardFileFaceTest, OnlyADownloadedCardFileIsAsked) {
  Draw("desk.ppcard", false, Faces(KeysFace()));
  Draw("notes.json", true, Faces(KeysFace()));
  EXPECT_TRUE(asked.empty());
  const std::string rml = Draw("desk.ppcard", true, CardFileFaces{});
  EXPECT_EQ(rml.find("open_card_file("), std::string::npos) << rml;
}

} // namespace
} // namespace pp::dude::present
