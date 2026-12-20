// The news reader sheet as its own part (NewsReaderSheet), driven through a fake host: with no messaging it opens
// nothing and reads nothing; closed, its buttons, a streamed text and a read's end do nothing; a close or a lock writes
// the chat screen's news_reader_* fields back to "off". (Opening reads the chat through messaging: the wiring tests
// cover it.)
#include "present/chat/NewsReaderSheet.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

class FakeNewsHost : public NewsReaderHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  bool MessagingIsReady() const override { return true; }
  bool MessagingReady() const override { return true; }
  const std::string& ActiveThreadId() const override { return active; }
  void SyncDisplayFromThread() override { ++syncs; }
  bool NewsReadMustWait(const std::string&) const override { return false; }
  SubmitOutcome NewsStartRead(const std::string& thread_id, const std::string&, const std::string&, bool) override {
    reads.push_back(thread_id);
    return SubmitOutcome::Started;
  }
  void NewsToast(const std::string& text) override { toasts.push_back(text); }
  void NewsOpenTrustedUrl(const std::string& url) override { urls.push_back(url); }

  std::string active = "ai-1";
  int syncs = 0;
  std::vector<std::string> reads, toasts, urls;
};

class NewsReaderSheetTest : public ::testing::Test {
protected:
  NewsReaderSheetTest() {
    navigation_.push_layer = [this](const PaneSpec& spec) {
      pushed_.push_back(spec.key.c_str());
      return 7;
    };
    navigation_.close_layer = [this](int layer) { closed_.push_back(layer); };
    flow_.is_modal_active = [] { return false; };
    flow_.end_modal = [this] { ++ended_modal_; };
  }

  static MarkdownLink NewsLink(const std::string& url, size_t ordinal) {
    MarkdownLink link;
    link.url = url;
    link.label = "Item " + std::to_string(ordinal);
    link.news = true;
    link.news_ordinal = ordinal;
    return link;
  }

  FakeNewsHost host_;
  ShellNavigationPorts navigation_;
  FlowCoordinatorPorts flow_;
  ChatScreenState chat_;
  std::map<std::string, std::vector<MarkdownLink>> chat_links_;
  NewsReaderSheet news_{host_, navigation_, flow_, chat_, chat_links_};
  std::vector<std::string> pushed_;
  std::vector<int> closed_;
  int ended_modal_ = 0;
};

TEST_F(NewsReaderSheetTest, WithNoMessagingATapOpensNothingAndReadsNothing) {
  const std::vector<MarkdownLink> links{NewsLink("https://news.example/a", 1), NewsLink("https://news.example/b", 2)};
  news_.Open("ai-1", "m1", links, links[1]);
  EXPECT_FALSE(news_.IsUp());
  EXPECT_TRUE(pushed_.empty());
  EXPECT_TRUE(host_.reads.empty());
  EXPECT_TRUE(host_.toasts.empty());
}

TEST_F(NewsReaderSheetTest, ClosedItsButtonsAndAStreamDoNothing) {
  chat_.news_reader_has_nav = true; // stale fields alone never step, retry or open
  chat_.news_reader_can_next = true;
  chat_.news_reader_can_retry = true;
  news_.Step(1);
  news_.Step(-1);
  news_.Retry();
  news_.OpenOriginal();
  news_.OnReadText("ai-1", "partial text"); // no read of this screen runs there
  news_.DrawStream();
  news_.OnReadEnded("ai-1");
  EXPECT_TRUE(host_.reads.empty());
  EXPECT_TRUE(host_.urls.empty());
  EXPECT_EQ(host_.syncs, 0) << "a read this screen never started redraws nothing";
  EXPECT_TRUE(pushed_.empty());
}

TEST_F(NewsReaderSheetTest, CloseAndLockWriteTheFieldsOffAndCloseNoLayerThatIsNotUp) {
  chat_.news_reader_title = "old";
  chat_.news_reader_body_rml = "<p>digest</p>";
  chat_.news_reader_failed = true;
  chat_.news_reader_has_nav = true;
  news_.Close();
  EXPECT_STREQ(chat_.news_reader_title.c_str(), "");
  EXPECT_STREQ(chat_.news_reader_body_rml.c_str(), "") << "the digest is bound only while it shows";
  EXPECT_FALSE(chat_.news_reader_failed);
  EXPECT_FALSE(chat_.news_reader_has_nav);
  EXPECT_TRUE(closed_.empty());
  EXPECT_EQ(ended_modal_, 0);

  chat_.news_reader_title = "old";
  news_.OnLocked(); // nothing open: nothing to close, the fields stay as they are
  EXPECT_STREQ(chat_.news_reader_title.c_str(), "old");
  news_.ForgetAll();
  EXPECT_STREQ(chat_.news_reader_title.c_str(), "");
  news_.OnChatDeleted("ai-1");
  news_.OnChatCleared("ai-1");
  EXPECT_TRUE(closed_.empty());
  EXPECT_FALSE(news_.IsUp());
}

TEST_F(NewsReaderSheetTest, WithNothingReadTheRowsStayAsDrawn) {
  std::vector<MessageDisplayRow> rows(1);
  rows[0].message_id = "m1";
  rows[0].content_rml = "<a class=\"news-link\">Item 1</a>";
  news_.MarkReadItems(rows, "ai-1", {{"m1", "[Item 1](https://news.example/a)"}});
  EXPECT_STREQ(rows[0].content_rml.c_str(), "<a class=\"news-link\">Item 1</a>");
  news_.MarkReadItems(rows, "", {{"m1", "text"}});
  news_.MarkReadItems(rows, "ai-1", {});
  EXPECT_STREQ(rows[0].content_rml.c_str(), "<a class=\"news-link\">Item 1</a>");
}

} // namespace
} // namespace pp::dude::present
