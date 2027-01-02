// A message's two times on SQLite (ThreadMessage::timestamp and received_at), and a message that fills a gap: comms'
// cases for every thread store (conversation/testing/ThreadTimesConformance.h), and two writers into one chat at once.
#include "conversation/testing/ThreadTimesConformance.h"
#include "storage/SqliteThreadStore.h"

#include "UnlockedThreadStore.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

using ::pp::conversation::ThreadTimesConformance;
using ::pp::conversation::ThreadTimesKind;
using ::pp::conversation::ThreadTimesKindName;

/** A store on a folder of its own, open as after unlock; the folder goes with it. */
class FolderStore : public SqliteThreadStore {
public:
  explicit FolderStore(std::filesystem::path dir) : SqliteThreadStore(dir.string()), dir_(std::move(dir)) {
    (void)SetDek(core::test::TestStoreDek());
  }
  ~FolderStore() override {
    Flush();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }
  FolderStore(const FolderStore&) = delete;
  FolderStore& operator=(const FolderStore&) = delete;

private:
  std::filesystem::path dir_;
};

std::shared_ptr<IThreadStore> MakeStore() {
  return std::make_shared<FolderStore>(std::filesystem::temp_directory_path() /
                                       ("pp_thread_times_" + util::GenerateUuid()));
}

INSTANTIATE_TEST_SUITE_P(Sqlite, ThreadTimesConformance, ::testing::Values(ThreadTimesKind{"Sqlite", MakeStore}),
                         ThreadTimesKindName);

ThreadMessage Peer(const std::string& chat, const std::string& id) {
  ThreadMessage message;
  message.id = id;
  message.thread_id = chat;
  message.sender_contact_id = "account:peer";
  message.text = id;
  message.timestamp = 800;
  message.received_at = 900;
  message.delivery = MessageDelivery::Relayed;
  return message;
}

/**
 * Two writers into one chat at once, many times: `fills` puts each of its messages before the first row
 * (InsertMessageBefore), else after the rest too. Every message is kept, each in a place of its own.
 */
void WriteAtOnce(const bool fills) {
  const auto store = MakeStore();
  const DirectChatTarget target{
      .peer_identity_kind = "account", .peer_identity_value = "account:peer", .channel = ThreadChannel::E2ePublic};
  const auto chat = store->FindOrCreateDirectThread(target, "account:peer", "account:peer");
  ASSERT_TRUE(chat);
  ASSERT_TRUE(store->AppendMessage(Peer(chat->id, "first")));
  constexpr int kEach = 150;
  std::atomic<int> failed{0};
  std::thread first([&] {
    for (int i = 0; i < kEach; ++i) {
      const ThreadMessage message = Peer(chat->id, "fill" + std::to_string(i));
      failed += (fills ? store->InsertMessageBefore(message, "first") : store->AppendMessage(message)) ? 0 : 1;
    }
  });
  std::thread second([&] {
    for (int i = 0; i < kEach; ++i) {
      failed += store->AppendMessage(Peer(chat->id, "send" + std::to_string(i))) ? 0 : 1;
    }
  });
  first.join();
  second.join();
  EXPECT_EQ(failed.load(), 0);
  const auto rows = store->GetMessages(chat->id);
  ASSERT_TRUE(rows);
  std::set<std::string> ids;
  std::set<int64_t> places;
  for (const ThreadMessage& row : *rows) {
    ids.insert(row.id);
    places.insert(row.display_order);
  }
  EXPECT_EQ(ids.size(), 1u + 2u * kEach) << "every message is kept";
  EXPECT_EQ(places.size(), rows->size()) << "each in a place of its own";
}

TEST(SqliteThreadTimesTest, AFillAndAnAppendAtOnceKeepEveryMessageInAPlaceOfItsOwn) {
  WriteAtOnce(true);
}

TEST(SqliteThreadTimesTest, TwoAppendsAtOnceKeepEveryMessageInAPlaceOfItsOwn) {
  WriteAtOnce(false);
}

// Appends into a chat while it is cleared, deleted and made again, many times: an append either writes into a chat that
// is there or is refused, and a chat's file is never written after it was closed (this row runs under ASan too).
TEST(SqliteThreadTimesTest, AppendsBesideAClearAndADeleteWriteOnlyIntoAChatThatIsThere) {
  const auto store = MakeStore();
  const auto make = [&](const int round) {
    const std::string peer = "account:peer" + std::to_string(round);
    const DirectChatTarget target{
        .peer_identity_kind = "account", .peer_identity_value = peer, .channel = ThreadChannel::E2ePublic};
    const auto chat = store->FindOrCreateDirectThread(target, peer, peer);
    EXPECT_TRUE(chat);
    return chat ? chat->id : std::string();
  };
  std::mutex mu;
  std::string current = make(0);
  std::atomic<bool> done{false};
  std::thread writer([&] {
    for (int i = 0; i < 200; ++i) {
      std::string chat;
      {
        std::lock_guard lock(mu);
        chat = current;
      }
      (void)store->AppendMessage(Peer(chat, "m" + std::to_string(i)));
      (void)store->InsertMessageBefore(Peer(chat, "f" + std::to_string(i)), "m0");
    }
    done = true;
  });
  for (int round = 1; !done.load(); ++round) {
    std::string chat;
    {
      std::lock_guard lock(mu);
      chat = current;
    }
    EXPECT_TRUE(store->ClearMessages(chat, ClearMessagesOptions{}));
    EXPECT_TRUE(store->DeleteThread(chat));
    const std::string next = make(round);
    std::lock_guard lock(mu);
    current = next;
  }
  writer.join();
  std::string last;
  {
    std::lock_guard lock(mu);
    last = current;
  }
  ASSERT_TRUE(store->AppendMessage(Peer(last, "after")));
  const auto rows = store->GetMessages(last);
  ASSERT_TRUE(rows);
  std::set<int64_t> places;
  for (const ThreadMessage& row : *rows) {
    places.insert(row.display_order);
  }
  EXPECT_EQ(places.size(), rows->size());
}

} // namespace
} // namespace pp::dude::storage
