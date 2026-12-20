// Document pages (DocumentPages): a file opens on a page pushed like any page ("document"), titled with its document;
// the one model shows the top page's blocks and is filled again from a page's document when it comes back on top
// (projects/nav-stacks NV005); a popped page is forgotten; with nothing to show the page says why.
#include "present/document/DocumentPages.h"

#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

class DocumentPagesTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() { ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR)); }

  void SetUp() override {
    LocalizationService::Instance().SetPreferredLanguage("en");
    view::ShellNavigationPorts shell;
    shell.push_page = [this](const view::PaneSpec& spec) {
      pushed_.push_back(spec.key);
      return next_id_++;
    };
    pages_.BindShellNavigation(shell);
  }

  std::string Text(const size_t row) const { return pages_.ModelForTest().rows().at(row).text.c_str(); }
  std::string Kind(const size_t row) const { return pages_.ModelForTest().rows().at(row).kind.c_str(); }

  DocumentPages pages_;
  std::vector<std::string> pushed_;
  int next_id_ = 7;
};

TEST_F(DocumentPagesTest, AFileOpensOnAPageOfItsOwnTitledWithIt) {
  const int id = pages_.Open({"zlib", DocumentFormat::Markdown, "## Licence\n\n- one\n\n```\nkept  as is\n```\n"});
  EXPECT_EQ(id, 7);
  EXPECT_EQ(pushed_, (std::vector<std::string>{"document"}));
  EXPECT_EQ(pages_.PageTitle(id), "zlib");
  ASSERT_EQ(pages_.ModelForTest().rows().size(), 3u);
  EXPECT_EQ(Kind(0), "h2");
  EXPECT_EQ(Kind(1), "item");
  EXPECT_EQ(std::string(pages_.ModelForTest().rows()[1].marker.c_str()), "\xE2\x80\xA2");
  EXPECT_EQ(Kind(2), "code");
  EXPECT_EQ(Text(2), "kept  as is");
  EXPECT_EQ(std::string(pages_.ModelForTest().note().c_str()), "") << "no note over blocks";
}

TEST_F(DocumentPagesTest, APageShownAgainShowsItsOwnDocumentAndAPoppedOneIsForgotten) {
  const int first = pages_.Open({"First", DocumentFormat::Text, "one"});
  const int second = pages_.Open({"Second", DocumentFormat::Text, "two"});
  EXPECT_EQ(Text(0), "two");
  pages_.OnPagePopped(second);
  pages_.OnPageShown(first);
  EXPECT_EQ(Text(0), "one") << "the page under shows its file again";
  EXPECT_EQ(pages_.PageTitle(second), "");
  pages_.OnPageShown(second);
  EXPECT_EQ(Text(0), "one") << "a popped page shows nothing again";
}

TEST_F(DocumentPagesTest, NothingToShowSaysWhy) {
  pages_.Open({"Empty", DocumentFormat::Text, "\n\n"});
  EXPECT_TRUE(pages_.ModelForTest().rows().empty());
  EXPECT_EQ(std::string(pages_.ModelForTest().note().c_str()), "There is nothing to show in this file.");
  pages_.Open({"Scan", DocumentFormat::Pdf, "%PDF-1.4\n%%EOF\n"});
  EXPECT_EQ(std::string(pages_.ModelForTest().note().c_str()), "This PDF has no text that can be shown here.");
}

TEST_F(DocumentPagesTest, WithNoShellNothingOpens) {
  DocumentPages alone;
  EXPECT_EQ(alone.Open({"x", DocumentFormat::Text, "x"}), 0);
  EXPECT_TRUE(alone.ModelForTest().rows().empty());
}

} // namespace
} // namespace pp::dude::present
