#include "app/DebugLogHistory.h"

#include "common/Utilities.h"
#include "core/diagnostics/LogFile.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace pbr {
namespace {

class DebugLogHistoryTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() / ("pp_debug_history_" + pp::util::GenerateUuid());
    std::filesystem::create_directories(dir_);
    path_ = (dir_ / "pp-browser.log").string();
  }
  void TearDown() override { std::filesystem::remove_all(dir_); }

  static void Write(const std::string& path, const std::string& contents) { std::ofstream(path) << contents; }
  static std::string Read(const std::string& path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file), {});
  }

  std::filesystem::path dir_;
  std::string path_;
};

TEST_F(DebugLogHistoryTest, KeepsTheCurrentAndFivePreviousLaunches) {
  for (int launch = 0; launch < 12; ++launch) {
    pp::core::LogFile::Rotate(path_);
    Write(path_, std::to_string(launch));
    PruneDebugLogHistory(path_);
  }
  EXPECT_EQ(Read(path_), "11");
  for (std::size_t i = 1; i <= 5; ++i) {
    EXPECT_EQ(Read(pp::core::LogFile::RotatedPath(path_, i)), std::to_string(11 - i));
  }
  EXPECT_FALSE(std::filesystem::exists(pp::core::LogFile::RotatedPath(path_, 6)));
  EXPECT_EQ(pp::core::LogFile::FamilyFiles(path_).size(), 6U);
}

TEST_F(DebugLogHistoryTest, RemovesOlderHistoryWithoutTouchingOtherFiles) {
  Write(path_, "current");
  Write(pp::core::LogFile::RotatedPath(path_, 1), "previous");
  Write(pp::core::LogFile::RotatedPath(path_, 5), "fifth");
  Write(pp::core::LogFile::RotatedPath(path_, 100), "old collection");
  const std::string unrelated = (dir_ / "pp-browser.notes.log").string();
  const std::string other_family = (dir_ / "metrics.log").string();
  Write(unrelated, "other file");
  Write(other_family, "old metrics");

  PruneDebugLogHistory(path_);

  EXPECT_EQ(Read(path_), "current");
  EXPECT_EQ(Read(pp::core::LogFile::RotatedPath(path_, 1)), "previous");
  EXPECT_EQ(Read(pp::core::LogFile::RotatedPath(path_, 5)), "fifth");
  EXPECT_FALSE(std::filesystem::exists(pp::core::LogFile::RotatedPath(path_, 100)));
  EXPECT_EQ(Read(unrelated), "other file");
  EXPECT_EQ(Read(other_family), "old metrics");
}

} // namespace
} // namespace pbr
