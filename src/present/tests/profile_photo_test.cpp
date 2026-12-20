// A profile photo (the user's own or a contact's stored icon) opens in the picture viewer, as a chat's pictures do
// (projects/in-app-reader): read from its local file and decoded off the UI thread, titled with the person's name; a
// photo that can't be read says so in the viewer.
#include "present/picture/ProfilePhoto.h"

#include "core/base/PathUtf8.h"
#include "present/document/DocumentBlocks.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace pp::dude::present {
namespace {

// A 2 x 2 opaque red PNG.
const std::vector<uint8_t> kRedPng = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xb6, 0x0d, 0x24, 0x00, 0x00, 0x00, 0x11, 0x49,
    0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x84, 0x19, 0x60, 0x0c, 0x00, 0x47, 0xca, 0x07,
    0xf9, 0x67, 0x59, 0x6e, 0xb7, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

class ProfilePhotoTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp-profile-photo-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir_);
  }
  void TearDown() override {
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  // Writes `bytes` to `name` (UTF-8) in the test's folder; its path as UTF-8.
  std::string Write(const std::string& name, const std::vector<uint8_t>& bytes) const {
    const std::filesystem::path at = dir_ / PathFromUtf8(name);
    std::ofstream out(at, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return PathToUtf8(at);
  }

  static ProfilePhotoPorts RealPorts() {
    ProfilePhotoPorts ports;
    ports.read_file = ReadFileWithin;
    ports.decode = DecodeViewerPicture;
    return ports;
  }

  std::filesystem::path dir_;
};

TEST_F(ProfilePhotoTest, AStoredPhotoIsDecodedForTheViewerAndTitledWithTheName) {
  const std::string path = Write("icon", kRedPng); // a stored icon's name need not say its type
  const ReadPicture picture = ReadProfilePhoto(path, "Alice", RealPorts());
  EXPECT_EQ(picture.title, "Alice");
  ASSERT_TRUE(picture.pixels) << picture.note_key;
  EXPECT_TRUE(picture.note_key.empty());
  EXPECT_EQ(picture.pixels->width, 2);
  EXPECT_EQ(picture.pixels->height, 2);
  EXPECT_EQ(picture.pixels->full_width, 2);
  ASSERT_EQ(picture.pixels->rgba.size(), 16u);
  EXPECT_EQ(picture.pixels->rgba[0], 255);
  EXPECT_EQ(picture.pixels->rgba[1], 0);
  EXPECT_EQ(picture.pixels->rgba[3], 255);
}

TEST_F(ProfilePhotoTest, AFileNameInAnyScriptIsRead) {
  const std::string path = Write("头像 é.png", kRedPng);
  const ReadPicture picture = ReadProfilePhoto(path, "", RealPorts());
  EXPECT_TRUE(picture.title.empty());
  EXPECT_TRUE(picture.pixels) << picture.note_key;
}

TEST_F(ProfilePhotoTest, AMissingOrDamagedPhotoOpensTheViewerWithTheUnreadableNote) {
  const ReadPicture missing = ReadProfilePhoto(PathToUtf8(dir_ / "gone.png"), "Bob", RealPorts());
  EXPECT_EQ(missing.title, "Bob");
  EXPECT_FALSE(missing.pixels);
  EXPECT_EQ(missing.note_key, kDocumentUnreadableNote);

  const ReadPicture damaged = ReadProfilePhoto(Write("bad.png", {0x89, 'P', 'N', 'G', 1, 2, 3}), "Bob", RealPorts());
  EXPECT_FALSE(damaged.pixels);
  EXPECT_EQ(damaged.note_key, kDocumentUnreadableNote);

  const ReadPicture none = ReadProfilePhoto("", "Bob", RealPorts());
  EXPECT_EQ(none.note_key, kDocumentUnreadableNote);
}

TEST_F(ProfilePhotoTest, TooManyPixelsSayTooLarge) {
  ProfilePhotoPorts ports = RealPorts();
  ports.decode = [](const ByteVector&, const std::string&) {
    PictureDecodeAnswer answer;
    answer.too_large = true;
    return answer;
  };
  const ReadPicture picture = ReadProfilePhoto(Write("big.png", kRedPng), "Carol", ports);
  EXPECT_FALSE(picture.pixels);
  EXPECT_EQ(picture.note_key, kDocumentTooLargeNote);
}

TEST_F(ProfilePhotoTest, TheReadIsBoundedAndTheDecoderAskedOnlyForTheFile) {
  ProfilePhotoPorts ports;
  uint64_t asked_limit = 0;
  ports.read_file = [&asked_limit](const std::string&, const uint64_t limit) -> std::optional<ByteVector> {
    asked_limit = limit;
    return std::nullopt;
  };
  bool decoded = false;
  ports.decode = [&decoded](const ByteVector&, const std::string&) {
    decoded = true;
    return PictureDecodeAnswer{};
  };
  const ReadPicture picture = ReadProfilePhoto("/somewhere/icon.png", "Dan", ports);
  EXPECT_EQ(asked_limit, kPictureReadLimitBytes);
  EXPECT_FALSE(decoded) << "nothing read, nothing decoded";
  EXPECT_EQ(picture.note_key, kDocumentUnreadableNote);
}

TEST_F(ProfilePhotoTest, AFileIsReadWholeOnlyWithinTheLimit) {
  const std::string path = Write("icon.png", kRedPng);
  const std::optional<ByteVector> whole = ReadFileWithin(path, kRedPng.size());
  ASSERT_TRUE(whole);
  EXPECT_EQ(*whole, kRedPng);
  EXPECT_FALSE(ReadFileWithin(path, kRedPng.size() - 1)) << "longer than the limit: refused, not cut";
  EXPECT_FALSE(ReadFileWithin(Write("empty.png", {}), 1024)) << "an empty file is no photo";
  EXPECT_FALSE(ReadFileWithin(PathToUtf8(dir_ / "gone.png"), 1024));
}

} // namespace
} // namespace pp::dude::present
