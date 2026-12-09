// A stranger's call counts like a message: the callee's chat gets one local "missed call" line (written once per call).
#include "feature/product/MakeCallFunctionalPorts.h"

#include "conversation/testing/InMemoryConversationStore.h"
#include "conversation/PeerThreadLogic.h"
#include "foundation/i18n/LocalizationService.h"
#include "common/ValueJson.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pbr {
namespace {

constexpr const char* kCaller = "account:stranger";

MissedCall Missed(const std::string& call_id, const bool video = false, const bool declined = false) {
  MissedCall missed;
  missed.call_id = call_id;
  missed.video = video;
  missed.declined = declined;
  return missed;
}

class MissedCallLineTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    auto thread = ResolveDirectThreadForPeer(store_, kCaller, "", "");
    ASSERT_TRUE(thread) << thread.error().message;
    thread_id_ = *thread;
  }
  void TearDown() override { LocalizationService::Instance().SetPreferredLanguage("en"); }

  std::vector<ThreadMessage> Rows() { return store_.GetMessages(thread_id_).value(); }

  InMemoryConversationStore store_;
  std::string thread_id_;
};

TEST_F(MissedCallLineTest, AnUnansweredCallIsOneLocalLineWithAStableId) {
  auto words = RecordMissedCallLine(store_, thread_id_, Missed("call:1"), 1'000);
  ASSERT_TRUE(words);
  EXPECT_EQ(*words, std::optional<std::string>("Missed voice call")) << "the list's preview";
  const auto rows = Rows();
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].id, "call-missed:call:1");
  EXPECT_EQ(rows[0].id, MissedCallLineId("call:1"));
  EXPECT_EQ(rows[0].content_type, ChatContentType::System);
  EXPECT_EQ(rows[0].delivery, MessageDelivery::Local);
  EXPECT_FALSE(rows[0].relay_visible) << "never sent";
  EXPECT_EQ(rows[0].timestamp, 1'000);
  const auto payload = TryParseObject(rows[0].payload_json);
  ASSERT_TRUE(payload);
  EXPECT_EQ(payload->getString("control_type").value_or(""), "call_missed");
  const auto detail = TryParseObject(payload->getString("detail").value_or(""));
  ASSERT_TRUE(detail);
  EXPECT_EQ(detail->getString("call_id").value_or(""), "call:1") << "what the transcript matches the summary by";
}

TEST_F(MissedCallLineTest, TheLineIsNeverPartOfWhatAModelIsSent) {
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, Missed("call:1"), 1'000));
  const auto rows = Rows();
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_TRUE(IsLocalActionMessage(rows[0]));
}

TEST_F(MissedCallLineTest, TheEndSeenTwiceWritesOnce) {
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, Missed("call:1"), 1'000));
  auto again = RecordMissedCallLine(store_, thread_id_, Missed("call:1"), 9'000);
  ASSERT_TRUE(again);
  EXPECT_FALSE(again->has_value()) << "nothing to show again";
  const auto rows = Rows();
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].timestamp, 1'000) << "the first write stays";
}

TEST_F(MissedCallLineTest, EachCallHasItsOwnLine) {
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, Missed("call:1"), 1'000));
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, Missed("call:2"), 2'000));
  EXPECT_EQ(Rows().size(), 2u);
}

