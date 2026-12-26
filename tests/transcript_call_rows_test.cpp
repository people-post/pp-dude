// A call summary is drawn as a pill with an icon on the starter's side, not as a centered system line.
#include "calls/CallControlCodec.h"
#include "calls_binding/CallMessages.h"
#include "calls/CallTypes.h"
#include "common/ValueJson.h"
#include "storage/SqliteThreadStore.h"
#include "core/net/testing/MockOrgBackendClients.h"
#include "core/people/ContactsStore.h"
#include "core/people/DirectoryShadowCache.h"
#include "messaging/testing/TranscriptHarness.h"
#include "present/chat/TranscriptRml.h"
#include "common/Utilities.h"
#include "delivery/types/SystemControl.h"
#include "i18n/LocalizationService.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <gtest/gtest.h>
#include <memory>

namespace pbr {
namespace {

namespace calls_binding = ::pp::calls_binding;

ByteVector TestDek() {
  ByteVector dek(32);
  for (size_t i = 0; i < dek.size(); ++i) {
    dek[i] = static_cast<uint8_t>(0xd0 + i);
  }
  return dek;
}

class TranscriptCallRowsTest : public ::testing::Test {
protected:
  void SetUp() override {
    data_dir_ = std::filesystem::temp_directory_path() / ("pp_call_rows_" + util::GenerateUuid());
    std::filesystem::remove_all(data_dir_);
    store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
    ASSERT_TRUE(store_->SetDek(TestDek()));
    contacts_ = std::make_unique<ContactsStore>(data_dir_.string());
    shadows_ = std::make_unique<DirectoryShadowCache>(directory_);
    inbox_ = std::make_unique<TranscriptHarness>(*store_, *contacts_, *shadows_);
    // The calls family as the app registers it: owns call control messages, no line of its own here.
    SystemControlFamily call;
    call.name = "call";
    call.owns = [](const ThreadMessage& m) { return m.payload_json.find("call_") != std::string::npos; };
    call.on_lane = [](const ThreadMessage& m) { return m.payload_json.find("call_summary") == std::string::npos; };
    controls_.Bind(call);
    inbox_->SetSystemControls(&controls_);
    Thread thread;
    thread.id = "thread-calls";
    thread.kind = ThreadKind::Direct;
    thread.title = "Peer";
    thread.updated_at = 1;
    ASSERT_TRUE(store_->UpsertThread(thread));
  }

  void TearDown() override {
    inbox_.reset();
    shadows_.reset();
    contacts_.reset();
    store_.reset();
    std::filesystem::remove_all(data_dir_);
  }

  // Appends a call summary written by `sender` and returns that row as rendered.
  MessageDisplayRow Row(const std::string& sender, CallMediaMode mode, CallOutcome outcome,
                        std::optional<int64_t> duration_ms, bool group = false, bool started = false,
                        std::optional<MessageTransport> transport = MessageTransport::Direct) {
    CallSummaryDetail detail;
    detail.call_id = "call:" + util::GenerateUuid();
    detail.media_mode = mode;
    detail.outcome = outcome;
    detail.duration_ms = duration_ms;
    detail.group = group;
    detail.started = started;
    auto encoded = CallControlCodec::EncodeSummary(detail);
    EXPECT_TRUE(encoded);
    const ThreadMessage built = calls_binding::CallMessageOf({.type = CallControlType::CallSummary,
                                                              .detail_json = encoded ? *encoded : std::string("{}"),
                                                              .words = "call",
                                                              .from = sender},
                                                             "thread-calls");
    ThreadMessage message = built;
    message.id = "row-" + util::GenerateUuid();
    message.timestamp = util::NowUnixMs();
    message.transport = transport;
    EXPECT_TRUE(store_->AppendMessage(message));
    for (const MessageDisplayRow& row : RenderTranscript(inbox_->BuildTranscript("thread-calls"), inbox_->Facts())) {
      if (std::string(row.message_id.c_str()) == message.id) {
        return row;
      }
    }
    return MessageDisplayRow{};
  }

