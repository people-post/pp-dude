// The UI strips the leading '/' of an absolute path (SystemInterface::JoinPath), so a file in the data dir reaches the
// file interface as "home/..." and the <img> drew a white box.
#include "platform/SdlAssetFileInterface.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

std::filesystem::path WriteTempFile() {
  const auto path = std::filesystem::temp_directory_path() / "pp_sdl_asset_file_interface_test.bin";
  std::ofstream(path, std::ios::binary) << "picture";
  return path;
}

std::string ReadAll(SdlAssetFileInterface& files, const std::string& path) {
  const ui::FileHandle handle = files.Open(path);
  if (!handle) {
    return {};
  }
  std::string out(files.Length(handle), '\0');
  files.Read(out.data(), out.size(), handle);
  files.Close(handle);
  return out;
}

TEST(SdlAssetFileInterfaceTest, AnAbsolutePathWithItsSlashStrippedStillOpens) {
  const auto path = WriteTempFile();
  SdlAssetFileInterface files;
  const std::string absolute = path.string();
  EXPECT_EQ(ReadAll(files, absolute), "picture");
  if (absolute.front() == '/') { // a drive path ("C:\\...") is never stripped
    EXPECT_EQ(ReadAll(files, absolute.substr(1)), "picture");
  }
  std::filesystem::remove(path);
}

TEST(SdlAssetFileInterfaceTest, AMissingFileDoesNotOpen) {
  SdlAssetFileInterface files;
  EXPECT_FALSE(files.Open("no/such/pp-file.jpg"));
}

} // namespace
} // namespace pp::dude::platform
