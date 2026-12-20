// A chat's attachment read in the app (projects/in-app-reader ir1) with fake ports: the size is checked before anything
// is decrypted (a file over the limit never has its plaintext read), the bytes are checked against the type and read
// into blocks on the worker, the page opens on the UI thread with its source, and the lock (Forget) drops a read that
// comes back after it. The worker and the UI thread are queues the test runs.
#include "present/AttachmentRead.h"

#include "i18n/LocalizationService.h"
#include "present/document/DocumentBytes.h"

#include <gtest/gtest.h>

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

class AttachmentReadTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() { ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR)); }

  void SetUp() override {
    LocalizationService::Instance().SetPreferredLanguage("en");
    facts_.mime = "text/markdown";
    facts_.filename = "folder/notes.md";
    facts_.declared_bytes = 20;
    facts_.content_hash = {1, 2, 3};
  }

  AttachmentReadPorts Ports() {
    AttachmentReadPorts ports;
    ports.post_worker = [this](std::function<void()> task) { worker_.push_back(std::move(task)); };
    ports.post_ui = [this](std::function<void()> task) { ui_.push_back(std::move(task)); };
    ports.facts = [this](const std::string& thread_id, const std::string& message_id) {
      asked_ = thread_id + "/" + message_id;
      return has_message_ ? std::optional<AttachmentReadFacts>(facts_) : std::nullopt;
    };
    ports.stored_bytes = [this](const std::vector<uint8_t>& content_hash) {
      EXPECT_EQ(content_hash, facts_.content_hash);
      return stored_;
    };
    ports.plaintext = [this](const std::vector<uint8_t>&) -> Roe<ByteVector> {
      ++plaintext_reads_;
      if (!plaintext_ok_) {
        return Error("locked");
      }
      return ByteVector(plain_.begin(), plain_.end());
    };
    ports.show = [this](ReadDocument document) { shown_.push_back(std::move(document)); };
    ports.decode_picture = [this](const ByteVector& bytes, const std::string& type_hint) {
      ++decodes_;
      hints_.push_back(type_hint);
      PictureDecodeAnswer answer;
      answer.too_large = decode_too_large_;
      if (decode_ok_) {
        answer.pixels =
            ReadPicturePixels{2, 1, 4000, 2000, std::vector<uint8_t>(8, static_cast<uint8_t>(bytes.size()))};
      }
      return answer;
    };
    ports.show_picture = [this](ReadPicture picture) { pictures_.push_back(std::move(picture)); };
    ports.fail = [this](const std::string& message_id, const std::string& text) {
      failed_ids_.push_back(message_id);
      fails_.push_back(text);
    };
    return ports;
  }

  static void Run(std::deque<std::function<void()>>& queue) {
    while (!queue.empty()) {
      auto task = std::move(queue.front());
      queue.pop_front();
      task();
    }
  }
  void RunAll() {
    Run(worker_);
    Run(ui_);
  }

  AttachmentReadFacts facts_;
  bool has_message_ = true;
  uint64_t stored_ = 100;
  std::string plain_ = "# Notes\n\nSome text.\n";
  bool plaintext_ok_ = true;
  int plaintext_reads_ = 0;
  std::string asked_;
  std::deque<std::function<void()>> worker_;
  std::deque<std::function<void()>> ui_;
  std::vector<ReadDocument> shown_;
  std::vector<std::string> fails_;
  std::vector<std::string> failed_ids_;
  bool decode_ok_ = true;
  bool decode_too_large_ = false;
  int decodes_ = 0;
  std::vector<std::string> hints_;
  std::vector<ReadPicture> pictures_;
};

