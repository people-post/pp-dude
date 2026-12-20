// Document pages (DocumentPages): a file opens on a page pushed like any page ("document"), titled with its document;
// the one model shows the top page's blocks and is filled again from a page's document when it comes back on top
// (projects/nav-stacks NV005); a popped page is forgotten; with nothing to show the page says why. An attachment read in
// the app (projects/in-app-reader) keeps its blocks, offers "Open in another app" and goes at the lock.
#include "present/document/DocumentPages.h"

#include "i18n/LocalizationService.h"

#include <gtest/gtest.h>

#include <algorithm>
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
      on_stack_.push_back(next_id_);
      return next_id_++;
    };
    shell.has_transient = [this](const int page_id) {
      return std::find(on_stack_.begin(), on_stack_.end(), page_id) != on_stack_.end();
    };
    shell.close_transient = [this](const int page_id) {
      // Pops the page and those over it, each with its popped notice, as ShellHost::CloseTransient.
      while (!on_stack_.empty()) {
        const int top = on_stack_.back();
        on_stack_.pop_back();
        closed_.push_back(top);
        pages_.OnPagePopped(top);
        if (top == page_id) {
          break;
        }
      }
    };
    pages_.BindShellNavigation(shell);
    pages_.BindOpenElsewhere([this](const DocumentSource& source) { elsewhere_.push_back(source); });
  }

  static ReadDocument Read(const std::string& title, const std::string& text, const std::string& message_id) {
    ReadDocument read;
    read.title = title;
    read.blocks.push_back({DocumentBlock::Kind::Lines, 0, "", text});
    read.source = DocumentSource{"t1", message_id};
    return read;
  }

  std::string Text(const size_t row) const { return pages_.ModelForTest().rows().at(row).text.c_str(); }
  std::string Kind(const size_t row) const { return pages_.ModelForTest().rows().at(row).kind.c_str(); }

  DocumentPages pages_;
  std::vector<std::string> pushed_;
  std::vector<int> on_stack_;
  std::vector<int> closed_;
  std::vector<DocumentSource> elsewhere_;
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

TEST_F(DocumentPagesTest, AReadPageShownAgainIsFilledFromItsBlocks) {
  // The page keeps blocks only (no bytes to read again): shown again, it is filled from them.
  const int read = pages_.OpenRead(Read("notes.txt", "kept blocks", "m1"));
  pages_.Open({"Licence", DocumentFormat::Text, "licence text"});
  EXPECT_EQ(Text(0), "licence text");
  pages_.OnPageShown(read);
  ASSERT_EQ(pages_.ModelForTest().rows().size(), 1u);
  EXPECT_EQ(Text(0), "kept blocks");
  EXPECT_EQ(pages_.PageTitle(read), "notes.txt");
}

TEST_F(DocumentPagesTest, OnlyAnAttachmentsPageOffersAnotherApp) {
  pages_.Open({"Licence", DocumentFormat::Text, "licence text"});
  EXPECT_FALSE(pages_.ModelForTest().open_elsewhere());
  pages_.PressOpenElsewhereForTest();
  EXPECT_TRUE(elsewhere_.empty());

  ReadDocument too_large;
  too_large.title = "huge.pdf";
  too_large.note_key = kDocumentTooLargeNote;
  too_large.source = DocumentSource{"t1", "m9"};
  pages_.OpenRead(too_large);
  EXPECT_TRUE(pages_.ModelForTest().open_elsewhere());
  EXPECT_EQ(std::string(pages_.ModelForTest().note().c_str()), "This file is too large to show here.");
  pages_.PressOpenElsewhereForTest();
  ASSERT_EQ(elsewhere_.size(), 1u);
  EXPECT_EQ(elsewhere_[0], (DocumentSource{"t1", "m9"}));
}

TEST_F(DocumentPagesTest, AnAttachmentsHtmlOrPdfSaysItIsASimpleView) {
  // Read as an attachment is (ReadDocumentOf on a worker, then the source): HTML and PDF say so above their blocks.
  ReadDocument html = ReadDocumentOf("page.html", DocumentFormat::Html, "<p>Hello</p>");
  EXPECT_TRUE(html.simple_view);
  html.source = DocumentSource{"t1", "m1"};
  pages_.OpenRead(html);
  EXPECT_EQ(std::string(pages_.ModelForTest().lead().c_str()).rfind("A simple view, kept inside this app", 0), 0u);

  ReadDocument text = ReadDocumentOf("notes.txt", DocumentFormat::Text, "Hello");
  EXPECT_FALSE(text.simple_view) << "text and Markdown are shown whole";
  text.source = DocumentSource{"t1", "m2"};
  pages_.OpenRead(text);
  EXPECT_TRUE(pages_.ModelForTest().lead().empty());

  pages_.Open({"Licences", DocumentFormat::Html, "<p>Licence</p>"});
  EXPECT_TRUE(pages_.ModelForTest().lead().empty()) << "the app's own page has no other app to offer";

  ReadDocument scan = ReadDocumentOf("scan.pdf", DocumentFormat::Pdf, "%PDF-1.4\n%%EOF\n");
  scan.source = DocumentSource{"t1", "m3"};
  pages_.OpenRead(scan);
  EXPECT_TRUE(pages_.ModelForTest().lead().empty()) << "with nothing shown, the note says why instead";
}

TEST_F(DocumentPagesTest, TheLockPopsEveryAttachmentsPageAndClearsTheModel) {
  const int licence = pages_.Open({"Licence", DocumentFormat::Text, "licence text"});
  const int first = pages_.OpenRead(Read("a.txt", "secret a", "m1"));
  const int second = pages_.OpenRead(Read("b.txt", "secret b", "m2"));
  EXPECT_EQ(Text(0), "secret b");
  pages_.DropAttachmentPages();
  EXPECT_EQ(on_stack_, (std::vector<int>{licence})) << "the app's own text stays";
  EXPECT_TRUE(std::find(closed_.begin(), closed_.end(), first) != closed_.end());
  EXPECT_TRUE(std::find(closed_.begin(), closed_.end(), second) != closed_.end());
  EXPECT_TRUE(pages_.ModelForTest().rows().empty()) << "nothing read stays in the model";
  EXPECT_FALSE(pages_.ModelForTest().open_elsewhere());
  EXPECT_EQ(pages_.PageTitle(first), "");
  pages_.OnPageShown(second);
  EXPECT_TRUE(pages_.ModelForTest().rows().empty()) << "a dropped page shows nothing again";
  pages_.OnPageShown(licence);
  EXPECT_EQ(Text(0), "licence text");
}

TEST_F(DocumentPagesTest, WithNoShellNothingOpens) {
  DocumentPages alone;
  EXPECT_EQ(alone.Open({"x", DocumentFormat::Text, "x"}), 0);
  EXPECT_TRUE(alone.ModelForTest().rows().empty());
}

} // namespace
} // namespace pp::dude::present
