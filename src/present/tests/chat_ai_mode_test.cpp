// A chat's AI mode (ChatAiMode, Hongwei 2026-12-24): the levels are exactly the chat's `@ai` levels, a shared send is
// the question with its level's literal before it, Only me is the question alone, and the mode belongs to the chat it
// was switched on in: another chat switches it off, and it comes back at Only me.
#include "present/chat/ChatAiMode.h"
#include "present/chat/ChatMenus.h"
#include "view/ViewSystem.h"
#include "view/chat/TranscriptMarkup.h"

#include "messaging/AtAiParser.h"

#include <gtest/gtest.h>

#include <string>

namespace pp::dude::present {
namespace {

using pp::messaging::AtAiMode;
using pp::messaging::ParseAtAiPrefix;

TEST(ChatAiModeTest, EachLevelIsItsAtAiLiteral) {
  EXPECT_STREQ(AiModeToken(AiModeLevel::OnlyMe), "@ai");
  EXPECT_STREQ(AiModeToken(AiModeLevel::ShareAnswer), "@ai+");
  EXPECT_STREQ(AiModeToken(AiModeLevel::ShareAll), "@ai++");
  for (const AiModeLevel level : {AiModeLevel::OnlyMe, AiModeLevel::ShareAnswer, AiModeLevel::ShareAll}) {
    EXPECT_EQ(AiModeLevelOfWord(AiModeLevelWord(level)), level) << AiModeLevelWord(level);
  }
  EXPECT_EQ(AiModeLevelOfWord("anything else"), AiModeLevel::OnlyMe) << "an unknown word is the private level";
}

// A shared level's message reads back as that level with the question whole, whatever its words; Only me has no
// message: "@ai share …" reads as a share, so its question goes to this device's AI as it is.
TEST(ChatAiModeTest, ASharedLevelIsItsLiteralThenTheWordsAndOnlyMeIsTheQuestionAlone) {
  struct Case {
    AiModeLevel level;
    AtAiMode parsed;
  };
  for (const std::string& question :
       {std::string("what is a relay?"), std::string("share some tips with me"), std::string("Share all your thoughts"),
        std::string("SHARE\tALL of it"), std::string("+ plus first"), std::string("@ai++ inside")}) {
    for (const Case c :
         {Case{AiModeLevel::ShareAnswer, AtAiMode::SharedReply}, Case{AiModeLevel::ShareAll, AtAiMode::SharedFull}}) {
      const AiModeSend send = PlanAiModeSend(question, c.level);
      ASSERT_EQ(send.route, AiModeSend::Route::SendShared);
      EXPECT_EQ(send.text, std::string(AiModeToken(c.level)) + " " + question);
      const auto parsed = ParseAtAiPrefix(send.text);
      EXPECT_TRUE(parsed.is_ai_invoke) << send.text;
      EXPECT_EQ(parsed.mode, c.parsed) << send.text;
      EXPECT_EQ(parsed.prompt, question) << "the AI gets the words, nothing more";
    }
    const AiModeSend only_me = PlanAiModeSend(question, AiModeLevel::OnlyMe);
    EXPECT_EQ(only_me.route, AiModeSend::Route::AskLocally) << question;
    EXPECT_EQ(only_me.text, question) << "no literal: nothing reads it again";
  }
  EXPECT_EQ(PlanAiModeSend("  ", AiModeLevel::ShareAll).route, AiModeSend::Route::Nothing);
}

TEST(ChatAiModeTest, ALiteralTypedInTheFieldIsTakenOff) {
  EXPECT_EQ(WithoutAiLiteral("@ai+ typed by hand"), "typed by hand");
  EXPECT_EQ(WithoutAiLiteral("@AI++   loud"), "loud");
  EXPECT_EQ(WithoutAiLiteral("@ai share x"), "share x") << "only the literal; the words stay";
  EXPECT_EQ(WithoutAiLiteral("@ai+"), "");
  EXPECT_EQ(WithoutAiLiteral("@aim high"), "@aim high");
  EXPECT_EQ(WithoutAiLiteral("@ai+++ x"), "@ai+++ x");
  EXPECT_EQ(WithoutAiLiteral("ask @ai+ later"), "ask @ai+ later");
}

TEST(ChatAiModeTest, ChatsWithPeopleHaveItAnAiChatDoesNot) {
  EXPECT_TRUE(ChatOffersAiMode(/*messaging_ready=*/true, /*has_thread=*/true, /*thread_is_ai=*/false));
  EXPECT_FALSE(ChatOffersAiMode(true, true, true)) << "an AI chat is the AI already";
  EXPECT_FALSE(ChatOffersAiMode(true, false, false)) << "no chat open";
  EXPECT_FALSE(ChatOffersAiMode(false, true, false)) << "messaging not up";
}

TEST(ChatAiModeTest, ItIsOnInOneChatUntilOffAndIsNotRemembered) {
  ChatAiMode mode;
  EXPECT_FALSE(mode.OnIn("t1"));
  mode.Enter("t1");
  EXPECT_TRUE(mode.OnIn("t1"));
  EXPECT_FALSE(mode.OnIn("t2"));
  EXPECT_EQ(mode.Level(), AiModeLevel::OnlyMe) << "it starts private";
  mode.SetLevel(AiModeLevel::ShareAll);
  EXPECT_FALSE(mode.FollowThread("t1")) << "the same chat keeps it";
  EXPECT_EQ(mode.Level(), AiModeLevel::ShareAll);
  EXPECT_TRUE(mode.FollowThread("t2")) << "another chat switches it off";
  EXPECT_FALSE(mode.OnIn("t1"));
  EXPECT_FALSE(mode.OnIn("t2"));
  mode.Enter("t1");
  EXPECT_EQ(mode.Level(), AiModeLevel::OnlyMe) << "back in the chat: private again, nothing remembered";
  mode.Exit();
  EXPECT_FALSE(mode.OnIn("t1"));
  EXPECT_FALSE(mode.FollowThread("t3")) << "nothing to switch off";
}

TEST(ChatAiModeTest, AQuestionLeftUnsentComesBackOnlyInItsOwnChat) {
  ChatAiMode mode;
  mode.Enter("t1");
  mode.Leave("half a question");
  EXPECT_FALSE(mode.OnIn("t1"));
  EXPECT_EQ(mode.Enter("t1"), "half a question") << "Ask AI again in the same chat";
  mode.Leave("again");
  EXPECT_EQ(mode.Enter("t2"), "") << "not in another chat";
  mode.Exit();
  mode.Enter("t1");
  mode.Leave("kept");
  (void)mode.FollowThread("t2");
  EXPECT_EQ(mode.Enter("t1"), "") << "leaving the chat drops it";
}

// The phone's "⋯" offers it where the chat is stacked (the wide header has the button), while it is off.
TEST(ChatAiModeTest, ThePhonesMoreMenuOffersItWhileItIsOff) {
  EXPECT_TRUE(ThreadMenuOffersAiMode(/*stacked=*/true, /*offered=*/true, /*on=*/false));
  EXPECT_FALSE(ThreadMenuOffersAiMode(true, true, true)) << "already on";
  EXPECT_FALSE(ThreadMenuOffersAiMode(true, false, false)) << "an AI chat, or no messaging";
  EXPECT_FALSE(ThreadMenuOffersAiMode(false, true, false)) << "the wide layout: the header's button";
}

// "Only you" marks the AI's answers this device keeps in a chat with people; a shared one says "Shared", an AI chat's
// answers say nothing, and nobody else's message is marked.
TEST(ChatAiModeTest, OnlyYouMarksTheAnswersOnlyThisDeviceHas) {
  EXPECT_TRUE(OnlyYouSeesAnswer(/*from_ai=*/true, /*relay_visible=*/false, /*shared_mode=*/false,
                                /*thread_is_ai=*/false));
  EXPECT_FALSE(OnlyYouSeesAnswer(true, false, /*shared_mode=*/true, false)) << "shared: its own badge";
  EXPECT_FALSE(OnlyYouSeesAnswer(true, /*relay_visible=*/true, false, false)) << "it went to the chat";
  EXPECT_FALSE(OnlyYouSeesAnswer(true, false, false, /*thread_is_ai=*/true)) << "an AI chat";
  EXPECT_FALSE(OnlyYouSeesAnswer(/*from_ai=*/false, false, false, false)) << "a local line of ours or the app's";
}

// It goes on the line above the bubble, where a shared answer's "Shared" is, and looks like it.
TEST(ChatAiModeTest, OnlyYouIsTheLineAboveTheAnswer) {
  const std::string bubble = "<div class=\"bubble bubble-assistant\">Words</div>";
  std::string content = bubble;
  ::pp::dude::view::AddOnlyYouMark(content);
  EXPECT_EQ(content.rfind("<div class=\"chat-message-meta\"><span class=\"chat-shared-badge chat-only-you-badge", 0),
            0u);
  EXPECT_NE(content.find(ViewText("chat.only_you_badge")), std::string::npos);
  EXPECT_EQ(content.substr(content.size() - bubble.size()), bubble) << "the bubble itself untouched";
}

} // namespace
} // namespace pp::dude::present