TEST_F(AttachmentReadTest, AFileIsReadOnTheWorkerAndOpensWithItsSource) {
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  EXPECT_TRUE(flow.Reading("m1"));
  EXPECT_FALSE(flow.Begin("t1", "m1")) << "a second tap waits for the first";
  EXPECT_EQ(plaintext_reads_, 0) << "nothing is read on the UI thread";
  Run(worker_);
  EXPECT_EQ(asked_, "t1/m1");
  EXPECT_EQ(plaintext_reads_, 1);
  EXPECT_TRUE(shown_.empty()) << "the page opens on the UI thread";
  Run(ui_);
  EXPECT_FALSE(flow.Reading("m1"));
  ASSERT_EQ(shown_.size(), 1u);
  const ReadDocument& page = shown_[0];
  EXPECT_EQ(page.title, "notes.md") << "the sender's name, no folders";
  ASSERT_EQ(page.blocks.size(), 2u);
  EXPECT_EQ(page.blocks[0].kind, DocumentBlock::Kind::Heading);
  EXPECT_EQ(page.blocks[1].text, "Some text.");
  EXPECT_EQ(page.note_key, "");
  ASSERT_TRUE(page.source);
  EXPECT_EQ(*page.source, (DocumentSource{"t1", "m1"}));
  EXPECT_TRUE(fails_.empty());
}

TEST_F(AttachmentReadTest, AFileOverTheLimitNeverHasItsBytesRead) {
  facts_.declared_bytes = kTextReadLimitBytes + 1;
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  RunAll();
  EXPECT_EQ(plaintext_reads_, 0) << "refused before anything is decrypted";
  ASSERT_EQ(shown_.size(), 1u);
  EXPECT_TRUE(shown_[0].blocks.empty());
  EXPECT_EQ(shown_[0].note_key, kDocumentTooLargeNote);
  EXPECT_TRUE(shown_[0].source) << "the page offers another app";

  // Declared small, stored large (a large file renamed .md): the stored copy decides.
  shown_.clear();
  facts_.declared_bytes = 20;
  stored_ = kTextReadLimitBytes + kReadStoredOverheadSlack + 1;
  ASSERT_TRUE(flow.Begin("t1", "m2"));
  RunAll();
  EXPECT_EQ(plaintext_reads_, 0);
  ASSERT_EQ(shown_.size(), 1u);
  EXPECT_EQ(shown_[0].note_key, kDocumentTooLargeNote);
}

TEST_F(AttachmentReadTest, BytesThatAreNotWhatTheNameSaysAreShownAsUnreadable) {
  plain_ = std::string("\x89PNG\r\n\x1a\n\0\0", 10);
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  RunAll();
  ASSERT_EQ(shown_.size(), 1u);
  EXPECT_TRUE(shown_[0].blocks.empty());
  EXPECT_EQ(shown_[0].note_key, kDocumentUnreadableNote);
}

TEST_F(AttachmentReadTest, AFileNotHereOrNotReadableSaysSoAndOpensNoPage) {
  stored_ = 0;
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  RunAll();
  EXPECT_EQ(plaintext_reads_, 0) << "not downloaded: nothing to decrypt";
  EXPECT_TRUE(shown_.empty());
  ASSERT_EQ(fails_.size(), 1u);
  EXPECT_EQ(fails_[0], "Attachment isn't ready yet");
  EXPECT_EQ(failed_ids_, (std::vector<std::string>{"m1"})) << "the spinner of that message goes";

  stored_ = 100;
  plaintext_ok_ = false;
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  RunAll();
  EXPECT_TRUE(shown_.empty());
  EXPECT_EQ(fails_.size(), 2u);

  has_message_ = false;
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  RunAll();
  EXPECT_TRUE(shown_.empty());
  EXPECT_EQ(fails_.size(), 3u);
}

TEST_F(AttachmentReadTest, TheLockBeforeTheReadComesBackShowsNothing) {
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1"));
  Run(worker_);
  flow.Forget();
  EXPECT_FALSE(flow.Reading("m1"));
  Run(ui_);
  EXPECT_TRUE(shown_.empty());
  EXPECT_TRUE(fails_.empty());
}

TEST_F(AttachmentReadTest, AReadThatComesBackAfterTheFlowIsGoneDoesNothing) {
  {
    AttachmentReadFlow flow(Ports());
    ASSERT_TRUE(flow.Begin("t1", "m1"));
  }
  RunAll();
  EXPECT_TRUE(shown_.empty());
}

