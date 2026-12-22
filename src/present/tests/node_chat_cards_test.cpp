// A node relay's rows in the 1:1 chat (node-screens ND004), worded here from pp-cpp-comms' data (NodeRelayLines): a card
// while it asks the person to act (Join / Not now, Pay…), else its line; the paid time ending counts its days.
#include "present/chat/NodeChatCards.h"

#include "common/ValueJson.h"
#include "delivery/types/NodeRelayLines.h"
#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

namespace line = delivery::node_relay_line;

constexpr int64_t kDay = 24LL * 60 * 60 * 1000;
constexpr int64_t kNow = 1803859200000; // 2027-03-01T00:00:00Z
const std::string kRelay = RelayId::FromRaw(std::vector<uint8_t>(pp::core::kRelayIdBytes, 0x22)).value().ToString();

std::string NameOf(const std::string& account) {
  return account == "account:tom" ? "Tom" : account == "account:ann" ? "Ann" : "";
}

TranscriptChatAction ActionOf(const char* type) {
  return {.label = "", .message = {}, .payload = std::string(R"({"type":")") + type + R"(","relay_id":"x"})"};
}

/** A row as pp-cpp-comms stores it: its control type, the data, and the opening's own marks. */
ThreadMessage RowOf(const char* control_type, Object detail, std::vector<TranscriptChatAction> actions = {},
                    const std::optional<bool> to_us = std::nullopt, const std::string& state = {}) {
  detail.set("relay_id", kRelay);
  Object payload;
  payload.set("control_type", control_type);
  payload.set("detail", DumpJson(detail));
  if (to_us) {
    payload.set(line::kToUsKey, *to_us);
  }
  if (!state.empty()) {
    payload.set(line::kLineKey, state);
  }
  ThreadMessage row;
  row.id = std::string(control_type) + "-1";
  row.content_type = ChatContentType::System;
  row.payload_json = DumpJson(payload);
  row.chat_actions = std::move(actions);
  return row;
}

ThreadMessage InviteRow(const bool to_us, const std::string& state, std::vector<TranscriptChatAction> actions = {}) {
  Object invite;
  invite.set("provider", "account:tom");
  invite.set("expires_at", kNow + 90 * kDay);
  Object detail;
  detail.set("invitee", "account:ann");
  detail.set("invite", invite);
  return RowOf(line::kInviteControlType, detail, std::move(actions), to_us, state);
}

Object PayDetail() {
  Object detail;
  detail.set("owner", "account:tom");
  return detail;
}

std::string LineOf(const std::optional<view::TranscriptBody>& body) {
  const auto* shown = body ? std::get_if<view::TranscriptSystemLine>(&*body) : nullptr;
  return shown ? shown->text : "<not a line>";
}

const view::TranscriptActionCard* CardOf(const std::optional<view::TranscriptBody>& body) {
  return body ? std::get_if<view::TranscriptActionCard>(&*body) : nullptr;
}

class NodeChatCardsTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
  }
  std::optional<view::TranscriptBody> Row(const ThreadMessage& message, const int64_t now = kNow) {
    return NodeChatRowOf(message, NameOf, now);
  }
};

TEST_F(NodeChatCardsTest, AnInviteWaitingForUsIsACardWithJoinAndNotNow) {
  const auto body = Row(InviteRow(true, "", {ActionOf(line::kJoinActionType), ActionOf(line::kNotNowActionType)}));
  const view::TranscriptActionCard* card = CardOf(body);
  ASSERT_NE(card, nullptr);
  EXPECT_EQ(card->glyph, view::CardGlyph::Node);
  EXPECT_FALSE(card->ours);
  EXPECT_EQ(card->title, "Node invitation");
  EXPECT_EQ(card->body, "Tom invited you to their node");
  EXPECT_EQ(card->action_labels, (std::vector<std::string>{"Join", "Not now"}));
}

TEST_F(NodeChatCardsTest, EachSideOfAnInviteSaysItsState) {
  EXPECT_EQ(LineOf(Row(InviteRow(true, "joined"))), "You joined Tom's node");
  EXPECT_EQ(LineOf(Row(InviteRow(true, "not_now"))), "You said not now to Tom's node");
  EXPECT_EQ(LineOf(Row(InviteRow(true, "ended"))), "Tom's node invite ended");
  EXPECT_EQ(LineOf(Row(InviteRow(false, ""))), "You invited Ann to your node");
  EXPECT_EQ(LineOf(Row(InviteRow(false, "joined"))), "Ann joined your node");
  EXPECT_EQ(LineOf(Row(InviteRow(false, "ended"))), "Your node invite to Ann ended");
}

TEST_F(NodeChatCardsTest, APaymentToMakeIsACardWithPayAndItsAmount) {
  Object detail = PayDetail();
  detail.set("state", "pending");
  detail.set("amount", "500");
  detail.set("network", "pp-devnet");
  detail.set("payable", true);
  const auto body = Row(RowOf(line::kPayCardControlType, detail, {ActionOf(line::kPayActionType)}));
  const view::TranscriptActionCard* card = CardOf(body);
  ASSERT_NE(card, nullptr);
  EXPECT_EQ(card->glyph, view::CardGlyph::Pay);
  EXPECT_EQ(card->title, "Node payment");
  EXPECT_NE(card->body.find("Tom's node"), std::string::npos) << card->body;
  EXPECT_NE(card->body.find("500"), std::string::npos) << "the amount, in the app's words: " << card->body;
  EXPECT_EQ(card->action_labels, std::vector<std::string>{"Pay…"});

  detail.set("state", "credited");
  EXPECT_NE(LineOf(Row(RowOf(line::kPayCardControlType, detail))).find("received"), std::string::npos)
      << "paid: its line";
}

TEST_F(NodeChatCardsTest, ThePaidTimeEndingCountsItsDaysWhenShown) {
  Object detail = PayDetail();
  detail.set("until", kNow + 5 * kDay);
  const ThreadMessage ending = RowOf(line::kPayEndingControlType, detail, {ActionOf(line::kPayActionType)});
  const auto shown = Row(ending);
  const view::TranscriptActionCard* card = CardOf(shown);
  ASSERT_NE(card, nullptr);
  EXPECT_EQ(card->body, "Paid time ends in 5 days");
  const auto a_day_later = Row(ending, kNow + 4 * kDay + 1);
  ASSERT_NE(CardOf(a_day_later), nullptr);
  EXPECT_EQ(CardOf(a_day_later)->body, "Paid time ends in 1 day");
  const auto past = Row(ending, kNow + 6 * kDay);
  ASSERT_NE(CardOf(past), nullptr);
  EXPECT_EQ(CardOf(past)->body, "Paid time ended");
}

TEST_F(NodeChatCardsTest, SeenAndStopsAreLinesWithTheirDates) {
  Object seen = PayDetail();
  seen.set("until", kNow + 30 * kDay);
  EXPECT_EQ(LineOf(Row(RowOf(line::kPaySeenControlType, seen))), "Payment seen · yours until 2027-03-31");
  Object stops = PayDetail();
  stops.set("until", kNow + 10 * kDay);
  EXPECT_EQ(LineOf(Row(RowOf(line::kNodeStopsControlType, stops))), "Tom's node stops on 2027-03-11");
}

TEST_F(NodeChatCardsTest, AnotherRowIsNotANodes) {
  ThreadMessage group = InviteRow(true, "");
  group.payload_json = R"({"control_type":"group_invite"})";
  EXPECT_FALSE(Row(group));
}

} // namespace
} // namespace pp::dude::present
