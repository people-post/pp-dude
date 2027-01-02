// A private chat's floor on SQLite (chat_targets.history_floor_seq): comms' cases for every thread store
// (conversation/testing/ClearedFloorConformance.h), run also across a restart, and a session saved at another epoch.
#include "conversation/testing/ClearedFloorConformance.h"
#include "storage/SqlitePeerSessionStore.h"
#include "storage/SqliteThreadSchema.h"
#include "storage/SqliteThreadStore.h"

#include "UnlockedThreadStore.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

using conversation::ClearedFloorConformance;
using conversation::ClearedFloorKind;
using conversation::ClearedFloorKindName;

/** A profile's folder, removed once no store on it is left. */
struct Folder {
  std::filesystem::path path = std::filesystem::temp_directory_path() / ("pp_cleared_floor_" + util::GenerateUuid());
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
  std::shared_ptr<Folder> folder() const { return folder_; }

private:
  std::shared_ptr<Folder> folder_;
};

std::shared_ptr<IThreadStore> MakeStore() {
  return std::make_shared<FolderStore>(std::make_shared<Folder>());
}

/** The same folder opened again, after the store on it was closed. */
std::shared_ptr<IThreadStore> Reopen(std::shared_ptr<IThreadStore> store) {
  auto* open = dynamic_cast<FolderStore*>(store.get());
  if (open == nullptr) {
    return nullptr;
  }
  std::shared_ptr<Folder> folder = open->folder();
  open->Flush();
  store.reset();
  return std::make_shared<FolderStore>(std::move(folder));
}

INSTANTIATE_TEST_SUITE_P(Sqlite, ClearedFloorConformance,
                         ::testing::Values(ClearedFloorKind{"Sqlite", MakeStore, Reopen}), ClearedFloorKindName);

/**
 * A session saved for the chat's target (the key exchange's record): at its epoch the floor stays, whatever the key; at
 * another, none.
 */
TEST(SqliteClearedFloorTest, ASessionSavedAtAnotherEpochBeginsWithNone) {
  auto folder = std::make_shared<Folder>();
  FolderStore store(folder);
  const DirectChatTarget bob{
      .peer_identity_kind = "account", .peer_identity_value = "account:bob", .channel = ThreadChannel::E2e};
  const auto chat = store.FindOrCreateDirectThread(bob, "contact:account:bob", "Bob");
  ASSERT_TRUE(chat);
  PeerSyncState seen;
  seen.contiguous_peer_seq = seen.loaded_min_seq = seen.loaded_max_seq = 6;
  ASSERT_TRUE(store.SetPeerSyncState(chat->id, 1, seen));
  ASSERT_TRUE(store.ClearMessages(chat->id, ClearMessagesOptions{}));
  ASSERT_EQ(store.GetPeerSyncState(chat->id, 1).value().history_floor_seq, 6u);

  SqlitePeerSessionStore sessions(SqliteThreadProfileDbFile(folder->path.string()), "profile");
  ASSERT_TRUE(sessions.SetDek(core::test::TestStoreDek()));
  PeerSessionRecord record;
  record.key = PeerSessionKey{.peer_identity_kind = "account",
                              .peer_identity_value = "account:bob",
                              .channel = CryptoChannel::E2e,
                              .peer_device = ""};
  record.session_epoch = 1;
  record.master_psk_b64 = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=";
  ASSERT_TRUE(sessions.Save(record));
  EXPECT_EQ(store.GetPeerSyncState(chat->id, 1).value().history_floor_seq, 6u) << "saved at the same epoch";
  record.master_psk_b64 = "ICEiIyQlJicoKSorLC0uLzAxMjM0NTY3ODk6Ozw9Pj8=";
  ASSERT_TRUE(sessions.Save(record));
  EXPECT_EQ(store.GetPeerSyncState(chat->id, 1).value().history_floor_seq, 6u) << "another key at the same epoch";

  record.session_epoch = 2;
  ASSERT_TRUE(sessions.Save(record));
  ASSERT_EQ(store.GetChatTargetSessionEpoch(chat->id).value(), 2u);
  const auto state = store.GetPeerSyncState(chat->id, 2);
  ASSERT_TRUE(state) << "a private chat's state is answered at its target's epoch";
  EXPECT_EQ(state->history_floor_seq, 0u);
}

/** An epoch past 2^31 is stored as every other row stores one: a delete keeps its floor, and the chat opened again has it. */
TEST(SqliteClearedFloorTest, AFloorAtAnEpochPastTwoToTheThirtyOneStaysThroughADelete) {
  auto folder = std::make_shared<Folder>();
  FolderStore store(folder);
  const DirectChatTarget bob{
      .peer_identity_kind = "account", .peer_identity_value = "account:bob", .channel = ThreadChannel::E2e};
  const auto chat = store.FindOrCreateDirectThread(bob, "contact:account:bob", "Bob");
  ASSERT_TRUE(chat);
  constexpr uint32_t kEpoch = 3'000'000'000u;
  SqlitePeerSessionStore sessions(SqliteThreadProfileDbFile(folder->path.string()), "profile");
  ASSERT_TRUE(sessions.SetDek(core::test::TestStoreDek()));
  PeerSessionRecord record;
  record.key = PeerSessionKey{.peer_identity_kind = "account",
                              .peer_identity_value = "account:bob",
                              .channel = CryptoChannel::E2e,
                              .peer_device = ""};
  record.session_epoch = kEpoch;
  record.master_psk_b64 = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=";
  ASSERT_TRUE(sessions.Save(record));
  ASSERT_EQ(store.GetChatTargetSessionEpoch(chat->id).value(), kEpoch);
  PeerSyncState seen;
  seen.contiguous_peer_seq = seen.loaded_min_seq = seen.loaded_max_seq = 6;
  ASSERT_TRUE(store.SetPeerSyncState(chat->id, kEpoch, seen));
  ASSERT_TRUE(store.DeleteThread(chat->id));
  const auto again = store.FindOrCreateDirectThread(bob, "contact:account:bob", "Bob");
  ASSERT_TRUE(again);
  EXPECT_EQ(store.GetPeerSyncState(again->id, kEpoch).value().history_floor_seq, 6u);
}

} // namespace
} // namespace pp::dude::storage
