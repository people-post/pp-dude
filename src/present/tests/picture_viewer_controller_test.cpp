// A picture read for the in-app viewer as the page shows it (projects/in-app-reader ir3): the decoded pixels are
// shared with the page, never copied, and with no pixels the note says why.
#include "present/picture/PictureViewerController.h"

#include <gtest/gtest.h>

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

} // namespace
} // namespace pp::dude::present