TEST_F(MissedCallLineTest, VideoAndDeclinedHaveTheirOwnWords) {
  auto video = RecordMissedCallLine(store_, thread_id_, Missed("call:v", /*video=*/true), 1'000);
  ASSERT_TRUE(video && *video);
  EXPECT_EQ(**video, "Missed video call");
  auto declined = RecordMissedCallLine(store_, thread_id_, Missed("call:d", false, /*declined=*/true), 2'000);
  ASSERT_TRUE(declined && *declined);
  EXPECT_EQ(**declined, "Declined voice call");
}

TEST_F(MissedCallLineTest, ThePreviewIsInTheReadersLanguage) {
  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  auto words = RecordMissedCallLine(store_, thread_id_, Missed("call:1"), 1'000);
  ASSERT_TRUE(words && *words);
  EXPECT_EQ(**words, "未接语音通话");
}

// The unread of a stranger's call: the missed line counts like a contact's missed call (the chat's OnInboundMessage
// Persisted does the counting, as the caller's summary would); marks in the row say what it added, for the summary.
Thread* UnreadOf(InMemoryConversationStore& store, const std::string& thread_id, Thread& out) {
  auto thread = store.GetThread(thread_id);
  if (!thread || !*thread) {
    return nullptr;
  }
  out = **thread;
  return &out;
}

TEST(MissedLineMarksTest, AMissedCallCountsAndNoticesWhenTheUserIsAway) {
  const auto marks = MissedLineMarksFor(/*declined=*/false, /*chat_is_open=*/false, /*user_attentive=*/false);
  EXPECT_TRUE(marks.counted);
  EXPECT_TRUE(marks.noticed);
}

TEST(MissedLineMarksTest, AMissedCallCountsWithoutANoticeWhenTheUserLooksAtAnotherChat) {
  const auto marks = MissedLineMarksFor(false, /*chat_is_open=*/false, /*user_attentive=*/true);
  EXPECT_TRUE(marks.counted);
  EXPECT_FALSE(marks.noticed);
}

TEST(MissedLineMarksTest, TheChatOpenInFrontOfTheUserDoesNotBecomeUnread) {
  const auto marks = MissedLineMarksFor(false, /*chat_is_open=*/true, /*user_attentive=*/true);
  EXPECT_FALSE(marks.counted);
  EXPECT_FALSE(marks.noticed);
}

TEST(MissedLineMarksTest, TheOpenChatOfAnAwayUserCountsAndNotices) {
  const auto marks = MissedLineMarksFor(false, /*chat_is_open=*/true, /*user_attentive=*/false);
  EXPECT_TRUE(marks.counted);
  EXPECT_TRUE(marks.noticed);
}

TEST(MissedLineMarksTest, ADeclinedCallIsQuietLikeItsSummary) {
  const auto marks = MissedLineMarksFor(/*declined=*/true, false, false);
  EXPECT_FALSE(marks.counted);
  EXPECT_FALSE(marks.noticed);
}

TEST_F(MissedCallLineTest, TheSummaryAfterAMissedCallLeavesOneUnreadAndOneNotice) {
  MissedCall missed = Missed("call:1");
  missed.counted = true;
  missed.noticed = true;
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, missed, 1'000));
  Thread thread;
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  thread.unread_count = 2; // the line's one, and the summary's the chat has just counted
  ASSERT_TRUE(store_.UpsertThread(thread));

  const auto undo = SettleSummaryAfterMissedLine(store_, thread_id_, "call:1", /*summary_counts_unread=*/true,
                                                 /*user_attentive=*/false);
  EXPECT_TRUE(undo.take_back_unread);
  EXPECT_TRUE(undo.swallow_notice) << "the line's notice was raised";
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  EXPECT_EQ(thread.unread_count, 1) << "one unread for the call";

  const auto again = SettleSummaryAfterMissedLine(store_, thread_id_, "call:1", true, false);
  EXPECT_FALSE(again.take_back_unread) << "taken back once";
  EXPECT_FALSE(again.swallow_notice);
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  EXPECT_EQ(thread.unread_count, 1);
}

TEST_F(MissedCallLineTest, ASummaryTheChatDidNotCountTakesNothingBack) {
  MissedCall missed = Missed("call:1");
  missed.counted = true;
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, missed, 1'000));
  Thread thread;
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  thread.unread_count = 1;
  ASSERT_TRUE(store_.UpsertThread(thread));
  const auto undo = SettleSummaryAfterMissedLine(store_, thread_id_, "call:1", /*summary_counts_unread=*/false, true);
  EXPECT_FALSE(undo.take_back_unread);
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  EXPECT_EQ(thread.unread_count, 1);
}

TEST_F(MissedCallLineTest, TheSummaryOfADeclinedCallOrAnotherCallChangesNothing) {
  MissedCall declined = Missed("call:d", false, /*declined=*/true); // not counted, not noticed
  ASSERT_TRUE(RecordMissedCallLine(store_, thread_id_, declined, 1'000));
  Thread thread;
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  thread.unread_count = 3;
  ASSERT_TRUE(store_.UpsertThread(thread));
  for (const std::string& id : {std::string("call:d"), std::string("call:none"), std::string("a message id")}) {
    const auto undo = SettleSummaryAfterMissedLine(store_, thread_id_, id, true, false);
    EXPECT_FALSE(undo.take_back_unread) << id;
    EXPECT_FALSE(undo.swallow_notice) << id;
  }
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  EXPECT_EQ(thread.unread_count, 3);
}

TEST_F(MissedCallLineTest, AnAnsweredCallHasNoLineSoItsSummaryChangesNothing) {
  Thread thread;
  ASSERT_TRUE(UnreadOf(store_, thread_id_, thread));
  thread.unread_count = 0;
  ASSERT_TRUE(store_.UpsertThread(thread));
  EXPECT_TRUE(Rows().empty());
  const auto undo = SettleSummaryAfterMissedLine(store_, thread_id_, "call:answered", true, false);
  EXPECT_FALSE(undo.take_back_unread);
  EXPECT_FALSE(undo.swallow_notice);
  EXPECT_TRUE(Rows().empty()) << "no row is made by the summary's arrival";
}

TEST(SummaryAfterMissedLineTest, WhatTheLineDidNotAddIsNotUndone) {
  EXPECT_FALSE(DecideAfterSummary({}, true, false).take_back_unread);
  EXPECT_FALSE(DecideAfterSummary({.counted = true, .noticed = false}, true, false).swallow_notice);
  EXPECT_FALSE(DecideAfterSummary({.counted = true, .noticed = true}, true, /*user_attentive=*/true).swallow_notice)
      << "no notice comes for the summary now";
  EXPECT_TRUE(DecideAfterSummary({.counted = true, .noticed = true}, true, false).swallow_notice);
}

} // namespace
} // namespace pbr
