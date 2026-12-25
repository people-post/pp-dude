// The missed group copies' store (comms' IGroupMissedStore, whose in-memory GroupMissedMemory these cases follow) on
// SQLite, and its rows surviving a restart.
#include "storage/SqliteGroupMissedStore.h"

#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

GroupMissedCopy Row(const int n, const std::string& group = "g", const std::string& member = "bo") {
  return GroupMissedCopy{
      .group_id = group, .member_identity = member, .message_id = "m" + std::to_string(100 + n), .sent_at = 1000 + n};
}

class SqliteGroupMissedStoreCasesTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() / ("pp_group_missed_contract_" + util::GenerateUuid());
    std::filesystem::create_directories(dir_);
    store_ = std::make_unique<SqliteGroupMissedStore>(Db());
  }
  void TearDown() override {
    store_.reset();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }
  std::string Db() const { return (dir_ / "profile.db").string(); }

  std::filesystem::path dir_;
  std::unique_ptr<IGroupMissedStore> store_;
};

TEST_F(SqliteGroupMissedStoreCasesTest, KeepsTheNewestOfEachMemberAndGroupOldestFirst) {
  for (int n = 0; n < 60; ++n) {
    ASSERT_TRUE(store_->Put(Row(n)));
  }
  ASSERT_TRUE(store_->Put(Row(0, "h")));
  ASSERT_TRUE(store_->Put(Row(0, "g", "cy")));
  const auto kept = store_->ListFor("bo").value();
  ASSERT_EQ(kept.size(), kMaxMissedCopies + 1) << "the newest 50 of g, and h's one";
  EXPECT_EQ(kept[0].group_id, "h");
  EXPECT_EQ(kept[1].message_id, "m110");
  EXPECT_EQ(kept.back().message_id, "m159");
  EXPECT_EQ(store_->ListMembers().value(), (std::vector<std::string>{"bo", "cy"}));
}

TEST_F(SqliteGroupMissedStoreCasesTest, ARowIsKeptOnceAsItWasFirstAndForgottenWhateverItsTime) {
  for (int n = 0; n < 30; ++n) {
    ASSERT_TRUE(store_->Put(Row(n)));
  }
  GroupMissedCopy again = Row(20);
  again.sent_at = 5;
  ASSERT_TRUE(store_->Put(again));
  const auto kept = store_->ListFor("bo").value();
  ASSERT_EQ(kept.size(), 30u);
  EXPECT_EQ(kept[20].sent_at, 1020) << "as it was first kept";
  ASSERT_TRUE(store_->Forget(again));
  EXPECT_EQ(store_->ListFor("bo")->size(), 29u);
}

TEST_F(SqliteGroupMissedStoreCasesTest, TheSameTimeIsOrderedByMessageId) {
  ASSERT_TRUE(store_->Put({.group_id = "g", .member_identity = "bo", .message_id = "mb", .sent_at = 7}));
  ASSERT_TRUE(store_->Put({.group_id = "g", .member_identity = "bo", .message_id = "ma", .sent_at = 7}));
  const auto kept = store_->ListFor("bo").value();
  ASSERT_EQ(kept.size(), 2u);
  EXPECT_EQ(kept[0].message_id, "ma");
}

TEST_F(SqliteGroupMissedStoreCasesTest, ForgetsByMemberGroupAndAge) {
  for (int n = 0; n < 40; ++n) {
    ASSERT_TRUE(store_->Put(Row(n)));
  }
  ASSERT_TRUE(store_->Put(Row(1, "h")));
  ASSERT_TRUE(store_->Put(Row(2, "h", "cy")));
  ASSERT_TRUE(store_->ForgetBefore(1030));
  EXPECT_EQ(store_->ListFor("bo")->size(), 10u) << "h's row went too: older";
  ASSERT_TRUE(store_->Put(Row(50, "h")));
  ASSERT_TRUE(store_->Put(Row(51, "h", "cy")));
  ASSERT_TRUE(store_->ForgetMember("g", "bo"));
  EXPECT_EQ(store_->ListFor("bo")->size(), 1u);
  ASSERT_TRUE(store_->ForgetGroup("h"));
  EXPECT_TRUE(store_->ListFor("bo")->empty());
  EXPECT_TRUE(store_->ListFor("cy")->empty());
  EXPECT_TRUE(store_->ListMembers()->empty());
}

TEST_F(SqliteGroupMissedStoreCasesTest, WhatNamesNothingIsRefused) {
  ASSERT_TRUE(store_->Put(Row(0)));
  EXPECT_FALSE(store_->Put({.group_id = "g", .member_identity = "", .message_id = "m", .sent_at = 1}));
  EXPECT_FALSE(store_->Put({.group_id = "g", .member_identity = "bo", .message_id = "", .sent_at = 1}));
  EXPECT_FALSE(store_->ForgetMember("g", ""));
  EXPECT_FALSE(store_->ForgetMember("", "bo"));
  EXPECT_FALSE(store_->ForgetGroup(""));
  EXPECT_EQ(store_->ListFor("bo")->size(), 1u) << "nothing went";
}

TEST(SqliteGroupMissedStoreTest, RowsSurviveARestart) {
  const auto dir = std::filesystem::temp_directory_path() / ("pp_group_missed_restart_" + util::GenerateUuid());
  std::filesystem::create_directories(dir);
  const std::string db = (dir / "profile.db").string();
  {
    SqliteGroupMissedStore store(db);
    ASSERT_TRUE(store.Put(Row(2)));
    ASSERT_TRUE(store.Put(Row(1)));
  }
  SqliteGroupMissedStore reopened(db);
  const auto kept = reopened.ListFor("bo").value();
  ASSERT_EQ(kept.size(), 2u);
  EXPECT_EQ(kept[0].message_id, "m101");
  EXPECT_EQ(kept[0].sent_at, 1001);
  EXPECT_EQ(reopened.ListMembers().value(), std::vector<std::string>{"bo"});
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

} // namespace
} // namespace pp::dude::storage
