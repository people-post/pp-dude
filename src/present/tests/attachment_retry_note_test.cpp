// What a failed attachment card says after Retry: the reason the app can tell, never the pre-tap line.
#include "present/AttachmentRetryNote.h"

#include <gtest/gtest.h>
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

} // namespace
} // namespace pp::dude::present
