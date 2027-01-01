// The owed copies' store (comms' IOwedCopyStore) on SQLite: comms' cases for every such store
// (conversation/testing/OwedCopyConformance.h), and its rows surviving a restart.
#include "conversation/testing/OwedCopyConformance.h"
#include "storage/SqliteOwedCopyStore.h"

#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

/** A store on a profile.db of its own, whose folder goes with it. */
class OwnFolderStore : public SqliteOwedCopyStore {
public:
  explicit OwnFolderStore(const std::filesystem::path& dir)
      : SqliteOwedCopyStore((dir / "profile.db").string()), dir_(dir) {}
  ~OwnFolderStore() override {
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

private:
  std::filesystem::path dir_;
};

std::shared_ptr<IOwedCopyStore> MakeStore() {
  const auto dir = std::filesystem::temp_directory_path() / ("pp_owed_copies_" + util::GenerateUuid());
  std::filesystem::create_directories(dir);
  return std::make_shared<OwnFolderStore>(dir);
}

INSTANTIATE_TEST_SUITE_P(Sqlite, OwedCopyConformance, ::testing::Values(OwedCopyKind{"Sqlite", MakeStore}),
                         OwedCopyKindName);

TEST(SqliteOwedCopyStoreTest, RowsSurviveARestart) {
  const auto dir = std::filesystem::temp_directory_path() / ("pp_owed_copies_restart_" + util::GenerateUuid());
  std::filesystem::create_directories(dir);
  const std::string db = (dir / "profile.db").string();
  {
    SqliteOwedCopyStore store(db);
    ASSERT_TRUE(store.Put(
        {.account_id = "account:bo", .device = "phone", .group_id = "group:g", .message_id = "m2", .sent_at = 200}));
    ASSERT_TRUE(store.Put({.account_id = "account:bo", .device = "laptop", .message_id = "m1", .sent_at = 100}));
  }
  SqliteOwedCopyStore reopened(db);
  const auto kept = reopened.ListFor("account:bo").value();
  ASSERT_EQ(kept.size(), 2u);
  EXPECT_EQ(kept[0].device, "laptop");
  EXPECT_EQ(kept[0].group_id, "");
  EXPECT_EQ(kept[1].group_id, "group:g");
  EXPECT_EQ(kept[1].sent_at, 200);
  EXPECT_EQ(reopened.ListAccounts().value(), std::vector<std::string>{"account:bo"});
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

} // namespace
} // namespace pp::dude::storage
