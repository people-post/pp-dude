// A node invite and a node payment in the 1:1 chat (node-screens ND004): a card while it asks the person to act (Join /
// Not now, Pay…), a line once answered. Rows as pp-cpp-comms stores them (docs/contracts/NODE_INVITE.md).
#include "present/chat/NodeChatCards.h"

#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

TranscriptChatAction ActionOf(const std::string& type) {
  return {.label = "x", .message = {}, .payload = R"({"type":")" + type + R"(","relay_id":"relay:21"})"};
}

/** A system row of `control_type` with `actions` on it. */
ThreadMessage RowOf(const std::string& control_type, std::vector<TranscriptChatAction> actions) {
  ThreadMessage row;
  row.id = control_type + "-1";
  row.content_type = ChatContentType::System;
  row.payload_json = R"({"control_type":")" + control_type + R"(","detail":"{}"})";
  row.chat_actions = std::move(actions);
  return row;
}

class NodeChatCardsTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
    LocalizationService::Instance().SetPreferredLanguage("en");
  }
};

TEST_F(NodeChatCardsTest, AnInviteWaitingForUsIsACardWithJoinAndNotNow) {
  const auto card =
      NodeChatCardOf(RowOf("node_invite", {ActionOf("accept_node_invite"), ActionOf("decline_node_invite")}),
                     "Tom invited you to their node");
  ASSERT_TRUE(card);
  EXPECT_EQ(card->message_id, "node_invite-1");
  EXPECT_EQ(card->glyph, view::CardGlyph::Node);
  EXPECT_EQ(card->title, "Node invitation");
  EXPECT_EQ(card->body, "Tom invited you to their node");
  EXPECT_EQ(card->action_labels, (std::vector<std::string>{"Join", "Not now"}));
}

TEST_F(NodeChatCardsTest, AnAnsweredInviteAndOtherRowsAreLines) {
  EXPECT_FALSE(NodeChatCardOf(RowOf("node_invite", {}), "You joined Tom's node")) << "answered: its line";
  EXPECT_FALSE(NodeChatCardOf(RowOf("group_invite", {ActionOf("accept_group_invite")}), "x"))
      << "a group's card is the group's";
  EXPECT_FALSE(NodeChatCardOf(RowOf("relay_pay_seen", {}), "Payment seen · yours until 2027-03-06"));
}

TEST_F(NodeChatCardsTest, APaymentToMakeAndThePaidTimeEndingAreCardsWithPay) {
  const auto due = NodeChatCardOf(RowOf("relay_pay_card", {ActionOf("pay_node_relay")}), "Payment for Ann's node");
  ASSERT_TRUE(due);
  EXPECT_EQ(due->glyph, view::CardGlyph::Pay);
  EXPECT_EQ(due->title, "Node payment");
  EXPECT_EQ(due->action_labels, std::vector<std::string>{"Pay…"});
  const auto ending =
      NodeChatCardOf(RowOf("relay_pay_ending", {ActionOf("pay_node_relay")}), "Paid time ends on 2027-03-06");
  ASSERT_TRUE(ending);
  EXPECT_EQ(ending->body, "Paid time ends on 2027-03-06") << "the end as a date: the same on every day";
  EXPECT_FALSE(NodeChatCardOf(RowOf("relay_pay_card", {}), "Payment for Ann's node · received")) << "paid: its line";
}

} // namespace
} // namespace pp::dude::present
