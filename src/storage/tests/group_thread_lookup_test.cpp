// The SQLite thread store's FindGroupThread: where a group's messages are filed — the group's target
// (`group_targets`), as the receive pipeline's membership step finds it — not whichever thread with its group id the
// thread list shows first. Conversation's ResolveSessionThread files a group's live session there too
// (SessionThreadTest).
#include "storage/SqliteThreadStore.h"

#include "UnlockedThreadStore.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

class GroupThreadLookupTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() / ("pp_group_thread_lookup_" + util::GenerateUuid());
    std::filesystem::create_directories(dir_);
    store_ = test::MakeUnlockedThreadStore(dir_.string());
  }
  void TearDown() override {
    store_.reset();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  std::filesystem::path dir_;
  std::unique_ptr<SqliteThreadStore> store_;
};

// Two threads carry the group's id; its target names the older one, which the thread list shows second.
TEST_F(GroupThreadLookupTest, TheGroupsTargetWinsOverTheListOrder) {
  auto target = store_->FindOrCreateGroupThread("group:1", "Group", {});
  ASSERT_TRUE(target) << target.error().message;
  Thread other;
  other.id = "thread-group-1-other";
  other.kind = ThreadKind::Group;
  other.title = "Group";
  other.group_id = "group:1";
  other.updated_at = target->updated_at + 60'000; // newer: listed first
  ASSERT_TRUE(store_->UpsertThread(other));
  auto listed = store_->ListThreads();
  ASSERT_TRUE(listed && !listed->empty());
  ASSERT_EQ(listed->front().id, other.id) << "the list shows the other thread first";
  auto filed = store_->FindGroupThread("group:1");
  ASSERT_TRUE(filed && *filed);
  EXPECT_EQ((*filed)->id, target->id) << "the group's messages are filed in its target";
}

} // namespace
} // namespace pp::dude::storage
