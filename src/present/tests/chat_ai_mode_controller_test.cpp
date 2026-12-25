// The chat's AI mode in the composer (ChatAiModeController), driven through its ports as ChatController drives it:
// - Only me never takes the chat's `@ai` text path, so no wording of the question can make it a share;
// - the mode and an edit do not mix;
// - a question never stays where Enter would send it to the chat's people: switched off, its chat left, a phone's
//   Back to Chats, a profile reset;
// - without a model nothing is sent and the question stays;
// - a put-back's literal goes while the mode is on, and Escape stops a running answer before it leaves the mode.
#include "present/chat/ChatAiModeController.h"

#include "messaging/AtAiParser.h"

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

using pp::messaging::AtAiMode;
using pp::messaging::ParseAtAiPrefix;

class ChatAiModeControllerTest : public ::testing::Test {
protected:
  ChatAiModeControllerTest() : mode_(Ports()) {}

  ChatAiModePorts Ports() {
    ChatAiModePorts p;
    p.active_thread = [this] { return thread_; };
    p.offered = [this] { return offered_; };
    p.draft = [this] { return draft_; };
    p.set_draft = [this](const std::string& text) { draft_ = text; };
    p.no_model = [this] { return no_model_; };
    p.show_model_setup = [this] { ++setup_hints_; };
    p.editing = [this] { return editing_; };
    p.cancel_edit = [this] {
      editing_ = false;
      draft_ = draft_before_edit_;
    };
    p.answer_pending = [this] { return answer_pending_; };
    p.with_quote = [](const std::string& question) { return question; };
    p.ask_locally = [this](const std::string& thread_id, const std::string& question) {
      asked_locally_.emplace_back(thread_id, question);
      draft_.clear(); // ChatController clears the field once the question is taken
    };
    p.send_shared = [this](const std::string& text) {
      sent_shared_.push_back(text);
      draft_.clear();
    };
    p.changed = [] {};
    return p;
  }

  /** What Enter does in the composer: the field's text, in the mode. */
  void Type(const std::string& text) { draft_ = text; }
  bool Send() { return mode_.Send(draft_); }

  std::string thread_ = "chat-ann";
  bool offered_ = true;
  std::string draft_;
  bool no_model_ = false;
  int setup_hints_ = 0;
  bool editing_ = false;
  std::string draft_before_edit_;
  bool answer_pending_ = false;
  std::vector<std::pair<std::string, std::string>> asked_locally_;
  std::vector<std::string> sent_shared_;
  ChatAiModeController mode_;
};

// 1. "@ai share …" reads as a share: Only me's question goes to this device's AI as it is, whatever its words.
TEST_F(ChatAiModeControllerTest, OnlyMeNeverSharesWhateverTheQuestionSays) {
  mode_.Enter();
  ASSERT_TRUE(mode_.On());
  ASSERT_EQ(mode_.Level(), AiModeLevel::OnlyMe);
  for (const std::string& question :
       {std::string("share some tips for the trip"), std::string("Share all your thoughts"), std::string("plain")}) {
    Type(question);
    EXPECT_TRUE(Send());
    ASSERT_FALSE(asked_locally_.empty());
    EXPECT_EQ(asked_locally_.back(), std::make_pair(thread_, question));
  }
  Type("@ai++ typed by hand");
  EXPECT_TRUE(Send());
  EXPECT_EQ(asked_locally_.back().second, "typed by hand") << "the lit level, not a literal in the field";
  EXPECT_TRUE(sent_shared_.empty()) << "nothing went the chat's way";
}

TEST_F(ChatAiModeControllerTest, ASharedLevelSendsItsLiteralAndReadsBackAsIt) {
  mode_.Enter();
  mode_.SetLevel(AiModeLevel::ShareAnswer);
  Type("share all of it?");
  EXPECT_TRUE(Send());
  ASSERT_EQ(sent_shared_.size(), 1u);
  const auto parsed = ParseAtAiPrefix(sent_shared_.back());
  EXPECT_EQ(parsed.mode, AtAiMode::SharedReply) << sent_shared_.back();
  EXPECT_EQ(parsed.prompt, "share all of it?");
  mode_.SetLevel(AiModeLevel::ShareAll);
  Type("@ai what now");
  EXPECT_TRUE(Send());
  EXPECT_EQ(sent_shared_.back(), "@ai++ what now");
  EXPECT_TRUE(asked_locally_.empty());
}

// 2. An edit and the mode do not mix: switching it on ends the edit (the draft from before is set aside for the chat's
// people), and no edit starts while it is on.
TEST_F(ChatAiModeControllerTest, SwitchingTheModeOnEndsAnEditAndNoneStartsWhileItIsOn) {
  draft_before_edit_ = "see you at 5";
  editing_ = true;
  draft_ = "my edited words";
  EXPECT_TRUE(mode_.OffersEdit());
  mode_.Enter();
  EXPECT_TRUE(mode_.On());
  EXPECT_FALSE(editing_) << "the edit ended";
  EXPECT_EQ(draft_, "") << "neither the edited words nor the draft from before is the question";
  EXPECT_FALSE(mode_.OffersEdit());
  Type("is this right?");
  EXPECT_TRUE(Send());
  ASSERT_EQ(asked_locally_.size(), 1u) << "a question, not an edit of our message";
  EXPECT_EQ(asked_locally_.back().second, "is this right?");
  mode_.Leave();
  EXPECT_TRUE(mode_.OffersEdit());
  EXPECT_EQ(draft_, "see you at 5") << "the draft from before the edit is back";
}

