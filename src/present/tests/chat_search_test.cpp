// Search inside a chat as its own part (ChatSearch), driven through a fake host: closed, it reads nothing and marks
// nothing; its close says where the focus goes. (Opening reads the chat through messaging: the wiring tests cover it.)
#include "present/chat/ChatSearch.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeSearchHost : public ChatSearchHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  bool MessagingIsReady() const override { return true; }
  void SearchRedecorate() override { ++redecorated; }
  ChatTranscriptScroller::JumpResult SearchJumpTo(const std::string& message_id) override {
    jumps.push_back(message_id);
    return ChatTranscriptScroller::JumpResult::Jumped;
  }

  int redecorated = 0;
  std::vector<std::string> jumps;
};

class ChatSearchTest : public ::testing::Test {
protected:
  FakeSearchHost host_;
  ChatScreenState chat_;
  ChatSearch search_{host_, chat_};
};

TEST_F(ChatSearchTest, ClosedItReadsNothingAndMarksNothing) {
  search_.OnQueryChanged();
  search_.OnEnter();
  search_.Tick();
  search_.OnRowsSynced(/*thread_changed=*/true, "chat-1", "", 0, /*rows_end_at_chat_end=*/true);
  search_.OnMessageDeleted("m1");
  search_.OnMessagesChanged();
  search_.Close();
  EXPECT_FALSE(search_.IsOpen());
  EXPECT_EQ(search_.Thread(), "");
  EXPECT_FALSE(search_.OpenOn(""));
  EXPECT_EQ(host_.redecorated, 0);
  EXPECT_TRUE(host_.jumps.empty());
  EXPECT_EQ(search_.FocusTarget(), std::nullopt);

  std::vector<MessageDisplayRow> rows(1);
  rows[0].message_id = "m1";
  rows[0].content_rml = "hello";
  search_.MarkRows(rows);
  EXPECT_STREQ(rows[0].content_rml.c_str(), "hello");
}

TEST_F(ChatSearchTest, ClosingFromTheBoxHandsTheFocusToTheComposerOnce) {
  chat_.search_open = true; // the bar still shows
  chat_.search_query = "old";
  search_.Close(/*refocus_composer=*/true);
  EXPECT_FALSE(chat_.search_open);
  EXPECT_STREQ(chat_.search_query.c_str(), "");
  EXPECT_EQ(host_.redecorated, 1) << "the tint goes from the rows shown";
  EXPECT_EQ(search_.FocusTarget(), std::optional<std::string>("draft-input"));
  search_.FocusMoved();
  EXPECT_EQ(search_.FocusTarget(), std::nullopt);
}

TEST_F(ChatSearchTest, AFocusRequestAsksForTheBox) {
  search_.FocusInput();
  EXPECT_EQ(search_.FocusTarget(), std::optional<std::string>("search-input"));
}

} // namespace
} // namespace pp::dude::present
