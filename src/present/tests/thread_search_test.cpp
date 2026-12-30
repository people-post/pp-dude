#include "present/ThreadSearch.h"

#include "messaging/EditMessage.h"
#include "messaging/QuoteReply.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "present/types/Names.h"

using namespace pp::dude::present;

namespace {

ThreadMessage Text(const std::string& id, int64_t order, const std::string& text,
                   ChatContentType type = ChatContentType::Text) {
  ThreadMessage m;
  m.id = id;
  m.display_order = order;
  m.text = text;
  m.content_type = type;
  return m;
}

std::vector<std::string> Ids(const std::vector<ThreadSearchHit>& hits) {
  std::vector<std::string> ids;
  for (const ThreadSearchHit& hit : hits) {
    ids.push_back(hit.message_id);
  }
  return ids;
}

std::vector<std::string> Search(const std::vector<ThreadMessage>& messages, const std::string& query) {
  return Ids(FindHits(BuildSearchIndex(messages), query));
}

} // namespace

TEST(ThreadSearchTest, AsciiCaseIsIgnored) {
  const std::vector<ThreadMessage> messages = {Text("a", 1, "Meet at the Airport"), Text("b", 2, "nothing")};
  EXPECT_EQ(Search(messages, "airport"), (std::vector<std::string>{"a"}));
  EXPECT_EQ(Search(messages, "AIRPORT"), (std::vector<std::string>{"a"}));
}

TEST(ThreadSearchTest, ChineseMatchesAsASubstring) {
  const std::vector<ThreadMessage> messages = {Text("a", 1, "明天下午三点开会"), Text("b", 2, "好的")};
  EXPECT_EQ(Search(messages, "下午"), (std::vector<std::string>{"a"}));
  EXPECT_EQ(Search(messages, "晚上"), (std::vector<std::string>{}));
}

TEST(ThreadSearchTest, EmptyOrBlankQueryFindsNothing) {
  const std::vector<ThreadMessage> messages = {Text("a", 1, "hello world")};
  EXPECT_TRUE(Search(messages, "").empty());
  EXPECT_TRUE(Search(messages, "   \t ").empty());
}

TEST(ThreadSearchTest, OnlyNonEmptyTextMessagesAreIndexed) {
  const std::vector<ThreadMessage> messages = {
      Text("text", 1, "keyword"),
      Text("recalled", 2, "keyword", ChatContentType::Deleted),
      Text("file", 3, "keyword.pdf", ChatContentType::Attachment),
      Text("event", 4, "keyword joined", ChatContentType::System),
      Text("card", 5, "keyword", ChatContentType::ContactCard),
      Text("blank", 6, "   "),
  };
  const std::vector<ThreadSearchEntry> index = BuildSearchIndex(messages);
  ASSERT_EQ(index.size(), 1U);
  EXPECT_EQ(index[0].message_id, "text");
  EXPECT_EQ(Search(messages, "keyword"), (std::vector<std::string>{"text"}));
}

TEST(ThreadSearchTest, MentionMatchesItsVisibleText) {
  const std::vector<ThreadMessage> messages = {Text("a", 1, "@张三 明天见"), Text("b", 2, "张三的书")};
  EXPECT_EQ(Search(messages, "@张"), (std::vector<std::string>{"a"}));
  EXPECT_EQ(Search(messages, "张"), (std::vector<std::string>{"b", "a"}));
}

TEST(ThreadSearchTest, HitsAreNewestFirst) {
  const std::vector<ThreadMessage> messages = {Text("old", 1, "tea"), Text("new", 30, "tea time"),
                                               Text("mid", 7, "green tea")};
  EXPECT_EQ(Search(messages, "tea"), (std::vector<std::string>{"new", "mid", "old"}));
}

TEST(ThreadSearchTest, QuoteReplyMatchesOnlyTheReply) {
  const std::vector<ThreadMessage> messages = {Text("r", 2, ComposeQuoteReply("sure, see you", "dinner at eight"))};
  EXPECT_EQ(Search(messages, "see you"), (std::vector<std::string>{"r"}));
  EXPECT_TRUE(Search(messages, "dinner").empty());
}

TEST(ThreadSearchTest, AiBlocksDocumentMatchesItsPlainText) {
  const std::string blocks = R"({"blocks":[{"type":"paragraph","text":"The capital of France is Paris."}]})";
  const std::vector<ThreadMessage> messages = {Text("ai", 1, blocks)};
  EXPECT_EQ(Search(messages, "paris"), (std::vector<std::string>{"ai"}));
  EXPECT_TRUE(Search(messages, "paragraph").empty());
}

TEST(ThreadSearchTest, RealignKeepsTheSameMessage) {
  const std::vector<ThreadSearchHit> before = {{"c", 3}, {"b", 2}, {"a", 1}};
  const std::vector<ThreadSearchHit> after = {{"d", 4}, {"c", 3}, {"b", 2}, {"a", 1}};
  EXPECT_EQ(RealignCurrent(before, 1, after), 2U);
}