// 3. The mode's field is its own: what was typed for the chat waits aside and comes back; the question never stays
// where Enter would send it to the chat.
TEST_F(ChatAiModeControllerTest, ADraftTypedBeforeTheModeIsStillThereAfterTheClose) {
  Type("see you at 5");
  mode_.Enter();
  EXPECT_EQ(draft_, "") << "the field asks the AI now";
  Type("what did Ann mean?");
  mode_.Leave(); // the bar's ×, Escape, Ask AI again
  EXPECT_FALSE(mode_.On());
  EXPECT_EQ(draft_, "see you at 5") << "the message for Ann is back, and nothing of the question";
  EXPECT_FALSE(mode_.Send(draft_)) << "Enter sends Ann her message";
}

TEST_F(ChatAiModeControllerTest, AskAiAgainBringsTheQuestionBackAndSetsThePeoplesMessageAsideAgain) {
  mode_.Enter();
  Type("what did Ann mean?");
  mode_.Leave();
  Type("people text");
  mode_.Enter();
  EXPECT_EQ(draft_, "what did Ann mean?") << "the kept question, though the field had text";
  EXPECT_EQ(mode_.Level(), AiModeLevel::OnlyMe);
  mode_.Leave();
  EXPECT_EQ(draft_, "people text");
  mode_.Enter();
  EXPECT_EQ(draft_, "what did Ann mean?") << "kept again by the last close";
}

TEST_F(ChatAiModeControllerTest, AnotherChatKeepsThePeoplesMessageAndDropsTheQuestion) {
  Type("hi Ann");
  mode_.Enter();
  mode_.SetLevel(AiModeLevel::ShareAll);
  Type("a question for the AI");
  // The drafts save the old chat's text before the mode follows the new chat...
  const std::string ann_keeps = mode_.DraftLeavingChat("chat-ann", draft_);
  EXPECT_EQ(ann_keeps, "hi Ann") << "Ann's chat keeps her message, not the question";
  thread_ = "chat-bob";
  draft_ = "";
  mode_.Follow();
  EXPECT_FALSE(mode_.On());
  thread_ = "chat-ann";
  draft_ = ann_keeps;
  mode_.Follow();
  EXPECT_FALSE(mode_.On()) << "not remembered";
  mode_.Enter();
  EXPECT_EQ(mode_.Level(), AiModeLevel::OnlyMe);
  EXPECT_EQ(draft_, "") << "the question went with the chat";
  mode_.Leave();
  EXPECT_EQ(draft_, "hi Ann");
}

TEST_F(ChatAiModeControllerTest, TheQuestionGoesWhenTheModeFollowedTheNewChatFirst) {
  Type("hi Ann");
  mode_.Enter();
  Type("a question for the AI");
  // ...or the mode follows first, and the drafts save the old chat's text after.
  thread_ = "chat-bob";
  mode_.Follow();
  EXPECT_EQ(mode_.DraftLeavingChat("chat-ann", "a question for the AI"), "hi Ann");
  EXPECT_EQ(mode_.DraftLeavingChat("chat-ann", "later words"), "later words") << "only once";
  EXPECT_EQ(mode_.DraftLeavingChat("chat-carl", "carl's words"), "carl's words") << "another chat's text is its own";
}

// 5. A phone's Back to Chats, and a new profile, end the mode with its question; reopening the chat finds it off.
TEST_F(ChatAiModeControllerTest, BackToChatsAndAProfileResetEndTheMode) {
  Type("for Ann");
  mode_.Enter();
  Type("half typed");
  mode_.ChatHidden();
  EXPECT_FALSE(mode_.On());
  EXPECT_EQ(draft_, "for Ann") << "the chat's own message stays with it";
  mode_.Follow(); // the chat opens again
  EXPECT_FALSE(mode_.On()) << "reopening finds it off";
  mode_.Enter();
  EXPECT_EQ(draft_, "") << "nothing kept of the question from before Back";

  mode_.SetLevel(AiModeLevel::ShareAll);
  mode_.Reset();
  EXPECT_FALSE(mode_.On());
  draft_ = "";
  mode_.Enter();
  EXPECT_EQ(mode_.Level(), AiModeLevel::OnlyMe);
  mode_.Leave();
  EXPECT_EQ(draft_, "") << "the old profile's message is gone";
}

TEST_F(ChatAiModeControllerTest, AChatThatLosesItsAiModeGivesThePeoplesMessageBack) {
  Type("for Ann");
  mode_.Enter();
  Type("pending question");
  offered_ = false; // messaging went down
  mode_.Follow();
  EXPECT_FALSE(mode_.On());
  EXPECT_EQ(draft_, "for Ann");
  offered_ = true;
  mode_.Enter();
  EXPECT_EQ(draft_, "pending question") << "kept as if switched off";
}