  std::filesystem::path data_dir_;
  MockDirectoryClient directory_;
  SystemControlRegistry controls_;
  std::unique_ptr<SqliteThreadStore> store_;
  std::unique_ptr<ContactsStore> contacts_;
  std::unique_ptr<DirectoryShadowCache> shadows_;
  std::unique_ptr<TranscriptHarness> inbox_;
};

TEST_F(TranscriptCallRowsTest, OurVoiceCallIsAPillOnOurSideWithThePhoneIcon) {
  const MessageDisplayRow row = Row(kLocalSelfContactId, CallMediaMode::Voice, CallOutcome::Completed, 71'000);
  const std::string rml = row.content_rml.c_str();
  EXPECT_EQ(std::string(row.row_class.c_str()), "message-row-user");
  EXPECT_NE(rml.find("chat-call-row"), std::string::npos) << rml;
  EXPECT_NE(rml.find("../icons/v2/phone-outgoing.svg"), std::string::npos) << rml;
  EXPECT_NE(rml.find("1:11"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("通话"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("chat-system-line"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("muted"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, TheirVideoCallSitsOnTheirSideWithTheIncomingCamera) {
  const MessageDisplayRow row = Row("account:peer", CallMediaMode::Video, CallOutcome::Completed, 56'000);
  const std::string rml = row.content_rml.c_str();
  EXPECT_EQ(std::string(row.row_class.c_str()), "message-row-peer");
  EXPECT_NE(rml.find("../icons/v2/video-incoming.svg"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("phone-"), std::string::npos) << rml;
  EXPECT_NE(rml.find(">0:56<"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, AGroupCallSomeoneElseStartedSitsOnTheirSide) {
  // A group summary is written by this device (sender = self); the side is who started the call.
  const MessageDisplayRow row = Row(kLocalSelfContactId, CallMediaMode::Voice, CallOutcome::Missed, std::nullopt,
                                    /*group=*/true, /*started=*/false);
  EXPECT_EQ(std::string(row.row_class.c_str()), "message-row-peer");
  const MessageDisplayRow ours =
      Row(kLocalSelfContactId, CallMediaMode::Voice, CallOutcome::Completed, 30'000, /*group=*/true, /*started=*/true);
  EXPECT_EQ(std::string(ours.row_class.c_str()), "message-row-user");
}

TEST_F(TranscriptCallRowsTest, AMissedCallIsMutedAndHasNoDuration) {
  const MessageDisplayRow row = Row("account:peer", CallMediaMode::Voice, CallOutcome::Missed, std::nullopt);
  const std::string rml = row.content_rml.c_str();
  EXPECT_NE(rml.find("../icons/v2/phone-x.svg"), std::string::npos) << rml;
  EXPECT_NE(rml.find("chat-call-row muted"), std::string::npos) << rml;
  // No duration: the only clock is the message time, in its own span.
  const size_t time_at = rml.find("<span class=\"chat-call-row-time\">");
  ASSERT_NE(time_at, std::string::npos) << rml;
  EXPECT_EQ(rml.find(':'), rml.find(':', time_at)) << rml;
}

TEST_F(TranscriptCallRowsTest, EveryCallRowShowsTheMessageTimeAfterItsText) {
  const std::string time_span = "<span class=\"chat-call-row-time\">";
  const std::string missed =
      std::string(Row("account:peer", CallMediaMode::Voice, CallOutcome::Missed, std::nullopt).content_rml.c_str());
  EXPECT_NE(missed.find(time_span), std::string::npos) << missed;
  const std::string connected =
      std::string(Row("account:peer", CallMediaMode::Voice, CallOutcome::Completed, 192'000).content_rml.c_str());
  const size_t duration_at = connected.find(">3:12<");
  const size_t connected_time_at = connected.find(time_span);
  ASSERT_NE(duration_at, std::string::npos) << connected;
  ASSERT_NE(connected_time_at, std::string::npos) << connected;
  EXPECT_LT(duration_at, connected_time_at) << connected;
}

// A connected call row shows the route its record travelled (its own transport, which may differ from the call's audio
// path), right before the time. The Row() helper stores the transport it is given, so these assert the positive cases.
TEST_F(TranscriptCallRowsTest, AConnectedDirectRecordShowsTheDirectIconBeforeTheTime) {
  const std::string rml = std::string(
      Row("account:peer", CallMediaMode::Voice, CallOutcome::Completed, 5'000, false, false, MessageTransport::Direct)
          .content_rml.c_str());
  const size_t icon = rml.find("route-direct.svg");
  const size_t time = rml.find("chat-call-row-time");
  ASSERT_NE(icon, std::string::npos) << rml;
  ASSERT_NE(time, std::string::npos) << rml;
  EXPECT_LT(rml.find("chat-call-row-text"), icon) << rml;
  EXPECT_LT(icon, time) << rml;
  EXPECT_EQ(rml.find("route-relay.svg"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, AConnectedRelayRecordShowsTheRelayIcon) {
  const std::string rml = std::string(
      Row("account:peer", CallMediaMode::Voice, CallOutcome::Completed, 5'000, false, false, MessageTransport::Relay)
          .content_rml.c_str());
  EXPECT_NE(rml.find("route-relay.svg"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("route-direct.svg"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, AConnectedGroupCallAlwaysShowsTheRelayIcon) {
  const std::string rml = std::string(Row("account:peer", CallMediaMode::Voice, CallOutcome::Completed, 5'000,
                                          /*group=*/true, false, MessageTransport::Direct)
                                          .content_rml.c_str());
  EXPECT_NE(rml.find("route-relay.svg"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("route-direct.svg"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, AMissedCallShowsNoRouteIcon) {
  const std::string rml = std::string(Row("account:peer", CallMediaMode::Voice, CallOutcome::Missed, std::nullopt,
                                          false, false, MessageTransport::Relay)
                                          .content_rml.c_str());
  EXPECT_NE(rml.find("chat-call-row"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("route-"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, ADeclinedOrCancelledOrFailedCallShowsNoRouteIcon) {
  for (const CallOutcome outcome : {CallOutcome::Declined, CallOutcome::Cancelled, CallOutcome::Failed}) {
    const std::string rml = std::string(
        Row("account:peer", CallMediaMode::Voice, outcome, std::nullopt, false, false, MessageTransport::Direct)
            .content_rml.c_str());
    EXPECT_NE(rml.find("chat-call-row"), std::string::npos) << rml;
    EXPECT_EQ(rml.find("route-"), std::string::npos) << rml;
  }
}

TEST_F(TranscriptCallRowsTest, AConnectedCallWithNoTransportShowsNoRouteIcon) {
  for (const std::optional<MessageTransport> transport :
       {std::optional<MessageTransport>(), std::optional<MessageTransport>(MessageTransport::Local)}) {
    const std::string rml =
        std::string(Row("account:peer", CallMediaMode::Voice, CallOutcome::Completed, 5'000, false, false, transport)
                        .content_rml.c_str());
    EXPECT_NE(rml.find("chat-call-row"), std::string::npos) << rml;
    EXPECT_EQ(rml.find("route-"), std::string::npos) << rml;
  }
}

TEST_F(TranscriptCallRowsTest, ADirectVoiceRecordCallsBackWithVoice) {
  const std::string rml =
      std::string(Row("account:peer", CallMediaMode::Voice, CallOutcome::Missed, std::nullopt).content_rml.c_str());
  EXPECT_NE(rml.find("call_back('0')"), std::string::npos) << rml;
  EXPECT_NE(rml.find("chat-call-row--tappable"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, ADirectVideoRecordCallsBackWithVideo) {
  const std::string rml =
      std::string(Row(kLocalSelfContactId, CallMediaMode::Video, CallOutcome::Completed, 9'000).content_rml.c_str());
  EXPECT_NE(rml.find("call_back('1')"), std::string::npos) << rml;
  EXPECT_NE(rml.find("chat-call-row--tappable"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, AGroupRecordIsInert) {
  const std::string rml =
      std::string(Row(kLocalSelfContactId, CallMediaMode::Voice, CallOutcome::Missed, std::nullopt, /*group=*/true)
                      .content_rml.c_str());
  EXPECT_NE(rml.find("chat-call-row"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("call_back"), std::string::npos) << rml;
  EXPECT_EQ(rml.find("--tappable"), std::string::npos) << rml;
}

TEST_F(TranscriptCallRowsTest, ARecordInAGroupThreadIsInertEvenIfTheRowIsNotMarkedGroup) {
  CallSummaryDetail detail;
  detail.call_id = "call:x";
  detail.media_mode = CallMediaMode::Voice;
  detail.outcome = CallOutcome::Missed;
  auto encoded = CallControlCodec::EncodeSummary(detail);
  ASSERT_TRUE(encoded);
  const ThreadMessage built = calls_binding::CallMessageOf(
      {.type = CallControlType::CallSummary, .detail_json = *encoded, .words = "call", .from = "account:peer"},
      "thread-calls");
  ThreadMessage message = built;
  message.id = "row-in-group";
  message.timestamp = util::NowUnixMs();
  ASSERT_TRUE(store_->AppendMessage(message));
  TranscriptFacts facts = inbox_->Facts();
  facts.thread_is_group = true;
  bool found = false;
  for (const MessageDisplayRow& row : RenderTranscript(inbox_->BuildTranscript("thread-calls"), facts)) {
    if (std::string(row.message_id.c_str()) == message.id) {
      found = true;
      EXPECT_EQ(std::string(row.content_rml.c_str()).find("call_back"), std::string::npos);
    }
  }
  EXPECT_TRUE(found);
}

// Kenneth 2026-11-12: a call record row opens no message menu (one tap calls back). ChatController::IsCallRecord asks
// CallSummaryRowOf, ChatMenus::ForRequest returns an empty menu for it; ForRequest needs a live facade, so its order is
// pinned by source like the other menu rules.
ThreadMessage CallRecordMessage(const CallMediaMode mode, const CallOutcome outcome,
                                const std::optional<int64_t> duration_ms) {
  CallSummaryDetail detail;
  detail.call_id = "call:record";
  detail.media_mode = mode;
  detail.outcome = outcome;
  detail.duration_ms = duration_ms;
  auto encoded = CallControlCodec::EncodeSummary(detail);
  EXPECT_TRUE(encoded);
  const ThreadMessage built = calls_binding::CallMessageOf({.type = CallControlType::CallSummary,
                                                            .detail_json = encoded ? *encoded : std::string("{}"),
                                                            .words = "call",
                                                            .from = "account:peer"},
                                                           "thread-calls");
  return built;
}

TEST(CallRecordMenuTest, VoiceVideoAndMissedRecordsAreCallRecordsAndTextIsNot) {
  EXPECT_TRUE(calls_binding::CallSummaryRowOf(CallRecordMessage(CallMediaMode::Voice, CallOutcome::Completed, 71'000)));
  EXPECT_TRUE(calls_binding::CallSummaryRowOf(CallRecordMessage(CallMediaMode::Video, CallOutcome::Completed, 56'000)));
  EXPECT_TRUE(
      calls_binding::CallSummaryRowOf(CallRecordMessage(CallMediaMode::Voice, CallOutcome::Missed, std::nullopt)));
  ThreadMessage text;
  text.content_type = ChatContentType::Text;
  text.text = "hello";
  EXPECT_FALSE(calls_binding::CallSummaryRowOf(text));
  ThreadMessage card;
  card.content_type = ChatContentType::ContactCard;
  EXPECT_FALSE(calls_binding::CallSummaryRowOf(card));
}

TEST(CallRecordMenuTest, TheMessageMenuIsEmptyForACallRecordBeforeAnythingIsOffered) {
  const auto read = [](const std::string& path) {
    std::ifstream in(std::string(PP_SOURCE_DIR) + path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::string source = text.str();
    std::erase(source, '\r');
    return source;
  };
  const std::string menus = read("/src/present/chat/ChatMenus.cpp");
  const size_t start = menus.find("std::vector<ContextMenuAction> ChatMenus::ForRequest(");
  ASSERT_NE(start, std::string::npos);
  const std::string body = menus.substr(start, menus.find("\n}\n", start) - start);
  const size_t guard = body.find("if (host_.IsCallRecord(message_id)) {\n    return actions;");
  ASSERT_NE(guard, std::string::npos);
  EXPECT_LT(guard, body.find("QuickReactions(")) << "before the reactions";
  EXPECT_LT(guard, body.find("\"reply_message\""));
  EXPECT_LT(guard, body.find("\"delete_message\""));
  const std::string controller = read("/src/present/chat/ChatController.cpp");
  const size_t is_record = controller.find("bool ChatController::IsCallRecord(");
  ASSERT_NE(is_record, std::string::npos);
  EXPECT_NE(controller.find("calls_binding::CallSummaryRowOf(", is_record), std::string::npos);
}

// A stranger's call that rang and was not answered here leaves a local line; the caller's own summary of the same call
// (which may arrive later) says it too, so only one of the two is drawn.
namespace {

ThreadMessage MissedLine(const std::string& call_id, const bool video, const bool declined) {
  Object detail;
  detail.set("call_id", call_id);
  detail.set("video", static_cast<int64_t>(video ? 1 : 0));
  detail.set("declined", static_cast<int64_t>(declined ? 1 : 0));
  Object payload;
  payload.set("control_type", "call_missed");
  payload.set("detail", DumpJson(detail));
  ThreadMessage line;
  line.id = "call-missed:" + call_id;
  line.sender_contact_id = kLocalSelfContactId;
  line.content_type = ChatContentType::System;
  line.payload_json = DumpJson(payload);
  line.timestamp = 1'000;
  return line;
}

TranscriptRow SummaryRow(const std::string& call_id) {
  CallSummaryDetail detail;
  detail.call_id = call_id;
  detail.media_mode = CallMediaMode::Voice;
  detail.outcome = CallOutcome::Missed;
  auto encoded = CallControlCodec::EncodeSummary(detail);
  EXPECT_TRUE(encoded);
  const ThreadMessage built = calls_binding::CallMessageOf({.type = CallControlType::CallSummary,
                                                            .detail_json = encoded ? *encoded : std::string("{}"),
                                                            .words = "call",
                                                            .from = "account:peer"},
                                                           "thread-calls");
  TranscriptRow row;
  row.message = built;
  row.message.id = "summary-" + call_id;
  row.message.timestamp = 2'000;
  row.control = true;
  return row;
}

std::string AllRml(const std::vector<MessageDisplayRow>& rows) {
  std::string all;
  for (const MessageDisplayRow& row : rows) {
    all += row.content_rml.c_str();
  }
  return all;
}

} // namespace

TEST(TranscriptMissedCallLineTest, TheLocalLineIsWordedFromItsPayload) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  TranscriptRow missed;
  missed.message = MissedLine("call:1", /*video=*/true, /*declined=*/false);
  const std::string rml = AllRml(RenderTranscript({missed}, TranscriptFacts{}));
  EXPECT_NE(rml.find("Missed video call"), std::string::npos) << rml;
  TranscriptRow declined;
  declined.message = MissedLine("call:2", false, /*declined=*/true);
  EXPECT_NE(AllRml(RenderTranscript({declined}, TranscriptFacts{})).find("Declined voice call"), std::string::npos);
  LocalizationService::Instance().SetPreferredLanguage("zh-Hans");
  EXPECT_NE(AllRml(RenderTranscript({missed}, TranscriptFacts{})).find("未接视频通话"), std::string::npos);
  LocalizationService::Instance().SetPreferredLanguage("en");
}

TEST(TranscriptMissedCallLineTest, TheCallersSummaryOfTheSameCallLeavesOneRow) {
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  TranscriptRow missed;
  missed.message = MissedLine("call:1", false, false);
  const auto both = RenderTranscript({missed, SummaryRow("call:1")}, TranscriptFacts{});
  ASSERT_EQ(both.size(), 1u) << AllRml(both);
  EXPECT_NE(std::string(both[0].content_rml.c_str()).find("chat-call-row"), std::string::npos) << "the summary's row";
  // Either order in the list.
  EXPECT_EQ(RenderTranscript({SummaryRow("call:1"), missed}, TranscriptFacts{}).size(), 1u);
  // Another call's summary does not hide it.
  EXPECT_EQ(RenderTranscript({missed, SummaryRow("call:other")}, TranscriptFacts{}).size(), 2u);
  // Alone, it is drawn.
  EXPECT_EQ(RenderTranscript({missed}, TranscriptFacts{}).size(), 1u);
}

} // namespace
} // namespace pbr
