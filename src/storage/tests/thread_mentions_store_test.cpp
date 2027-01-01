// The unread-mention marker (group-chat G015): per message, dropped with the message, the opened thread or the
// deleted one; comms' cases for every mentions store (messaging/testing/ThreadMentionsConformance.h) on SQLite.
#include "messaging/testing/ThreadMentionsConformance.h"
#include "storage/SqliteThreadMentionsStore.h"

#include "common/Utilities.h"
#include "storage/SqliteThreadStore.h"
#include "UnlockedThreadStore.h"

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <gtest/gtest.h>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

using ::pp::messaging::ThreadMentionsConformance;
using ::pp::messaging::ThreadMentionsKind;
using ::pp::messaging::ThreadMentionsKindName;
using Mention = IThreadMentionsStore::Mention;

/** A mention got and sent at `at`. */
Mention At(const std::string& thread_id, const std::string& message_id, const int64_t at) {
  return {.thread_id = thread_id, .message_id = message_id, .received_at = at, .sent_at = at};
}

/** A mentions store on an unlocked profile of its own, whose folder goes with it. */
class FolderMentionsStore : public SqliteThreadMentionsStore {
public:
  FolderMentionsStore(std::filesystem::path dir, std::unique_ptr<SqliteThreadStore> threads)
      : SqliteThreadMentionsStore(threads->ProfileDbPath()), dir_(std::move(dir)), threads_(std::move(threads)) {}
  ~FolderMentionsStore() override {
    threads_.reset();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

private:
  std::filesystem::path dir_;
  std::unique_ptr<SqliteThreadStore> threads_;
};

std::shared_ptr<IThreadMentionsStore> MakeMentionsStore() {
  const auto dir = std::filesystem::temp_directory_path() / ("pp_thread_mentions_" + util::GenerateUuid());
  auto threads = test::MakeUnlockedThreadStore(dir.string());
  if (!threads->ListThreads()) {
    return nullptr;
  }
  return std::make_shared<FolderMentionsStore>(dir, std::move(threads));
}

INSTANTIATE_TEST_SUITE_P(Sqlite, ThreadMentionsConformance,
                         ::testing::Values(ThreadMentionsKind{"Sqlite", MakeMentionsStore}), ThreadMentionsKindName);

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
  ASSERT_TRUE(mentions_->Add(At("hike", "m-later", 2000)));
  ASSERT_TRUE(mentions_->Add(At("hike", "m-first", 1000)));
  ASSERT_TRUE(mentions_->Add(At("hike", "m-first", 1000))) << "the same message twice: one row";
  ASSERT_TRUE(mentions_->Add(At("books", "m-x", 1500)));
  EXPECT_EQ(*mentions_->Threads(), (std::set<std::string>{"books", "hike"}));
  EXPECT_EQ(mentions_->Oldest("hike").value(), std::optional<std::string>("m-first"));
}

TEST_F(ThreadMentionsStoreTest, ADeletedMessageOrAnOpenedChatLeavesNoMarker) {
  ASSERT_TRUE(mentions_->Add(At("hike", "m-1", 1000)));
  ASSERT_TRUE(mentions_->Add(At("hike", "m-2", 2000)));
  ASSERT_TRUE(mentions_->DropMessage("hike", "m-1"));
  EXPECT_EQ(mentions_->Oldest("hike").value(), std::optional<std::string>("m-2"));
  ASSERT_TRUE(mentions_->DropThread("hike"));
  EXPECT_TRUE(mentions_->Threads()->empty());
}

} // namespace
} // namespace pp::dude::storage