// 6. Without a model the send is refused where it is: the question stays and the hint says where to set one up.
TEST_F(ChatAiModeControllerTest, WithoutAModelNothingIsSentAndTheQuestionStays) {
  mode_.Enter();
  no_model_ = true;
  Type("anyone there?");
  EXPECT_TRUE(Send()) << "the mode took it: it does not fall through to a plain message";
  EXPECT_EQ(draft_, "anyone there?");
  EXPECT_EQ(setup_hints_, 1);
  EXPECT_TRUE(asked_locally_.empty());
  EXPECT_TRUE(sent_shared_.empty());
}

// 4. A put-back ("@ai+ …" after a cancelled confirm, a full queue) loses its literal while the mode is on there, so a
// switch to Only me is what the next send does.
TEST_F(ChatAiModeControllerTest, APutBackLosesItsLiteralWhileTheModeIsOn) {
  mode_.Enter();
  EXPECT_EQ(mode_.PutBack("chat-ann", "@ai+ tell them"), "tell them");
  EXPECT_EQ(mode_.PutBack("chat-bob", "@ai+ tell them"), "@ai+ tell them") << "the mode is not on there";
  Type(mode_.PutBack("chat-ann", "@ai++ tell them"));
  mode_.SetLevel(AiModeLevel::OnlyMe);
  EXPECT_TRUE(Send());
  EXPECT_EQ(asked_locally_.back().second, "tell them");
  EXPECT_TRUE(sent_shared_.empty());
}

// 7. Escape stops a running answer (or cancels a waiting question) before it leaves the mode.
TEST_F(ChatAiModeControllerTest, EscapeLeavesOnlyOnceNoAnswerRunsOrWaits) {
  EXPECT_FALSE(mode_.EscapeLeaves()) << "off";
  mode_.Enter();
  answer_pending_ = true;
  EXPECT_FALSE(mode_.EscapeLeaves());
  answer_pending_ = false;
  EXPECT_TRUE(mode_.EscapeLeaves());
}

TEST_F(ChatAiModeControllerTest, AChatWithoutAnAiModeCannotSwitchItOn) {
  offered_ = false;
  mode_.Enter();
  EXPECT_FALSE(mode_.On());
  Type("hello");
  EXPECT_FALSE(Send()) << "a plain message";
}

std::string ControllerSource() {
  std::ifstream in(std::string(PP_SOURCE_DIR) + "/src/present/chat/ChatController.cpp");
  std::stringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string Body(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) {
    return {};
  }
  return source.substr(start, source.find("\n}\n", start) - start);
}

// ChatController has no harness of its own: what it must call is read from its source.
TEST(ChatAiModeWiringTest, TheChatHandsEachMomentToTheMode) {
  const std::string source = ControllerSource();
  ASSERT_FALSE(source.empty());
  const std::string send = Body(source, "void ChatController::SendDraft() {");
  ASSERT_FALSE(send.empty());
  EXPECT_NE(send.find("if (!ai_mode_.On() && presenter_.EditingIn("), std::string::npos) << "never an edit in the mode";
  const size_t mode_send = send.find("if (ai_mode_.Send(text))");
  ASSERT_NE(mode_send, std::string::npos);
  EXPECT_LT(mode_send, send.find("presenter_.ComposeWithQuote(text)")) << "before the plain message is made";
  EXPECT_EQ(send.find("WithAiModePrefix"), std::string::npos) << "no literal is added here";

  const std::string ask = Body(source, "void ChatController::AskAiLocally(");
  EXPECT_NE(ask.find("agent_.AskLocally(thread_id, question)"), std::string::npos);
  EXPECT_EQ(ask.find("RouteMessage"), std::string::npos) << "Only me never takes the chat's path";
  EXPECT_EQ(ask.find("SendUserText"), std::string::npos);
  const std::string queued = Body(source, "QueuedSendOutcome ChatController::RunQueuedAgentSend(");
  EXPECT_LT(queued.find("if (item.ask_locally)"), queued.find("RouteMessage")) << "a queued Only me too";

  EXPECT_NE(Body(source, "void ChatController::StartEditMessage(").find("ai_mode_.OffersEdit()"), std::string::npos);
  EXPECT_NE(Body(source, "void ChatController::SyncDraftOwner()").find("ai_mode_.DraftLeavingChat("),
            std::string::npos);
  EXPECT_NE(Body(source, "void ChatController::PollChatShowing()").find("ai_mode_.ChatHidden()"), std::string::npos);
  EXPECT_NE(Body(source, "void ChatController::OnProfileDataReset()").find("ai_mode_.Reset()"), std::string::npos);
  EXPECT_NE(Body(source, "void ChatController::PutTextBack(").find("ai_mode_.PutBack(key, raw)"), std::string::npos);
  EXPECT_NE(Body(source, "void ChatController::RegisterAiModeKeys()").find("ai_mode_.EscapeLeaves()"),
            std::string::npos);
}

} // namespace
} // namespace pp::dude::present
