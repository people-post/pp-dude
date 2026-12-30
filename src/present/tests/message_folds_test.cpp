// A long text message folds behind Show more in a chat with people (view/chat/TextFold.h), and MessageFolds says which
// are shown whole: Show more / Show less, a search hit in a folded part, a quote's jump to a long message. The rows are
// drawn by RenderTranscript with the folding the chat controller passes it.
#include "present/chat/MessageFolds.h"

#include "present/chat/TranscriptRml.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatSearchRows.h"
#include "view/chat/TextFold.h"
#include "present/ThreadSearch.h"
#include "messaging/QuoteReply.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

// `n` lines "line 1" … "line n": 13 or more fold after the eighth.
std::string Lines(const int n) {
  std::string text;
  for (int i = 1; i <= n; ++i) {
    text += (i > 1 ? "\n" : "") + std::string("line ") + std::to_string(i);
  }
  return text;
}

ThreadMessage Text(const std::string& id, const std::string& sender, const std::string& text) {
  ThreadMessage message;
  message.id = id;
  message.thread_id = "chat-1";
  message.sender_contact_id = sender;
  message.content_type = ChatContentType::Text;
  message.text = text;
  message.timestamp = 1;
  return message;
}

std::string Drawn(const ThreadMessage& message, const TextFolding& folding) {
  TranscriptRow row;
  row.message = message;
  const auto rows = RenderTranscript({row}, TranscriptFacts{}, std::nullopt, {}, folding);
  return rows.empty() ? std::string() : std::string(rows[0].content_rml.c_str());
}

bool Has(const std::string& rml, const std::string& part) {
  return rml.find(part) != std::string::npos;
}

const std::string kMore = "toggle_fold('m1')\">" + ViewText("chat.fold.more") + "</button>";
const std::string kLess = "toggle_fold('m1')\">" + ViewText("chat.fold.less") + "</button>";

TEST(MessageFoldsTest, LongTextsFoldInAChatWithPeopleNotInTheAiThread) {
  EXPECT_TRUE(LongTextsFold(ThreadKind::Direct));
  EXPECT_TRUE(LongTextsFold(ThreadKind::Group));
  EXPECT_FALSE(LongTextsFold(ThreadKind::Ai));

  MessageFolds folds;
  for (const std::string& sender : {std::string(kLocalSelfContactId), std::string("peer-1")}) {
    const std::string people = Drawn(Text("m1", sender, Lines(13)), folds.Folding(/*people_chat=*/true));
    EXPECT_TRUE(Has(people, kMore)) << people;
    EXPECT_TRUE(Has(people, "line 8\xE2\x80\xA6</p>")) << people;
    EXPECT_FALSE(Has(people, "line 9")) << people;

    const std::string ai = Drawn(Text("m1", sender, Lines(13)), folds.Folding(/*people_chat=*/false));
    EXPECT_FALSE(Has(ai, "bubble-fold")) << ai;
    EXPECT_TRUE(Has(ai, "line 13</p>")) << ai;
  }
  // The AI assistant's own answer in its thread stays whole.
  const std::string answer = Drawn(Text("m1", kAiAssistantContactId, Lines(13)), folds.Folding(false));
  EXPECT_FALSE(Has(answer, "bubble-fold")) << answer;
}

TEST(MessageFoldsTest, ASharedAnswerInAChatWithPeopleFolds) {
  ThreadMessage shared = Text("m1", kAiAssistantContactId, Lines(13));
  shared.ai_invoke_mode = "shared_full";
  MessageFolds folds;
  const std::string rml = Drawn(shared, folds.Folding(true));
  EXPECT_TRUE(Has(rml, "chat-shared-badge")) << rml;
  EXPECT_TRUE(Has(rml, kMore)) << rml;
  EXPECT_FALSE(Has(rml, "line 13")) << rml;
}

TEST(MessageFoldsTest, ToggleOpensAndFoldsAndTheRowIsDrawnWithShowLessThenShowMore) {
  MessageFolds folds;
  const ThreadMessage message = Text("m1", "peer-1", Lines(13));
  EXPECT_TRUE(folds.Toggle("m1"));
  EXPECT_TRUE(folds.Expanded("m1"));
  std::string rml = Drawn(message, folds.Folding(true));
  EXPECT_TRUE(Has(rml, kLess)) << rml;
  EXPECT_TRUE(Has(rml, "line 13</p>")) << rml;

  EXPECT_FALSE(folds.Toggle("m1"));
  EXPECT_FALSE(folds.Expanded("m1"));
  rml = Drawn(message, folds.Folding(true));
  EXPECT_TRUE(Has(rml, kMore)) << rml;
  EXPECT_FALSE(Has(rml, "line 13")) << rml;

  // Another message's state is its own; the session's end folds everything again.
  folds.Toggle("m1");
  EXPECT_FALSE(folds.Expanded("m2"));
  folds.Clear();
  EXPECT_FALSE(folds.Expanded("m1"));
}

