// How far a chat holds the peer's numbers one after another on SQLite (IThreadSync::LastHeldInTurn): comms' cases for
// every thread store (conversation/testing/HeldInTurnConformance.h), and the answer taken from the numbers alone.
#include "conversation/testing/HeldInTurnConformance.h"
#include "storage/SqliteThreadStore.h"

#include "UnlockedThreadStore.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>
#include <sqlite3.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

using conversation::HeldInTurnConformance;
using conversation::HeldInTurnKind;
using conversation::HeldInTurnKindName;

/** A profile's folder, removed once no store on it is left. */
struct Folder {
  std::filesystem::path path = std::filesystem::temp_directory_path() / ("pp_held_in_turn_" + util::GenerateUuid());
  Folder() { std::filesystem::create_directories(path); }
  ~Folder() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
};

/** A store on a folder of its own, open as after unlock. */
class FolderStore : public SqliteThreadStore {
public:
  explicit FolderStore(std::shared_ptr<Folder> folder)
      : SqliteThreadStore(folder->path.string()), folder_(std::move(folder)) {
    (void)SetDek(core::test::TestStoreDek());
  }
  const std::filesystem::path& path() const { return folder_->path; }

private:
  std::shared_ptr<Folder> folder_;
};

INSTANTIATE_TEST_SUITE_P(Sqlite, HeldInTurnConformance,
                         ::testing::Values(HeldInTurnKind{
                             "Sqlite", [] { return std::make_shared<FolderStore>(std::make_shared<Folder>()); }}),
                         HeldInTurnKindName);

/** A message whose sealed body does not open still holds its number: the answer reads no message. */
TEST(SqliteHeldInTurnTest, AMessageWhoseBodyDoesNotOpenStillHoldsItsPlace) {
  FolderStore store(std::make_shared<Folder>());
  const DirectChatTarget peer{
      .peer_identity_kind = "account", .peer_identity_value = "account:peer", .channel = ThreadChannel::E2e};
  const auto chat = store.FindOrCreateDirectThread(peer, "contact:account:peer", "A chat");
  ASSERT_TRUE(chat);
  for (uint64_t seq = 1; seq <= 3; ++seq) {
    ThreadMessage row;
    row.id = "m" + std::to_string(seq);
    row.thread_id = chat->id;
    row.text = "text";
    row.sender_contact_id = "contact:account:peer";
    row.timestamp = 1'760'000'000'000 + static_cast<int64_t>(seq);
    row.relay_visible = true;
    row.delivery = MessageDelivery::Local;
    row.session_epoch = 1;
    row.sender_seq = seq;
    ASSERT_TRUE(store.AppendMessage(row));
  }
  store.Flush();

  sqlite3* db = nullptr;
  ASSERT_EQ(sqlite3_open_v2((store.path() / "threads" / chat->id / "thread.db").string().c_str(), &db,
                            SQLITE_OPEN_READWRITE, nullptr),
            SQLITE_OK);
  ASSERT_EQ(
      sqlite3_exec(db, "UPDATE messages SET content_enc = x'0102030405' WHERE id = 'm2';", nullptr, nullptr, nullptr),
      SQLITE_OK);
  sqlite3_close(db);

  SeqRangeQuery query;
  query.session_epoch = 1;
  query.seq_owner_contact_id = "contact:account:peer";
  query.min_sender_seq = 1;
  query.limit = 10;
  ASSERT_FALSE(store.GetMessagesBySeqRange(chat->id, query)) << "the rows themselves do not all open";
  const auto through = store.LastHeldInTurn(chat->id, query);
  ASSERT_TRUE(through) << through.error().message;
  EXPECT_EQ(*through, 3u);
}

} // namespace
} // namespace pp::dude::storage
