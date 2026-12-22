// A stranger's ring: the callee's chat gets one display-only local "missed call" line (written once per call).
#include "product/MakeCallFunctionalPorts.h"
#include "delivery/types/MessageKinds.h"
#include "product/ProductStack.h"
#include "product/ProductOwners.h"
#include "common/runtime/AppRuntime.h"
#include "core/base/testing/TeardownLikeTheApp.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "platform/PlatformOpenFile.h"
#include "messaging/AttachmentPlatform.h"

#include "calls/testing/InMemoryCallStores.h"
#include "conversation/testing/InMemoryConversationStore.h"
#include "conversation/PeerThreadLogic.h"
#include "i18n/LocalizationService.h"
#include "common/ValueJson.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {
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
  // A type pp-cpp-comms does not declare: its chat shows it by its words (MK009), so it must always carry some.
  EXPECT_FALSE(rows[0].text.empty());
  EXPECT_TRUE(pp::delivery::InTimeline(rows[0], /*direct_thread=*/true));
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
  put("call:ringing", CallParticipantState::Ringing); // a caller who hung up, or another device took it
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

// The chat of a stranger's call is made and listed only when the local line is written (never when the ring appears).
class StrangerCallChatTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
    AppRuntime::Initialize(ProductRuntimeConfig());
    data_dir_ = std::filesystem::temp_directory_path() / ("pp_stranger_chat_" + util::GenerateUuid());
    std::filesystem::create_directories(data_dir_);
    stack_ = std::make_unique<ProductStack>(ProductStack::LanDiscoveryStart::Closed);
    stack_->ApplyAccountNetworkGates(false); // isolated profile: no mesh or relay inbox polling
    ASSERT_TRUE(secrets_.Initialize(data_dir_.string()));
    stack_->BindSecrets(secrets_);
    ASSERT_TRUE(stack_->OpenProfile(HubSettings{}, data_dir_.string()));
    ASSERT_TRUE(secrets_.Unlock(SecretText("1234")));
  }
  void TearDown() override {
    test::FreeLikeTheApp(stack_);
    secrets_.Shutdown();
    SetAttachmentPlatform({});
    SetPlatformOpenFileSoundHooks({}, {});
    AppRuntime::Shutdown();
    std::filesystem::remove_all(data_dir_);
  }

  IThreadStore& Store() { return stack_->Hub().Store(); }
  size_t ThreadCount() {
    const auto threads = Store().ListThreads();
    EXPECT_TRUE(threads) << (threads ? "" : threads.error().message);
    return threads ? threads->size() : 0;
  }
  size_t ListedCount() {
    const auto listed = stack_->Hub().Inbox().ListThreads();
    return listed ? listed->size() : 0;
  }
  std::optional<Thread> TheThread() {
    const auto all = Store().ListThreads();
    EXPECT_TRUE(all) << (all ? "" : all.error().message);
    return all && all->size() == 1 ? std::optional<Thread>((*all)[0]) : std::nullopt;
  }

  std::filesystem::path data_dir_;
  ProfileSecretsEngine secrets_;
  std::unique_ptr<ProductStack> stack_;
};

TEST_F(StrangerCallChatTest, ARingThatNeverWritesALineMakesNoChatAndListsNothing) {
  // A caller who hangs up, or a call answered on another device: the presenter never reaches the writer.
  EXPECT_EQ(ThreadCount(), 0u);
  EXPECT_EQ(ListedCount(), 0u);
}

TEST_F(StrangerCallChatTest, ADeclinedOrRanOutCallMakesTheChatListsItAndHasTheOneLine) {
  RecordMissedStrangerCall(stack_->Hub(), kCaller, Missed("call:1", false, /*declined=*/true));
  const auto thread = TheThread();
  ASSERT_TRUE(thread.has_value()) << "made when the line is written";
  EXPECT_TRUE(thread->listed);
  EXPECT_EQ(ListedCount(), 1u);
  const auto rows = Store().GetMessages(thread->id).value();
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].id, MissedCallLineId("call:1"));
  EXPECT_EQ(thread->unread_count, 0);
}

TEST_F(StrangerCallChatTest, TheSameCallToldTwiceKeepsOneLine) {
  RecordMissedStrangerCall(stack_->Hub(), kCaller, Missed("call:1"));
  RecordMissedStrangerCall(stack_->Hub(), kCaller, Missed("call:1"));
  const auto thread = TheThread();
  ASSERT_TRUE(thread.has_value());
  EXPECT_EQ(Store().GetMessages(thread->id).value().size(), 1u);
}

// Add / Block live in the chat's bar and in the contact card, not on the ring: neither needs a chat before the person
// acts. Opening the chat is the person's own action and lists it (InboxController::OpenThread).
TEST_F(StrangerCallChatTest, OpeningAChatListsItWithoutAnyLine) {
  auto thread = ResolveDirectThreadForPeer(Store(), kCaller, "", "");
  ASSERT_TRUE(thread);
  EXPECT_EQ(ListedCount(), 0u) << "made unlisted";
  ASSERT_TRUE(stack_->Hub().Inbox().OpenThread(*thread));
  EXPECT_EQ(ListedCount(), 1u);
}

} // namespace
} // namespace pp::dude::product
