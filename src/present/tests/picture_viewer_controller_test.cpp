// A picture read for the in-app viewer as the page shows it (projects/in-app-reader ir3): the decoded pixels are
// shared with the page, never copied, and with no pixels the note says why.
#include "present/picture/PictureViewerController.h"

#include <gtest/gtest.h>

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

TEST(PictureViewerControllerTest, ThePixelsAreSharedWithThePageNotCopied) {
  auto pixels = std::make_shared<ReadPicturePixels>();
  pixels->width = 2;
  pixels->height = 1;
  pixels->full_width = 4000;
  pixels->full_height = 2000;
  pixels->rgba.assign(8, 7);
  ReadPicture read;
  read.title = "IMG_0001.JPG";
  read.pixels = pixels;
  const view::PictureViewerPicture shown = ViewerPictureOf(read, "unused");
  EXPECT_EQ(shown.title, "IMG_0001.JPG");
  EXPECT_EQ(shown.width, 2);
  EXPECT_EQ(shown.height, 1);
  EXPECT_EQ(shown.full_width, 4000);
  EXPECT_EQ(shown.full_height, 2000);
  ASSERT_TRUE(shown.rgba);
  EXPECT_EQ(shown.rgba.get(), &pixels->rgba) << "the same bytes";
  EXPECT_TRUE(shown.note.empty());

  const std::weak_ptr<const ReadPicturePixels> watch = pixels;
  pixels.reset();
  read.pixels.reset();
  EXPECT_FALSE(watch.expired()) << "the page's copy keeps them alive";
  std::shared_ptr<const std::vector<uint8_t>> rgba = shown.rgba;
  EXPECT_EQ(rgba->size(), 8u);
}

TEST(PictureViewerControllerTest, WithNoPixelsTheNoteSaysWhy) {
  ReadPicture read;
  read.title = "IMG_0002.HEIC";
  read.note_key = "document.unreadable";
  const view::PictureViewerPicture shown = ViewerPictureOf(read, "This file can't be shown here.");
  EXPECT_FALSE(shown.rgba);
  EXPECT_EQ(shown.width, 0);
  EXPECT_EQ(shown.note, "This file can't be shown here.");
}

// A profile photo opens in the same viewer once a worker has read it (projects/in-app-reader): the shell gets the
// viewer's layer, and a close or another picture before the answer wins.
class PictureViewerPhotoTest : public ::testing::Test {
protected:
  void SetUp() override {
    viewer_ = std::make_unique<PictureViewerController>();
    view::ShellNavigationPorts navigation;
    navigation.push_layer = [this](const view::PaneSpec& spec) {
      pushed_.push_back(spec.key);
      return 40 + static_cast<int>(pushed_.size());
    };
    navigation.close_layer = [this](const int layer) { closed_.push_back(layer); };
    viewer_->BindShellNavigation(std::move(navigation));
    ProfilePhotoPorts ports;
    ports.post_worker = [this](std::function<void()> task) { worker_.push_back(std::move(task)); };
    ports.post_ui = [this](std::function<void()> task) { ui_.push_back(std::move(task)); };
    ports.read_file = [this](const std::string& path, uint64_t) -> std::optional<ByteVector> {
      read_.push_back(path);
      return ByteVector{1, 2, 3};
    };
    ports.decode = [](const ByteVector&, const std::string&) {
      PictureDecodeAnswer answer;
      answer.pixels = ReadPicturePixels{1, 1, 1, 1, std::vector<uint8_t>(4, 255)};
      return answer;
    };
    viewer_->BindPhotoPorts(std::move(ports));
  }

  static void Run(std::deque<std::function<void()>>& queue) {
    while (!queue.empty()) {
      std::function<void()> task = std::move(queue.front());
      queue.pop_front();
      task();
    }
  }

  std::unique_ptr<PictureViewerController> viewer_;
  std::vector<std::string> pushed_;
  std::vector<int> closed_;
  std::vector<std::string> read_;
  std::deque<std::function<void()>> worker_;
  std::deque<std::function<void()>> ui_;
};

TEST_F(PictureViewerPhotoTest, ThePhotoIsReadOnTheWorkerAndShownInTheViewer) {
  viewer_->OpenPhoto("/profile/icon", "Alice");
  EXPECT_TRUE(read_.empty()) << "nothing is read on the UI thread";
  EXPECT_FALSE(viewer_->IsOpen());
  Run(worker_);
  EXPECT_EQ(read_, std::vector<std::string>{"/profile/icon"});
  EXPECT_FALSE(viewer_->IsOpen()) << "shown on the UI thread";
  Run(ui_);
  EXPECT_TRUE(viewer_->IsOpen());
  EXPECT_EQ(pushed_, std::vector<std::string>{"picture_viewer"});
  viewer_->Close();
  EXPECT_FALSE(viewer_->IsOpen());
  EXPECT_EQ(closed_, std::vector<int>{41});
}

TEST_F(PictureViewerPhotoTest, AClosedViewerIsNotReopenedByALateAnswer) {
  viewer_->OpenPhoto("/profile/icon", "Alice");
  Run(worker_);
  viewer_->Close(); // the lock, a sign-out, a profile reset
  Run(ui_);
  EXPECT_FALSE(viewer_->IsOpen());
  EXPECT_TRUE(pushed_.empty());
}

TEST_F(PictureViewerPhotoTest, TheLatestOpenWins) {
  viewer_->OpenPhoto("/profile/first", "Alice");
  viewer_->OpenPhoto("/profile/second", "Bob");
  Run(worker_);
  Run(ui_);
  EXPECT_EQ(pushed_.size(), 1u) << "the first answer is stale: only the second opens the viewer";
  EXPECT_TRUE(viewer_->IsOpen());
}

TEST_F(PictureViewerPhotoTest, AnAnswerAfterTheViewerIsGoneDoesNothing) {
  viewer_->OpenPhoto("/profile/icon", "Alice");
  Run(worker_);
  viewer_.reset();
  Run(ui_);
  EXPECT_TRUE(pushed_.empty());
}

TEST_F(PictureViewerPhotoTest, NoPathOpensNothing) {
  viewer_->OpenPhoto("", "Alice");
  EXPECT_TRUE(worker_.empty());
  EXPECT_FALSE(viewer_->IsOpen());
}

} // namespace
} // namespace pp::dude::present