TEST(ThreadSearchTest, RealignGoesToNewestWhenTheMessageIsGone) {
  const std::vector<ThreadSearchHit> before = {{"c", 3}, {"b", 2}, {"a", 1}};
  const std::vector<ThreadSearchHit> after = {{"c", 3}, {"a", 1}};
  EXPECT_EQ(RealignCurrent(before, 1, after), 0U);
  EXPECT_EQ(RealignCurrent({}, 0, after), 0U);
}

// An edited message is found by its new words, never by its old ones; the edit row itself is not searched.
TEST(ThreadSearchTest, AnEditedMessageIsFoundByItsNewWordsOnly) {
  const ThreadMessage original = Text("m1", 1, "see you at eight");
  ThreadMessage edit = Text("e1", 2, "see you at nine", ChatContentType::Annotation);
  edit.target_message_id = "m1";
  edit.payload_json = BuildEditPayloadJson("m1", "see you at nine");
  edit.timestamp = 5;
  const ThreadMessage edited = WithEdit(original, edit);
  EXPECT_EQ(Search({edited, edit}, "nine"), (std::vector<std::string>{"m1"}));
  EXPECT_TRUE(Search({edited, edit}, "eight").empty());
}

// A news read's hidden request and digest (DEV/PLAN-news-inline-digest.md) are not drawn, so they are no hits.
TEST(ThreadSearchTest, HiddenNewsMessagesAreNotIndexed) {
  ThreadMessage request = Text("request", 1, "https://n.example/a\n这篇讲了什么");
  request.generation = kNewsRequestGeneration;
  ThreadMessage digest = Text("digest", 2, "文章说利率上调");
  digest.generation = kNewsDigestGeneration;
  ThreadMessage failed = Text("failed", 3, "这篇暂时取不到内容。");
  failed.generation = kNewsFailedGeneration;
  ThreadMessage translated = Text("translated", 4, "译文：利率上调");
  translated.generation = kNewsDigestTranslatedGeneration;
  const std::vector<ThreadMessage> messages = {request, digest, failed, translated, Text("shown", 5, "利率怎么了")};
  EXPECT_EQ(Search(messages, "利率"), (std::vector<std::string>{"shown"}));
  EXPECT_TRUE(Search(messages, "n.example").empty());
}

// A quote's jump finds its original by reading back from the reply a page at a time (QuotedOriginalId), so an
// original far up a long chat is found: the nearest earlier message whose words start with the quote.
class QuotedOriginalTest : public ::testing::Test {
protected:
  /** `count` messages, display order 1..count, each "message <n>". */
  void Fill(const int count) {
    for (int i = 1; i <= count; ++i) {
      chat.push_back(Text("m" + std::to_string(i), i, "message " + std::to_string(i)));
    }
  }

  std::string Find(const int64_t reply_order, const std::string& quote) {
    return QuotedOriginalId(
        [this](const int64_t before, const size_t limit) -> Roe<std::vector<ThreadMessage>> {
          ++reads;
          std::vector<ThreadMessage> page;
          for (const ThreadMessage& message : chat) {
            if (message.display_order < before) {
              page.push_back(message);
            }
          }
          if (page.size() > limit) {
            page.erase(page.begin(), page.end() - static_cast<std::ptrdiff_t>(limit));
          }
          return page;
        },
        reply_order, quote);
  }

  std::vector<ThreadMessage> chat;
  int reads = 0;
};

TEST_F(QuotedOriginalTest, AnOriginalFarAboveTheReplyIsFound) {
  Fill(1500);
  chat[99].text = "the plan for Sunday is set";
  EXPECT_EQ(Find(1501, "the plan for Sunday"), "m100");
  EXPECT_EQ(reads, 8) << "read back a page at a time until it is found";
}

TEST_F(QuotedOriginalTest, TheNearestEarlierMatchIsTakenAndLaterOnesAreNot) {
  Fill(30);
  chat[4].text = "same words";
  chat[19].text = "same words";
  chat[27].text = "same words";
  EXPECT_EQ(Find(25, "same words"), "m20") << "m28 comes after the reply";
}

TEST_F(QuotedOriginalTest, AnnotationsAndHiddenNewsRowsAreNotOriginals) {
  Fill(10);
  chat[8] = Text("m9", 9, "quoted words", ChatContentType::Annotation);
  chat[7].text = "quoted words";
  chat[7].generation = kNewsRequestGeneration;
  chat[2].text = "quoted words";
  EXPECT_EQ(Find(11, "quoted words"), "m3");
}

TEST_F(QuotedOriginalTest, ItLooksBackAtMostItsBoundAndThenFindsNothing) {
  Fill(3000);
  chat[0].text = "much too far up";
  EXPECT_EQ(Find(3001, "much too far up"), "");
  EXPECT_EQ(reads, static_cast<int>(kQuoteLookBackRows / 200));
  chat[1000].text = "just inside";
  EXPECT_EQ(Find(3001, "just inside"), "m1001") << "the 2000th row back";
}

TEST_F(QuotedOriginalTest, AChatWithNoMatchEndsAtItsFirstMessage) {
  Fill(250);
  EXPECT_EQ(Find(251, "words nobody wrote"), "");
  EXPECT_EQ(reads, 3) << "two pages, then an empty one";
}
