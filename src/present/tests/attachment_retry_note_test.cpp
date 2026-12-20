// What a failed attachment card says after Retry: the reason the app can tell, never the pre-tap line.
#include "present/AttachmentRetryNote.h"

#include <gtest/gtest.h>
#include "i18n/LocalizationService.h"
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

RetryFacts Failed() {
  RetryFacts facts;
  facts.retried = true;
  facts.failed = true;
  return facts;
}

TEST(AttachmentRetryNoteTest, NothingToSayUnlessRetriedAndFailed) {
  RetryFacts facts = Failed();
  facts.retried = false;
  EXPECT_EQ(DecideRetryNote(facts), RetryNote::None) << "a card never retried keeps the generic line";
  facts = Failed();
  facts.failed = false;
  EXPECT_EQ(DecideRetryNote(facts), RetryNote::None) << "downloading or ready: the ring or the file shows";
}

TEST(AttachmentRetryNoteTest, ReasonsComeInOrderOfWhatTheAppKnows) {
  RetryFacts facts = Failed();
  EXPECT_EQ(DecideRetryNote(facts), RetryNote::Failed) << "a server copy and a network: no reason is known";
  facts.has_server_copy = false;
  EXPECT_EQ(DecideRetryNote(facts), RetryNote::SenderDirectOnly) << "peer-direct only: the sender must be online";
  facts.device_offline = true;
  EXPECT_EQ(DecideRetryNote(facts), RetryNote::NoNetwork) << "no network explains it before the sender does";
}

TEST(AttachmentRetryNoteTest, EveryNoteHasAKeyAndALogWord) {
  for (const RetryNote note : {RetryNote::NoNetwork, RetryNote::SenderDirectOnly, RetryNote::Failed}) {
    EXPECT_NE(RetryNoteKey(note), nullptr);
    EXPECT_STRNE(RetryNoteWord(note), "none");
  }
  EXPECT_EQ(RetryNoteKey(RetryNote::None), nullptr);
  EXPECT_STREQ(RetryNoteWord(RetryNote::None), "none");
}

// The file ask (pp-cpp-comms projects/file-delivery § The file ask): the sender's answer, else that we asked.
TEST(AttachmentRetryNoteTest, FileAskSaysTheSendersAnswerBeforeThatWeAsked) {
  TranscriptFileAsk ask;
  EXPECT_EQ(DecideFileAskNote(ask).note_key, nullptr) << "never asked, no answer: the retry line stands";
  EXPECT_FALSE(DecideFileAskNote(ask).offer_ask);
  ask.can_ask = true;
  EXPECT_TRUE(DecideFileAskNote(ask).offer_ask);
  ask.asked_at = 1;
  EXPECT_STREQ(DecideFileAskNote(ask).note_key, "chat.attachment.ask_asked");
  ask.refusal = FileOfferResult::Busy;
  EXPECT_STREQ(DecideFileAskNote(ask).note_key, "chat.attachment.ask_busy") << "the answer outranks the ask";
  ask.refusal = FileOfferResult::Gone;
  EXPECT_STREQ(DecideFileAskNote(ask).note_key, "chat.attachment.ask_gone");
  ask.refusal = FileOfferResult::CannotPlace;
  EXPECT_STREQ(DecideFileAskNote(ask).note_key, "chat.attachment.ask_cannot_place");
  ask.refusal = FileOfferResult::Node;
  EXPECT_STREQ(DecideFileAskNote(ask).note_key, "chat.attachment.ask_asked") << "a place is no refusal";
}

TEST(AttachmentRetryNoteTest, FileAskErrorsAreWordedByCode) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  EXPECT_EQ(FileAskErrorText(static_cast<int32_t>(FileAskBlocked::SenderCannotAnswer)),
            Tr("chat.attachment.ask_error.unavailable"));
  EXPECT_EQ(FileAskErrorText(static_cast<int32_t>(FileAskBlocked::AskedToday)), Tr("chat.attachment.ask_error.today"));
  EXPECT_EQ(FileAskErrorText(static_cast<int32_t>(FileAskBlocked::NotReceived)), Tr("chat.attachment.ask_error.other"));
  EXPECT_EQ(FileAskErrorText(0), Tr("chat.attachment.ask_error.other")) << "any other code: the generic line";
  for (const char* key : {"chat.attachment.ask_error.unavailable", "chat.attachment.ask_error.today",
                          "chat.attachment.ask_error.other", "chat.attachment.ask_asked", "chat.attachment.ask"}) {
    EXPECT_NE(Tr(key), key) << key;
  }
}

} // namespace
} // namespace pp::dude::present
