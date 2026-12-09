// A stranger's call counts like a message: the callee's chat gets one local "missed call" line (written once per call).
#include "feature/product/MakeCallFunctionalPorts.h"

#include "calls/testing/InMemoryCallStores.h"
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

TEST_F(MissedCallLineTest, AnUnansweredCallIsOneLocalLineWithAStableIdAndNoUnread) {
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
  auto thread = store_.GetThread(thread_id_);
  ASSERT_TRUE(thread && *thread);
  EXPECT_EQ((*thread)->unread_count, 0) << "as the blocked call's line";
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

// The one sign of a ring that ran out: the call store's own row for us says Missed.
TEST(RingRanOutHereTest, OnlyAMissedRowOfOursIsASign) {
  pp::calls::InMemoryCallSessionStore sessions;
  const std::string local = "account:me";
  auto put = [&](const std::string& call_id, const CallParticipantState state, const std::string& who = "account:me") {
    CallParticipant row;
    row.call_id = call_id;
    row.identity = who;
    row.state = state;
    ASSERT_TRUE(sessions.UpsertParticipant(row));
  };
  put("call:ran-out", CallParticipantState::Missed);
  put("call:ringing", CallParticipantState::Ringing);   // a caller who hung up, or another device took it
  put("call:invited", CallParticipantState::Invited);
  put("call:joined", CallParticipantState::Joined);
  put("call:declined", CallParticipantState::Declined);
  put("call:theirs", CallParticipantState::Missed, "account:other");
  EXPECT_TRUE(RingRanOutHere(sessions, "call:ran-out", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "call:ringing", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "call:invited", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "call:joined", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "call:declined", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "call:theirs", local)) << "someone else's row is no sign about us";
  EXPECT_FALSE(RingRanOutHere(sessions, "call:unknown", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "", local));
  EXPECT_FALSE(RingRanOutHere(sessions, "call:ran-out", ""));
}

} // namespace
} // namespace pbr
