// RemoveEachFile: every file is tried on its own, so one that is refused leaves only itself. Everything runs on the
// real file system inside the test's own temp folder. A refusal is made the platform's way: on Windows a file held open
// without delete sharing, elsewhere a folder without write permission (each test asserts the refusal is real first).
#include "platform/RemoveEachFile.h"
#include "platform/testing/RefusedFile.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>

namespace pp::dude::platform {
namespace {

namespace fs = std::filesystem;

using test_files::Exists;
using test_files::RefusedFile;
using test_files::Touch;

class RemoveEachFileTest : public ::testing::Test {
protected:
  void SetUp() override {
    static std::atomic<int> counter{0};
    root_ = fs::temp_directory_path() /
            ("pp_remove_each_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
             "_" + std::to_string(counter++) + "_" + std::to_string(std::random_device{}()));
    fs::create_directories(root_);
  }
  void TearDown() override {
    std::error_code ec;
    fs::remove_all(root_, ec);
  }
  fs::path root_;
};

TEST_F(RemoveEachFileTest, ATreeGoesWhole) {
  const fs::path tree = root_ / "tree";
  Touch(tree / "a.jpg");
  Touch(tree / "chat" / "b.jpg");
  Touch(tree / "chat" / "deeper" / "c.ogg");
  fs::create_directories(tree / "empty");

  EXPECT_EQ(RemoveEachFile(tree), 0u);
  EXPECT_FALSE(Exists(tree));
}

TEST_F(RemoveEachFileTest, NothingThereAndOneFile) {
  EXPECT_EQ(RemoveEachFile(root_ / "missing"), 0u);
  EXPECT_EQ(RemoveEachFile(fs::path()), 0u);
  Touch(root_ / "one.txt");
  EXPECT_EQ(RemoveEachFile(root_ / "one.txt"), 0u);
  EXPECT_FALSE(Exists(root_ / "one.txt"));
}

TEST_F(RemoveEachFileTest, ALinkGoesAsItselfAndWhatItPointsAtStays) {
  const fs::path outside = root_ / "outside";
  Touch(outside / "kept.txt");
  const fs::path tree = root_ / "tree";
  fs::create_directories(tree);
  std::error_code ec;
  fs::create_directory_symlink(outside, tree / "link", ec);
  if (ec) {
    GTEST_SKIP() << "links cannot be made here: " << ec.message(); // Windows without the developer setting
  }

  EXPECT_EQ(RemoveEachFile(tree), 0u);
  EXPECT_FALSE(Exists(tree));
  EXPECT_TRUE(Exists(outside / "kept.txt"));
}

TEST_F(RemoveEachFileTest, ARefusedFileLeavesOnlyItself) {
  const fs::path tree = root_ / "tree";
  // Names on both sides of the refused one, so it is met in the middle whatever order the folder is read in.
  for (const char* name : {"a", "m", "z"}) {
    Touch(tree / name / "view.jpg");
    Touch(tree / (std::string(name) + ".jpg"));
  }
  RefusedFile refused(tree / "k" / "held.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";

  EXPECT_EQ(RemoveEachFile(tree), 1u);
  EXPECT_TRUE(Exists(tree / "k" / "held.jpg"));
  for (const char* name : {"a", "m", "z"}) {
    EXPECT_FALSE(Exists(tree / name)) << name;
    EXPECT_FALSE(Exists(tree / (std::string(name) + ".jpg"))) << name;
  }

  refused.Release();
  EXPECT_EQ(RemoveEachFile(tree), 0u) << "the next try takes what stayed";
  EXPECT_FALSE(Exists(tree));
}

TEST_F(RemoveEachFileTest, EachRefusedFileIsCounted) {
  const fs::path tree = root_ / "tree";
  Touch(tree / "a.jpg");
  RefusedFile first(tree / "one" / "held.jpg");
  RefusedFile second(tree / "two" / "held.jpg");
  ASSERT_TRUE(first.Holds() && second.Holds()) << "the refusal this test is about is not made on this machine";

  const auto started = std::chrono::steady_clock::now();
  EXPECT_EQ(RemoveEachFile(tree), 2u);
  // The waits are shared by the call (about 0.13 s on Windows); the bound only catches waits per file adding up.
  EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(2));
  EXPECT_FALSE(Exists(tree / "a.jpg"));
}

TEST_F(RemoveEachFileTest, PathsInOneCallAreEachTriedAndCountedTogether) {
  Touch(root_ / "one" / "a.ogg");
  Touch(root_ / "two" / "b.ogg");
  RefusedFile refused(root_ / "three" / "held" / "c.ogg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";

  EXPECT_EQ(RemoveEachFile({root_ / "one", root_ / "three", root_ / "two", fs::path()}), 1u);
  EXPECT_FALSE(Exists(root_ / "one"));
  EXPECT_FALSE(Exists(root_ / "two"));
  EXPECT_TRUE(Exists(root_ / "three" / "held" / "c.ogg"));
}

#ifdef _WIN32
TEST_F(RemoveEachFileTest, AHandleClosedDuringTheWaitsLetsTheFileGo) {
  const fs::path tree = root_ / "tree";
  RefusedFile refused(tree / "held.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";
  std::thread closer([&refused] {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    refused.Release();
  });

  const size_t stayed = RemoveEachFile(tree);
  closer.join();
  EXPECT_EQ(stayed, 0u);
  EXPECT_FALSE(Exists(tree));
}
#endif

} // namespace
} // namespace pp::dude::platform