TEST_F(AttachmentReadTest, APictureIsDecodedOnTheWorkerAndOnlyItsPixelsComeBack) {
  facts_.mime = "image/jpeg";
  facts_.filename = "Photos/IMG_0001.JPG";
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1", AttachmentReadKind::Picture));
  Run(worker_);
  EXPECT_EQ(plaintext_reads_, 1);
  EXPECT_EQ(decodes_, 1);
  EXPECT_EQ(hints_, (std::vector<std::string>{"jpg"})) << "the decoder's hint, from the name";
  EXPECT_TRUE(pictures_.empty()) << "it opens on the UI thread";
  Run(ui_);
  ASSERT_EQ(pictures_.size(), 1u);
  EXPECT_TRUE(shown_.empty()) << "no document page";
  const ReadPicture& picture = pictures_[0];
  EXPECT_EQ(picture.title, "IMG_0001.JPG");
  ASSERT_TRUE(picture.pixels);
  EXPECT_EQ(picture.pixels->width, 2);
  EXPECT_EQ(picture.pixels->full_width, 4000);
  EXPECT_EQ(picture.note_key, "");
  EXPECT_EQ(picture.source, (DocumentSource{"t1", "m1"}));
}

TEST_F(AttachmentReadTest, APictureOverTheLimitIsNeitherReadNorDecoded) {
  facts_.mime = "image/png";
  facts_.declared_bytes = kPictureReadLimitBytes + 1;
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1", AttachmentReadKind::Picture));
  RunAll();
  EXPECT_EQ(plaintext_reads_, 0);
  EXPECT_EQ(decodes_, 0);
  ASSERT_EQ(pictures_.size(), 1u);
  EXPECT_FALSE(pictures_[0].pixels);
  EXPECT_EQ(pictures_[0].note_key, kDocumentTooLargeNote) << "the viewer says so and offers another app";

  pictures_.clear();
  facts_.declared_bytes = 20;
  stored_ = kPictureReadLimitBytes + kReadStoredOverheadSlack + 1;
  ASSERT_TRUE(flow.Begin("t1", "m2", AttachmentReadKind::Picture));
  RunAll();
  EXPECT_EQ(plaintext_reads_, 0) << "the stored copy decides too";
  ASSERT_EQ(pictures_.size(), 1u);
  EXPECT_EQ(pictures_[0].note_key, kDocumentTooLargeNote);
}

TEST_F(AttachmentReadTest, APictureTheDecoderCannotShowSaysSo) {
  facts_.mime = "image/heic";
  facts_.filename = "IMG_0002.HEIC";
  decode_ok_ = false;
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1", AttachmentReadKind::Picture));
  RunAll();
  ASSERT_EQ(pictures_.size(), 1u);
  EXPECT_FALSE(pictures_[0].pixels);
  EXPECT_EQ(pictures_[0].note_key, kDocumentUnreadableNote);

  decode_too_large_ = true; // more pixels than kPictureMaxPixels
  pictures_.clear();
  ASSERT_TRUE(flow.Begin("t1", "m1", AttachmentReadKind::Picture));
  RunAll();
  ASSERT_EQ(pictures_.size(), 1u);
  EXPECT_EQ(pictures_[0].note_key, kDocumentTooLargeNote);
}

TEST_F(AttachmentReadTest, ThePictureReadByTheLockShowsNothing) {
  facts_.mime = "image/png";
  AttachmentReadFlow flow(Ports());
  ASSERT_TRUE(flow.Begin("t1", "m1", AttachmentReadKind::Picture));
  Run(worker_);
  flow.Forget();
  Run(ui_);
  EXPECT_TRUE(pictures_.empty());
}

TEST_F(AttachmentReadTest, ANameWithNoFileNameIsAnAttachment) {
  EXPECT_EQ(ReadTitleOf(""), "attachment");
  EXPECT_EQ(ReadTitleOf("a\\b\\c.txt"), "c.txt");
  EXPECT_EQ(ReadTitleOf("dir/"), "attachment");
}

} // namespace
} // namespace pp::dude::present