TEST(MessageFoldsTest, ASearchHitPastTheCutOpensTheMessageAndItsMatchIsMarked) {
  MessageFolds folds;
  const ThreadMessage message = Text("m1", "peer-1", Lines(12) + "\nthe Needle at the end");
  const std::string query = FoldForSearch("needle");
  ASSERT_FALSE(Has(Drawn(message, folds.Folding(true)), "Needle")) << "folded, the match is not drawn";

  EXPECT_TRUE(folds.RevealSearchHit(message, std::nullopt, query));
  EXPECT_TRUE(folds.Expanded("m1"));
  TranscriptRow row;
  row.message = message;
  std::vector<MessageDisplayRow> rows =
      RenderTranscript({row}, TranscriptFacts{}, std::nullopt, {}, folds.Folding(true));
  ASSERT_EQ(rows.size(), 1u);
  view::MarkSearchRows(rows, {"m1"}, "m1", query);
  const std::string rml = rows[0].content_rml.c_str();
  EXPECT_TRUE(Has(rml, "<span class=\"search-mark search-mark-current\">Needle</span>")) << rml;
  EXPECT_TRUE(Has(rml, kLess)) << rml;

  // Shown whole, it stays so: the same hit again changes nothing (no redraw asked for).
  EXPECT_FALSE(folds.RevealSearchHit(message, std::nullopt, query));
  EXPECT_TRUE(folds.Expanded("m1"));
}

TEST(MessageFoldsTest, ASearchHitBeforeTheCutLeavesTheMessageFolded) {
  MessageFolds folds;
  const ThreadMessage message = Text("m1", "peer-1", "Needle first\n" + Lines(13) + "\nneedle again");
  EXPECT_FALSE(folds.RevealSearchHit(message, std::nullopt, FoldForSearch("NEEDLE")));
  EXPECT_FALSE(folds.Expanded("m1"));
  EXPECT_TRUE(Has(Drawn(message, folds.Folding(true)), kMore));
}

TEST(MessageFoldsTest, ASearchHitAcrossTheCutOpensTheMessage) {
  MessageFolds folds;
  const ThreadMessage message = Text("m1", "peer-1", Lines(13));
  const TranscriptTextBubble bubble = *TextBubbleFor(message, std::nullopt);
  const size_t cut = *view::TextFoldCut(bubble.text, bubble.marks);
  ASSERT_EQ(message.text.substr(cut - 6, 6), "line 8");
  // "8\nline 9" starts before the cut and ends after it: folded, it is not drawn whole.
  EXPECT_TRUE(folds.RevealSearchHit(message, std::nullopt, FoldForSearch("8\nline 9")));
}

TEST(MessageFoldsTest, AMatchOnlyInTheQuoteOrAShortMessageOpensNothing) {
  MessageFolds folds;
  // The quote is the other message's words: the search does not find this reply by them.
  const ThreadMessage reply = Text("m1", "peer-1", ComposeQuoteReply(Lines(13), "quoted needle"));
  ASSERT_EQ(TextBubbleFor(reply, std::nullopt)->text, Lines(13));
  EXPECT_FALSE(folds.RevealSearchHit(reply, std::nullopt, "needle"));
  const ThreadMessage short_one = Text("m2", "peer-1", "a short needle");
  EXPECT_FALSE(folds.RevealSearchHit(short_one, std::nullopt, "needle"));
  EXPECT_FALSE(folds.RevealJumpTarget(short_one, std::nullopt));
  EXPECT_FALSE(folds.Expanded("m1"));
  EXPECT_FALSE(folds.Expanded("m2"));
}

TEST(MessageFoldsTest, AQuoteJumpToALongMessageOpensIt) {
  MessageFolds folds;
  const ThreadMessage target = Text("m1", "peer-1", Lines(13));
  EXPECT_TRUE(folds.RevealJumpTarget(target, std::nullopt));
  EXPECT_TRUE(folds.Expanded("m1"));
  EXPECT_TRUE(Has(Drawn(target, folds.Folding(true)), kLess));
  EXPECT_FALSE(folds.RevealJumpTarget(target, std::nullopt)) << "already open: nothing to draw again";
  // A message drawn as something else (a card) has no text to fold.
  ThreadMessage card = Text("m3", "peer-1", Lines(13));
  card.content_type = ChatContentType::Deleted;
  EXPECT_FALSE(folds.RevealJumpTarget(card, std::nullopt));
}

TEST(MessageFoldsTest, AShortMessageNeverGetsAButton) {
  MessageFolds folds;
  for (const std::string& text : {std::string("hi"), Lines(12)}) {
    const ThreadMessage message = Text("m1", "peer-1", text);
    EXPECT_FALSE(Has(Drawn(message, folds.Folding(true)), "bubble-fold")) << text;
    folds.Toggle("m1"); // even shown whole by a stray toggle
    EXPECT_FALSE(Has(Drawn(message, folds.Folding(true)), "bubble-fold")) << text;
    folds.Clear();
  }
}

} // namespace
} // namespace pp::dude::present
