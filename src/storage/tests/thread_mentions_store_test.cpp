// The unread-mention marker (group-chat G015): per message, dropped with the message, the opened thread or the
// deleted one.
#include "storage/SqliteThreadMentionsStore.h"

#include "common/Utilities.h"
#include "storage/SqliteThreadStore.h"
#include "UnlockedThreadStore.h"

#include <filesystem>
#include <gtest/gtest.h>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

class ThreadMentionsStoreTest : public ::testing::Test {
protected:
  void SetUp() override {
    data_dir_ = std::filesystem::temp_directory_path() / ("pp_thread_mentions_" + util::GenerateUuid());
    std::filesystem::remove_all(data_dir_);
    store_ = test::MakeUnlockedThreadStore(data_dir_.string());
    ASSERT_TRUE(store_->ListThreads());
    mentions_ = std::make_unique<SqliteThreadMentionsStore>(store_->ProfileDbPath());
  }

  void TearDown() override {
    mentions_.reset();
    store_.reset();
    std::filesystem::remove_all(data_dir_);
  }

  std::filesystem::path data_dir_;
  std::unique_ptr<SqliteThreadStore> store_;
  std::unique_ptr<SqliteThreadMentionsStore> mentions_;
};

TEST_F(ThreadMentionsStoreTest, TheOldestUnreadMentionIsWhereTheChatOpens) {
  EXPECT_TRUE(mentions_->Threads()->empty());
  EXPECT_FALSE(mentions_->Oldest("hike").value());
  ASSERT_TRUE(mentions_->Add("hike", "m-later", 2000));
  ASSERT_TRUE(mentions_->Add("hike", "m-first", 1000));
  ASSERT_TRUE(mentions_->Add("hike", "m-first", 1000)) << "the same message twice: one row";
  ASSERT_TRUE(mentions_->Add("books", "m-x", 1500));
  EXPECT_EQ(*mentions_->Threads(), (std::set<std::string>{"books", "hike"}));
  EXPECT_EQ(mentions_->Oldest("hike").value(), std::optional<std::string>("m-first"));
}

// A mention whose message says a time to come is kept as now: it is not Home's latest for good, and a mention read
// after it becomes the newest read one.
TEST_F(ThreadMentionsStoreTest, AMentionIsNeverAheadOfThisDevicesClock) {
  constexpr int64_t kYearMs = 365LL * 24 * 60 * 60 * 1000;
  const int64_t before = util::NowUnixMs();
  ASSERT_TRUE(mentions_->Add("hike", "m-ahead", before + kYearMs));
  auto latest = mentions_->Latest();
  const int64_t after = util::NowUnixMs();
  ASSERT_TRUE(latest && latest->has_value());
  EXPECT_GE((*latest)->created_at, before);
  EXPECT_LE((*latest)->created_at, after) << "not the message's time to come";

  ASSERT_TRUE(mentions_->MarkThreadRead("hike"));
  ASSERT_TRUE(mentions_->Add("hike", "m-next", util::NowUnixMs()));
  ASSERT_TRUE(mentions_->MarkThreadRead("hike"));
  latest = mentions_->Latest();
  ASSERT_TRUE(latest && latest->has_value());
  EXPECT_EQ((*latest)->message_id, "m-next") << "read after it, so the newest read";
}

TEST_F(ThreadMentionsStoreTest, ADeletedMessageOrAnOpenedChatLeavesNoMarker) {
  ASSERT_TRUE(mentions_->Add("hike", "m-1", 1000));
  ASSERT_TRUE(mentions_->Add("hike", "m-2", 2000));
  ASSERT_TRUE(mentions_->DropMessage("hike", "m-1"));
  EXPECT_EQ(mentions_->Oldest("hike").value(), std::optional<std::string>("m-2"));
  ASSERT_TRUE(mentions_->DropThread("hike"));
  EXPECT_TRUE(mentions_->Threads()->empty());
}

} // namespace
} // namespace pp::dude::storage
