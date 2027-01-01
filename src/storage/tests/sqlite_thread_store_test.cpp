#include "delivery/ChatPayloadCodec.h"
#include "storage/ConversationSummaryCodec.h"
#include "messaging/EditMessage.h"
#include "storage/SqliteThreadSchema.h"
#include "storage/SqliteThreadStore.h"
#include "platform/testing/RefusedFile.h"
#include "common/Utilities.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <sqlite3.h>
#include <string>
#include <vector>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

ByteVector TestDek() {
  ByteVector dek(32);
  for (size_t i = 0; i < dek.size(); ++i) {
    dek[i] = static_cast<uint8_t>(0xa0 + i);
  }
  return dek;
}

void AssertStoreUnlocked(SqliteThreadStore& store) {
  ASSERT_TRUE(store.SetDek(TestDek()));
}

TEST(SqliteThreadStoreTest, AiThreadSurvivesRestartAndClearHistory) {
  const std::filesystem::path data_dir = std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_test";
  std::filesystem::remove_all(data_dir);

  Thread thread;
  thread.id = "thread-ai-1";
  thread.kind = ThreadKind::Ai;
  thread.title = "AI";
  thread.updated_at = 1;

  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    ASSERT_TRUE(store.UpsertThread(thread));
    ThreadMessage message;
    message.id = "msg-1";
    message.thread_id = thread.id;
    message.sender_contact_id = kLocalSelfContactId;
    message.text = "hello sqlite";
    message.timestamp = 42;
    auto appended = store.AppendMessage(message);
    ASSERT_TRUE(appended);
    EXPECT_GT(appended->display_order, 0);
    store.Flush();
  }

  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  auto page = store.GetMessagesPage(thread.id, std::nullopt, 100);
  ASSERT_TRUE(page);
  ASSERT_EQ(page->size(), 1u);
  EXPECT_EQ(page->front().text, "hello sqlite");

  ASSERT_TRUE(store.ClearMessages(thread.id, ClearMessagesOptions{}));
  page = store.GetMessagesPage(thread.id, std::nullopt, 100);
  ASSERT_TRUE(page);
  EXPECT_TRUE(page->empty());

  auto threads = store.ListThreads();
  ASSERT_TRUE(threads);
  ASSERT_EQ(threads->size(), 1u);
  EXPECT_TRUE(threads->front().preview.empty());
  EXPECT_EQ(threads->front().unread_count, 0);
}

// A chat's place in the list is never ahead of this device's clock, whatever time a message says it was written at,
// and a message dated earlier than the chat's place does not move the chat down (OT003, until the time of receipt).
TEST(SqliteThreadStoreTest, AChatsPlaceIsNeverAheadOfNowNorMovedDownByAnOlderMessage) {
  const std::filesystem::path data_dir = std::filesystem::temp_directory_path() / "pp_browser_sqlite_chat_place_test";
  std::filesystem::remove_all(data_dir);
  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  Thread thread;
  thread.id = "thread-place";
  thread.kind = ThreadKind::Direct;
  thread.title = "Bob";
  thread.updated_at = 1;
  ASSERT_TRUE(store.UpsertThread(thread));
  const auto place = [&store, &thread] { return store.GetThread(thread.id).value().value().updated_at; };
  const auto receive = [&store, &thread](const std::string& id, const int64_t written_at) {
    ThreadMessage message;
    message.id = id;
    message.thread_id = thread.id;
    message.sender_contact_id = "account:bob";
    message.text = id;
    message.timestamp = written_at;
    message.delivery = MessageDelivery::Relayed;
    ASSERT_TRUE(store.AppendMessage(message));
  };
  constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;

  const int64_t before = util::NowUnixMs();
  receive("ahead", before + 30 * kDayMs);
  const int64_t after = util::NowUnixMs();
  EXPECT_GE(place(), before);
  EXPECT_LE(place(), after) << "a time to come is held to now";

  const int64_t held = place();
  receive("older", before - kDayMs);
  EXPECT_EQ(place(), held) << "an older-dated message leaves the chat where it is";

  EXPECT_EQ(store.GetThread(thread.id).value()->preview, "older") << "the preview is the message that came last";
}

// A place kept from before (a message that said a time to come) is held to now when the store opens.
// Once per file (profile_steps_done, OT003): the places kept from before are held to now in the order they have, so a
// clock behind at that start (every place but one ahead of it) keeps the list's order. From then on an open writes no
// place, so a later start with a clock wrong either way leaves every place, and the date it shows, as it is. The step
// is no version step: the file keeps the schema version it had.
TEST(SqliteThreadStoreTest, KeptPlacesAheadOfNowAreHeldToNowOnceInTheirOrder) {
  const std::filesystem::path data_dir = std::filesystem::temp_directory_path() / "pp_browser_sqlite_kept_place_test";
  std::filesystem::remove_all(data_dir);
  constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
  const std::vector<std::string> order = {"thread-a", "thread-b", "thread-c", "thread-d", "thread-e"};
  const std::filesystem::path profile_db = data_dir / "threads" / "profile.db";
  const auto on_file = [&profile_db](const std::string& sql) {
    sqlite3* db = nullptr;
    ASSERT_EQ(sqlite3_open(profile_db.string().c_str(), &db), SQLITE_OK);
    EXPECT_EQ(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr), SQLITE_OK) << sql;
    sqlite3_close(db);
  };
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    const int64_t now = util::NowUnixMs();
    // All but the last ahead of now, as with a clock behind: two a year ahead at one time, the others apart.
    const std::vector<int64_t> places = {now + 365 * kDayMs, now + 365 * kDayMs, now + kDayMs, now + 60'000, 1000};
    for (size_t i = 0; i < order.size(); ++i) {
      Thread thread;
      thread.id = order[i];
      thread.kind = ThreadKind::Direct;
      thread.title = order[i];
      thread.updated_at = places[i];
      ASSERT_TRUE(store.UpsertThread(thread));
    }
    store.Flush();
  }
  on_file("DROP TABLE profile_steps_done;"); // a file from before the rule
  const auto places_of = [&order](SqliteThreadStore& store) {
    std::vector<int64_t> places;
    for (const std::string& id : order) {
      places.push_back(store.GetThread(id).value()->updated_at);
    }
    return places;
  };
  std::vector<int64_t> first;
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    const int64_t after_open = util::NowUnixMs();
    first = places_of(store);
    EXPECT_LE(first[0], after_open) << "none ahead of now";
    for (size_t i = 1; i < first.size(); ++i) {
      EXPECT_GT(first[i - 1], first[i]) << order[i - 1] << " stays above " << order[i];
    }
    EXPECT_EQ(first.back(), 1000) << "a place not ahead of now is kept as it is";
    store.Flush();
  }
  // A place ahead of now at a later open (our clock ran ahead, then back): left as it is, as every other.
  const int64_t ahead = util::NowUnixMs() + kDayMs;
  on_file("UPDATE threads SET updated_at = " + std::to_string(ahead) + " WHERE id = 'thread-e';");
  first.back() = ahead;
  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  EXPECT_EQ(places_of(store), first) << "an open at this version writes no place";
}

// The AI chat screen looks one message up by id (a chat button's entry, the answer it stores): GetMessage finds it
// in its own thread, the oldest one too, without loading the thread's pages.
TEST(SqliteThreadStoreTest, GetMessageFindsOneMessageByIdInItsThreadOnly) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_get_message_test";
  std::filesystem::remove_all(data_dir);
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    for (const char* id : {"thread-a", "thread-b"}) {
      Thread thread;
      thread.id = id;
      thread.kind = ThreadKind::Ai;
      thread.updated_at = 1;
      ASSERT_TRUE(store.UpsertThread(thread));
    }
    const auto append = [&store](const std::string& thread_id, const std::string& id, const std::string& text) {
      ThreadMessage message;
      message.id = id;
      message.thread_id = thread_id;
      message.sender_contact_id = kAiAssistantContactId;
      message.text = text;
      message.timestamp = 42;
      ASSERT_TRUE(store.AppendMessage(message));
    };
    append("thread-a", "a1", "oldest answer");
    append("thread-a", "a2", "second");
    append("thread-a", "a3", "newest");
    append("thread-b", "b1", "elsewhere");

    auto found = store.GetMessage("thread-a", "a1");
    ASSERT_TRUE(found);
    ASSERT_TRUE(found->has_value());
    EXPECT_EQ((*found)->text, "oldest answer");
    EXPECT_EQ((*found)->thread_id, "thread-a");

    auto other = store.GetMessage("thread-a", "b1");
    ASSERT_TRUE(other);
    EXPECT_FALSE(other->has_value()) << "a message of another thread";
    auto unknown = store.GetMessage("thread-a", "no-such-id");
    ASSERT_TRUE(unknown);
    EXPECT_FALSE(unknown->has_value());
  }
  std::filesystem::remove_all(data_dir);
}

// A reaction tap decides from the message's own annotations (ChatPresenter::MyReactionOn): found by its target however
// many messages came after it, without the other rows.
TEST(SqliteThreadStoreTest, AnOldMessagesAnnotationsAreFoundPastTheNewestRows) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_old_annotations_test";
  std::filesystem::remove_all(data_dir);
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    Thread thread;
    thread.id = "thread-people";
    thread.kind = ThreadKind::Direct;
    thread.updated_at = 1;
    ASSERT_TRUE(store.UpsertThread(thread));
    const auto append = [&store, &thread](ThreadMessage message) {
      message.thread_id = thread.id;
      ASSERT_TRUE(store.AppendMessage(message));
    };
    ThreadMessage old;
    old.id = "old";
    old.sender_contact_id = "account:bob";
    old.text = "the first words";
    old.timestamp = 10;
    append(old);
    ThreadMessage reaction;
    reaction.id = "reaction-1";
    reaction.sender_contact_id = kLocalSelfContactId;
    reaction.content_type = ChatContentType::Annotation;
    reaction.target_message_id = "old";
    reaction.text = "\xF0\x9F\x91\x8D";
    reaction.timestamp = 11;
    append(reaction);
    for (int i = 0; i < 600; ++i) {
      ThreadMessage later;
      later.id = "later-" + std::to_string(i);
      later.sender_contact_id = "account:bob";
      later.text = "later " + std::to_string(i);
      later.timestamp = 100 + i;
      append(later);
    }
    auto newest = store.GetMessagesPage(thread.id, std::nullopt, 500);
    ASSERT_TRUE(newest);
    EXPECT_TRUE(std::none_of(newest->begin(), newest->end(), [](const ThreadMessage& message) {
      return message.id == "reaction-1";
    })) << "the reaction is older than the newest 500 rows";
    auto annotations = store.GetAnnotationsForTarget(thread.id, "old");
    ASSERT_TRUE(annotations);
    ASSERT_EQ(annotations->size(), 1u);
    EXPECT_EQ(annotations->front().id, "reaction-1");
    EXPECT_EQ(annotations->front().text, "\xF0\x9F\x91\x8D");
    auto none = store.GetAnnotationsForTarget(thread.id, "later-3");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->empty());
  }
  std::filesystem::remove_all(data_dir);
}

// At a start, ReconcileOutbox reads each outbox record's message by its id and each people chat's pending messages by
// their delivery state: a record whose message went out or is gone goes; a pending message with no record gets one;
// one the relay never sees, or in an AI chat, gets none.
TEST(SqliteThreadStoreTest, TheStartsOutboxReconcileReadsByIdAndByState) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_reconcile_test";
  std::filesystem::remove_all(data_dir);
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    for (const auto& [id, kind] : {std::pair{"t", ThreadKind::Direct}, std::pair{"ai", ThreadKind::Ai}}) {
      Thread thread;
      thread.id = id;
      thread.kind = kind;
      thread.updated_at = 1;
      ASSERT_TRUE(store.UpsertThread(thread));
    }
    int64_t at = 10;
    const auto add = [&store, &at](const std::string& thread_id, const std::string& id, const bool relay_visible) {
      ThreadMessage message;
      message.id = id;
      message.thread_id = thread_id;
      message.sender_contact_id = kLocalSelfContactId;
      message.text = "words of " + id;
      message.timestamp = ++at;
      message.delivery = MessageDelivery::Pending;
      message.relay_visible = relay_visible;
      ASSERT_TRUE(store.AppendMessage(message));
    };
    add("t", "settled", true);
    add("t", "kept", true);
    add("t", "waiting", true);
    add("t", "local", false);
    add("ai", "question", true);
    ASSERT_TRUE(store.UpdateMessageDelivery("t", "settled", MessageDelivery::Relayed, MessageTransport::Relay, false));
    // What an interrupted run can leave: records for a message that went out and for one that is gone, and pending
    // messages without their records (one in a people chat, one in the AI chat).
    sqlite3* db = nullptr;
    ASSERT_EQ(sqlite3_open(store.ProfileDbPath().c_str(), &db), SQLITE_OK);
    ASSERT_EQ(sqlite3_exec(db,
                           "INSERT OR REPLACE INTO outbox (message_id, thread_id, delivery, updated_at) VALUES "
                           "('settled', 't', 'pending', 1), ('missing', 't', 'pending', 2);"
                           "DELETE FROM outbox WHERE message_id IN ('waiting', 'question');",
                           nullptr, nullptr, nullptr),
              SQLITE_OK);
    sqlite3_close(db);

    ASSERT_TRUE(store.ReconcileOutbox());
    auto outbox = store.ListPendingOutbox();
    ASSERT_TRUE(outbox);
    std::set<std::string> ids;
    for (const auto& [message_id, thread_id] : *outbox) {
      ids.insert(message_id);
      EXPECT_EQ(thread_id, "t") << message_id;
    }
    EXPECT_EQ(ids, (std::set<std::string>{"kept", "waiting"}));
  }
  std::filesystem::remove_all(data_dir);
}

// "Delete for me": the content goes, the id stays (so a resend still dedupes), AI context and history
// serving no longer see the row.
TEST(SqliteThreadStoreTest, DeleteMessageContentKeepsAnIdOnlyTombstone) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_delete_test";
  std::filesystem::remove_all(data_dir);
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    Thread thread;
    thread.id = "thread-ai-del";
    thread.kind = ThreadKind::Ai;
    thread.title = "AI";
    ASSERT_TRUE(store.UpsertThread(thread));
    for (int i = 1; i <= 2; ++i) {
      ThreadMessage message;
      message.id = "msg-" + std::to_string(i);
      message.thread_id = thread.id;
      message.sender_contact_id = kLocalSelfContactId;
      message.text = "secret " + std::to_string(i);
      message.timestamp = i;
      ASSERT_TRUE(store.AppendMessage(message));
    }

    auto deleted = store.DeleteMessageContent(thread.id, "msg-1");
    ASSERT_TRUE(deleted);
    EXPECT_TRUE(*deleted);
    auto again = store.DeleteMessageContent(thread.id, "msg-1"); // idempotent
    ASSERT_TRUE(again);
    EXPECT_TRUE(*again);
    auto unknown = store.DeleteMessageContent(thread.id, "msg-9");
    ASSERT_TRUE(unknown);
    EXPECT_FALSE(*unknown);

    auto has = store.HasMessageId(thread.id, "msg-1");
    ASSERT_TRUE(has);
    EXPECT_TRUE(*has);
    auto page = store.GetMessagesPage(thread.id, std::nullopt, 100);
    ASSERT_TRUE(page);
    ASSERT_EQ(page->size(), 2u);
    EXPECT_EQ(page->front().id, "msg-1");
    EXPECT_EQ(page->front().content_type, ChatContentType::Deleted);
    EXPECT_TRUE(page->front().text.empty());
    EXPECT_TRUE(page->front().payload_json.empty());
    EXPECT_EQ(page->back().text, "secret 2");
    auto eligible = store.CountContextEligibleMessagesAfter(thread.id, 0);
    ASSERT_TRUE(eligible);
    EXPECT_EQ(*eligible, 1);
    auto exported = store.ExportMessagesUpTo(thread.id, std::nullopt);
    ASSERT_TRUE(exported);
    ASSERT_EQ(exported->size(), 1u);
    EXPECT_EQ(exported->front().id, "msg-2");
    auto bounded = store.ExportMessagesUpTo(thread.id, std::string("msg-1")); // the bound is the deleted one
    ASSERT_TRUE(bounded);
    EXPECT_TRUE(bounded->empty());
    store.Flush();
  }
  std::filesystem::remove_all(data_dir);
}

// An edit rewrites the row in place (DEV/PLAN-message-edit.md): after a restart the row reads the new text and its edit
// mark, in the same place; nothing new in the table layout (the mark is in the encrypted payload_json).
TEST(SqliteThreadStoreTest, AnEditedMessageReadsBackAfterARestart) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_edit_test";
  std::filesystem::remove_all(data_dir);
  Thread thread;
  thread.id = "thread-direct-edit";
  thread.kind = ThreadKind::Direct;
  thread.title = "Bob";
  ThreadMessage original;
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    ASSERT_TRUE(store.UpsertThread(thread));
    ThreadMessage message;
    message.id = "msg-1";
    message.thread_id = thread.id;
    message.sender_contact_id = "account:bob";
    message.text = "see you at eight";
    message.timestamp = 1000;
    message.sender_seq = 3;
    message.session_epoch = 1;
    message.delivery = MessageDelivery::Relayed;
    original = *store.AppendMessage(message);
    ThreadMessage later = message;
    later.id = "msg-2";
    later.text = "bring snacks";
    later.timestamp = 2000;
    later.sender_seq = 4;
    ASSERT_TRUE(store.AppendMessage(later));
    ThreadMessage edit;
    edit.id = "edit-1";
    edit.thread_id = thread.id;
    edit.sender_contact_id = "account:bob";
    edit.content_type = ChatContentType::Annotation;
    edit.target_message_id = "msg-1";
    edit.text = "see you at nine";
    edit.payload_json = BuildEditPayloadJson("msg-1", "see you at nine");
    edit.timestamp = 1500;
    const Thread before_edit = store.GetThread(thread.id).value().value();
    ASSERT_TRUE(store.AppendMessage(edit));
    const Thread after_edit = store.GetThread(thread.id).value().value();
    EXPECT_EQ(after_edit.updated_at, before_edit.updated_at) << "an edit row does not move the chat";
    EXPECT_EQ(after_edit.preview, "bring snacks") << "nor become its preview";
    auto updated = store.UpdateMessage(WithEdit(*store.GetMessage(thread.id, "msg-1").value(), edit));
    ASSERT_TRUE(updated);
    ASSERT_TRUE(*updated);
    store.Flush();
  }
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    auto found = store.GetMessage(thread.id, "msg-1");
    ASSERT_TRUE(found);
    ASSERT_TRUE(found->has_value());
    const ThreadMessage& row = **found;
    EXPECT_EQ(row.text, "see you at nine");
    EXPECT_EQ(row.content_type, ChatContentType::Text);
    ASSERT_TRUE(EditMarkOf(row).has_value());
    EXPECT_EQ(EditMarkOf(row)->edited_at, 1500);
    EXPECT_EQ(EditMarkOf(row)->edited_by, "edit-1");
    EXPECT_EQ(row.display_order, original.display_order);
    EXPECT_EQ(row.timestamp, 1000);
    EXPECT_EQ(row.sender_seq, std::optional<uint64_t>(3));
    auto page = store.GetMessagesPage(thread.id, std::nullopt, 100);
    ASSERT_TRUE(page);
    ASSERT_FALSE(page->empty());
    EXPECT_EQ(page->front().id, "msg-1") << "it keeps its place";
    store.Flush();
  }
  std::filesystem::remove_all(data_dir);
}

/** Blanks the edit row right after the next read of it (`blank_next_`): a void between a read and a write. */
class BlankAfterReadStore final : public SqliteThreadStore {
public:
  using SqliteThreadStore::SqliteThreadStore;
  Roe<std::optional<ThreadMessage>> GetMessage(const std::string& thread_id,
                                               const std::string& message_id) const override {
    auto found = SqliteThreadStore::GetMessage(thread_id, message_id);
    if (blank_next_ && found && found->has_value()) {
      blank_next_ = false;
      ThreadMessage blanked = BlankedEdit(**found);
      blanked.thread_id = thread_id;
      (void)const_cast<BlankAfterReadStore*>(this)->UpdateMessage(blanked);
    }
    return found;
  }
  mutable bool blank_next_ = false;
};

TEST(SqliteThreadStoreTest, ADeliveryMarkNeverWritesBackWordsBlankedWhileItRan) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_delivery_race_test";
  std::filesystem::remove_all(data_dir);
  {
    BlankAfterReadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    Thread thread;
    thread.id = "thread-direct-race";
    thread.kind = ThreadKind::Direct;
    thread.title = "Bob";
    ASSERT_TRUE(store.UpsertThread(thread));
    ThreadMessage edit;
    edit.id = "edit-1";
    edit.thread_id = thread.id;
    edit.sender_contact_id = kLocalSelfContactId;
    edit.content_type = ChatContentType::Annotation;
    edit.target_message_id = "msg-1";
    edit.text = "words since deleted";
    edit.payload_json = BuildEditPayloadJson("msg-1", "words since deleted");
    edit.timestamp = 1500;
    edit.relay_visible = true;
    ASSERT_TRUE(store.AppendMessage(edit));
    store.blank_next_ = true;
    ASSERT_TRUE(store.UpdateMessageDelivery(thread.id, "edit-1", MessageDelivery::Relayed, MessageTransport::Relay,
                                            /*unless_delivered=*/false));
    if (store.blank_next_) { // the mark read nothing: the void lands just after it instead
      store.blank_next_ = false;
      ThreadMessage blanked = BlankedEdit(*store.GetMessage(thread.id, "edit-1").value());
      blanked.thread_id = thread.id;
      ASSERT_TRUE(store.UpdateMessage(blanked));
    }
    const ThreadMessage row = *store.GetMessage(thread.id, "edit-1").value();
    EXPECT_TRUE(row.text.empty()) << "the blanked words stay gone";
    EXPECT_EQ(EditTextOf(row), std::optional<std::string>(""));
    EXPECT_EQ(row.delivery, MessageDelivery::Relayed);
    store.Flush();
  }
  std::filesystem::remove_all(data_dir);
}

// A send's outcome writes the row's delivery state and nothing else: an edit of ours blanked (voided) while its send
// was on the way stays blank when the "delivered" mark lands after it.
TEST(SqliteThreadStoreTest, ADeliveryMarkChangesOnlyTheDeliveryState) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_delivery_mark_test";
  std::filesystem::remove_all(data_dir);
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    Thread thread;
    thread.id = "thread-direct-mark";
    thread.kind = ThreadKind::Direct;
    thread.title = "Bob";
    ASSERT_TRUE(store.UpsertThread(thread));
    ThreadMessage edit;
    edit.id = "edit-1";
    edit.thread_id = thread.id;
    edit.sender_contact_id = kLocalSelfContactId;
    edit.content_type = ChatContentType::Annotation;
    edit.target_message_id = "msg-1";
    edit.text = "words since deleted";
    edit.payload_json = BuildEditPayloadJson("msg-1", "words since deleted");
    edit.timestamp = 1500;
    edit.relay_visible = true;
    edit.delivery = MessageDelivery::Pending;
    ASSERT_TRUE(store.AppendMessage(edit));
    ThreadMessage blanked = BlankedEdit(*store.GetMessage(thread.id, "edit-1").value());
    blanked.thread_id = thread.id;
    ASSERT_TRUE(store.UpdateMessage(blanked));

    auto marked = store.UpdateMessageDelivery(thread.id, "edit-1", MessageDelivery::Relayed, MessageTransport::Relay,
                                              /*unless_delivered=*/false);
    ASSERT_TRUE(marked);
    EXPECT_TRUE(*marked);
    const ThreadMessage row = *store.GetMessage(thread.id, "edit-1").value();
    EXPECT_TRUE(row.text.empty()) << "the blanked words stay gone";
    EXPECT_EQ(EditTextOf(row), std::optional<std::string>(""));
    EXPECT_EQ(row.content_type, ChatContentType::Annotation);
    EXPECT_EQ(row.delivery, MessageDelivery::Relayed);
    EXPECT_EQ(row.transport, std::optional<MessageTransport>(MessageTransport::Relay));

    // A failed copy (unless_delivered) leaves a delivered row alone; a missing transport keeps the stored one.
    marked = store.UpdateMessageDelivery(thread.id, "edit-1", MessageDelivery::Failed, std::nullopt, true);
    ASSERT_TRUE(marked);
    EXPECT_FALSE(*marked);
    EXPECT_EQ(store.GetMessage(thread.id, "edit-1").value()->delivery, MessageDelivery::Relayed);
    marked = store.UpdateMessageDelivery(thread.id, "edit-1", MessageDelivery::Failed, std::nullopt, false);
    ASSERT_TRUE(marked);
    EXPECT_TRUE(*marked);
    EXPECT_EQ(store.GetMessage(thread.id, "edit-1").value()->delivery, MessageDelivery::Failed);
    EXPECT_EQ(store.GetMessage(thread.id, "edit-1").value()->transport,
              std::optional<MessageTransport>(MessageTransport::Relay));
    marked = store.UpdateMessageDelivery(thread.id, "unknown", MessageDelivery::Relayed, std::nullopt, false);
    ASSERT_TRUE(marked);
    EXPECT_FALSE(*marked);
    store.Flush();
  }
  std::filesystem::remove_all(data_dir);
}

// ThreadMessage::relays: kept with the row and read back; AddMessageRelay appends a key once, in one statement, and says
// whether the row changed; a rewrite of the row from a copy read before a relay was added keeps that relay.
TEST(SqliteThreadStoreTest, AMessagesRelaysAreKeptAndAddedOnce) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_relays_test";
  std::filesystem::remove_all(data_dir);
  const std::string thread_id = "thread-direct-relays";
  const std::string https = "https://relay.example";
  const std::string node = "node-relay:00ff";
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    Thread thread;
    thread.id = thread_id;
    thread.kind = ThreadKind::Direct;
    thread.title = "Bob";
    ASSERT_TRUE(store.UpsertThread(thread));
    ThreadMessage message;
    message.id = "msg-1";
    message.thread_id = thread_id;
    message.sender_contact_id = kLocalSelfContactId;
    message.text = "carried";
    message.timestamp = 10;
    message.relays = {https};
    ASSERT_TRUE(store.AppendMessage(message));
    ThreadMessage plain = message;
    plain.id = "msg-2";
    plain.relays.clear();
    ASSERT_TRUE(store.AppendMessage(plain));
    EXPECT_EQ(store.GetMessage(thread_id, "msg-1").value()->relays, std::vector<std::string>{https});
    EXPECT_TRUE(store.GetMessage(thread_id, "msg-2").value()->relays.empty());

    const ThreadMessage read_before = *store.GetMessage(thread_id, "msg-1").value();
    auto added = store.AddMessageRelay(thread_id, "msg-1", node);
    ASSERT_TRUE(added) << added.error().message;
    EXPECT_TRUE(*added);
    added = store.AddMessageRelay(thread_id, "msg-1", node);
    ASSERT_TRUE(added);
    EXPECT_FALSE(*added) << "a key the row holds is not added again";
    added = store.AddMessageRelay(thread_id, "missing", node);
    ASSERT_TRUE(added);
    EXPECT_FALSE(*added) << "no such row";
    added = store.AddMessageRelay(thread_id, "msg-1", "");
    ASSERT_TRUE(added);
    EXPECT_FALSE(*added);
    added = store.AddMessageRelay(thread_id, "msg-2", node);
    ASSERT_TRUE(added);
    EXPECT_TRUE(*added) << "a row with none takes its first";
    EXPECT_EQ(store.GetMessage(thread_id, "msg-1").value()->relays, (std::vector<std::string>{https, node}));
    EXPECT_EQ(store.GetMessage(thread_id, "msg-2").value()->relays, std::vector<std::string>{node});

    // A late send result written from the copy read before the node's copy was accepted: the node stays.
    ThreadMessage stale = read_before;
    stale.thread_id = thread_id;
    stale.delivery = MessageDelivery::Relayed;
    ASSERT_TRUE(store.UpdateMessage(stale));
    stale.relays.clear();
    ASSERT_TRUE(store.UpsertMessage(stale));
    const ThreadMessage after = *store.GetMessage(thread_id, "msg-1").value();
    EXPECT_EQ(after.delivery, MessageDelivery::Relayed);
    EXPECT_EQ(after.relays, (std::vector<std::string>{https, node}));
    store.Flush();
  }
  {
    // Closed before the folder goes: Windows will not delete an open database file.
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    EXPECT_EQ(store.GetMessage(thread_id, "msg-1").value()->relays, (std::vector<std::string>{https, node}))
        << "kept across a restart";
  }
  std::filesystem::remove_all(data_dir);
}

TEST(SqliteThreadStoreTest, ThreadMemoryRoundTripAndForgetOnClear) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_memory_test";
  std::filesystem::remove_all(data_dir);

  Thread thread;
  thread.id = "thread-ai-memory";
  thread.kind = ThreadKind::Ai;
  thread.title = "Memory";

  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  ASSERT_TRUE(store.UpsertThread(thread));

  ConversationSummary summary;
  summary.schema_version = 1;
  summary.version = 1;
  summary.text = "User prefers concise answers.";
  summary.compacted_through_display_order = 10;
  summary.updated_at = 1234;
  ASSERT_TRUE(store.SetThreadMemory(thread.id, summary));

  auto loaded = store.GetThreadMemory(thread.id);
  ASSERT_TRUE(loaded);
  ASSERT_TRUE(loaded->has_value());
  EXPECT_EQ(loaded->value().text, summary.text);
  EXPECT_EQ(loaded->value().version, 1);
  EXPECT_EQ(loaded->value().compacted_through_display_order, 10);

  ThreadMessage message;
  message.id = "msg-before";
  message.thread_id = thread.id;
  message.sender_contact_id = kLocalSelfContactId;
  message.text = "old";
  message.display_order = 5;
  message.timestamp = 1;
  ASSERT_TRUE(store.AppendMessage(message));

  message.id = "msg-after";
  message.text = "recent";
  message.display_order = 20;
  ASSERT_TRUE(store.AppendMessage(message));

  const ContextBudget budget{};
  auto context = store.GetMessagesForContext(thread.id, budget);
  ASSERT_TRUE(context);
  ASSERT_EQ(context->size(), 1u);
  EXPECT_EQ(context->front().text, "recent");

  ASSERT_TRUE(store.ClearMessages(thread.id, ClearMessagesOptions{}));
  loaded = store.GetThreadMemory(thread.id);
  ASSERT_TRUE(loaded);
  ASSERT_TRUE(loaded->has_value());

  ASSERT_TRUE(store.ClearMessages(thread.id, ClearMessagesOptions{.forget_memory = true}));
  loaded = store.GetThreadMemory(thread.id);
  ASSERT_TRUE(loaded);
  EXPECT_FALSE(loaded->has_value());
}

TEST(SqliteThreadStoreTest, MessageBodyIsEncryptedOnDisk) {
  const std::filesystem::path data_dir = std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_enc_test";
  std::filesystem::remove_all(data_dir);

  Thread thread;
  thread.id = "thread-enc";
  thread.kind = ThreadKind::Ai;
  thread.title = "Enc";

  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  ASSERT_TRUE(store.UpsertThread(thread));

  ThreadMessage message;
  message.id = "msg-secret";
  message.thread_id = thread.id;
  message.sender_contact_id = kLocalSelfContactId;
  message.text = "super secret plaintext";
  message.timestamp = 1;
  ASSERT_TRUE(store.AppendMessage(message));
  store.Flush();

  const std::filesystem::path thread_db = data_dir / "threads" / thread.id / "thread.db";
  sqlite3* db = nullptr;
  ASSERT_EQ(sqlite3_open_v2(thread_db.string().c_str(), &db, SQLITE_OPEN_READONLY, nullptr), SQLITE_OK);
  sqlite3_stmt* stmt = nullptr;
  ASSERT_EQ(sqlite3_prepare_v2(db, "SELECT content_enc FROM messages WHERE id = ?;", -1, &stmt, nullptr), SQLITE_OK);
  sqlite3_bind_text(stmt, 1, message.id.c_str(), -1, SQLITE_TRANSIENT);
  ASSERT_EQ(sqlite3_step(stmt), SQLITE_ROW);
  const void* blob = sqlite3_column_blob(stmt, 0);
  const int blob_size = sqlite3_column_bytes(stmt, 0);
  ASSERT_GT(blob_size, 0);
  const std::string_view on_disk(static_cast<const char*>(blob), static_cast<size_t>(blob_size));
  EXPECT_EQ(on_disk.find(message.text), std::string_view::npos);
  sqlite3_finalize(stmt);
  sqlite3_close(db);
}

TEST(SqliteThreadStoreTest, OneUnreadableRowDoesNotBlankThePage) {
  const std::filesystem::path data_dir = std::filesystem::temp_directory_path() / "pp_browser_sqlite_bad_row_test";
  std::filesystem::remove_all(data_dir);
  Thread thread;
  thread.id = "thread-bad-row";
  thread.kind = ThreadKind::Group;
  thread.title = "Bad row";
  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  ASSERT_TRUE(store.UpsertThread(thread));
  for (const char* id : {"m1", "m2", "m3"}) {
    ThreadMessage message;
    message.id = id;
    message.thread_id = thread.id;
    message.sender_contact_id = kLocalSelfContactId;
    message.text = std::string("text ") + id;
    message.timestamp = 1;
    ASSERT_TRUE(store.AppendMessage(message));
  }
  store.Flush();

  // m2's sealed body is damaged (as an old or interrupted write might leave it).
  sqlite3* db = nullptr;
  ASSERT_EQ(sqlite3_open_v2((data_dir / "threads" / thread.id / "thread.db").string().c_str(), &db,
                            SQLITE_OPEN_READWRITE, nullptr),
            SQLITE_OK);
  ASSERT_EQ(
      sqlite3_exec(db, "UPDATE messages SET content_enc = x'0102030405' WHERE id = 'm2';", nullptr, nullptr, nullptr),
      SQLITE_OK);
  sqlite3_close(db);

  auto page = store.GetMessagesPage(thread.id, std::nullopt, 50);
  ASSERT_TRUE(page);
  ASSERT_EQ(page->size(), 2u) << "the rest of the page reads";
  EXPECT_EQ(page->front().id, "m1");
  EXPECT_EQ(page->back().id, "m3");

  // The row is not deleted: it is still there to be looked at.
  ASSERT_EQ(sqlite3_open_v2((data_dir / "threads" / thread.id / "thread.db").string().c_str(), &db,
                            SQLITE_OPEN_READONLY, nullptr),
            SQLITE_OK);
  sqlite3_stmt* stmt = nullptr;
  ASSERT_EQ(sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM messages;", -1, &stmt, nullptr), SQLITE_OK);
  ASSERT_EQ(sqlite3_step(stmt), SQLITE_ROW);
  EXPECT_EQ(sqlite3_column_int(stmt, 0), 3);
  sqlite3_finalize(stmt);
  sqlite3_close(db);
}

TEST(SqliteThreadStoreTest, ListThreadsPreviewRoundTripEncrypted) {
  const std::filesystem::path data_dir = std::filesystem::temp_directory_path() / "pp_browser_sqlite_preview_enc_test";
  std::filesystem::remove_all(data_dir);

  Thread thread;
  thread.id = "thread-preview";
  thread.kind = ThreadKind::Ai;
  thread.title = "Preview";
  thread.preview = "sidebar snippet";

  SqliteThreadStore store(data_dir.string());
  AssertStoreUnlocked(store);
  ASSERT_TRUE(store.UpsertThread(thread));

  auto threads = store.ListThreads();
  ASSERT_TRUE(threads);
  ASSERT_EQ(threads->size(), 1u);
  EXPECT_EQ(threads->front().preview, "sidebar snippet");
}

/** A System row of `control_type` from Bob, with `text` as what an app that does not know the type shows. */
ThreadMessage SystemRow(const std::string& thread_id, const std::string& id, const std::string& control_type,
                        const std::string& text, const int64_t timestamp) {
  ThreadMessage row;
  row.id = id;
  row.thread_id = thread_id;
  row.sender_contact_id = "account:bob";
  row.content_type = ChatContentType::System;
  row.generation = "system";
  row.payload_json = std::string(R"({"control_type":")") + control_type + R"("})";
  row.text = text;
  row.timestamp = timestamp;
  row.delivery = MessageDelivery::Relayed;
  return row;
}

// The chat list follows pp-cpp-comms' timeline rule (MessageKinds' InTimeline): a row the chat does not show neither
// moves the chat up nor becomes its preview, in a group's chat and in a direct one.
TEST(SqliteThreadStoreTest, ARowOutOfTheTimelineLeavesTheChatsPlaceAndPreview) {
  const std::filesystem::path data_dir =
      std::filesystem::temp_directory_path() / "pp_browser_sqlite_thread_store_timeline_test";
  std::filesystem::remove_all(data_dir);
  {
    SqliteThreadStore store(data_dir.string());
    AssertStoreUnlocked(store);
    Thread group;
    group.id = "thread-group";
    group.kind = ThreadKind::Group;
    group.group_id = "group-1";
    group.title = "Hike";
    Thread direct;
    direct.id = "thread-direct";
    direct.kind = ThreadKind::Direct;
    direct.title = "Bob";
    for (const Thread& thread : {group, direct}) {
      ASSERT_TRUE(store.UpsertThread(thread));
      ThreadMessage hello;
      hello.id = thread.id + "-hello";
      hello.thread_id = thread.id;
      hello.sender_contact_id = "account:bob";
      hello.text = "hello";
      hello.timestamp = 1000;
      hello.delivery = MessageDelivery::Relayed;
      ASSERT_TRUE(store.AppendMessage(hello));
    }
    const auto place = [&store](const std::string& thread_id) {
      const Thread thread = store.GetThread(thread_id).value().value();
      return std::make_pair(thread.updated_at, thread.preview);
    };

    // A kind this build does not know, with no text for an older app to show: nothing to read, anywhere.
    for (const std::string& thread_id : {group.id, direct.id}) {
      const auto before = place(thread_id);
      ASSERT_TRUE(store.AppendMessage(SystemRow(thread_id, thread_id + "-unknown", "x_not_declared", "", 2000)));
      EXPECT_EQ(place(thread_id), before) << thread_id << ": an unknown kind with no fallback text";
    }
    // A membership event is not news in a direct chat (its group's chat says it).
    const auto direct_before = place(direct.id);
    ASSERT_TRUE(store.AppendMessage(SystemRow(direct.id, "direct-joined", "member_joined", "Ana joined", 3000)));
    EXPECT_EQ(place(direct.id), direct_before) << "a membership event in a direct chat";

    // What the timeline shows still moves the chat: an unknown kind's fallback text, and the group's own event.
    ASSERT_TRUE(store.AppendMessage(SystemRow(group.id, "group-joined", "member_joined", "Ana joined", 4000)));
    EXPECT_EQ(place(group.id), std::make_pair(int64_t{4000}, std::string("Ana joined")));
    ASSERT_TRUE(
        store.AppendMessage(SystemRow(direct.id, "direct-fallback", "x_not_declared", "Update to see this", 5000)));
    EXPECT_EQ(place(direct.id), std::make_pair(int64_t{5000}, std::string("Update to see this")));
    store.Flush();
  }
  std::filesystem::remove_all(data_dir);
}

TEST(ConversationSummaryCodecTest, RoundTripMatchesSchema) {
  ConversationSummary summary;
  summary.schema_version = ConversationSummaryCodec::kSchemaVersion;
  summary.version = 2;
  summary.text = "Merged facts.";
  summary.compacted_through_display_order = 99;
  summary.updated_at = 5678;

  auto encoded = ConversationSummaryCodec::Encode(summary);
  ASSERT_TRUE(encoded);
  auto decoded = ConversationSummaryCodec::Decode(*encoded);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(decoded->text, summary.text);
  EXPECT_EQ(decoded->version, 2);
  EXPECT_EQ(decoded->compacted_through_display_order, 99);
}

TEST(ChatPayloadCodecTest, VectorATextRoundTrip) {
  const auto encoded = ChatPayloadCodec::EncodeText("Hello");
  ASSERT_TRUE(encoded);
  EXPECT_EQ("0100000000000000000548656c6c6f", [](const std::vector<uint8_t>& bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    for (const uint8_t byte : bytes) {
      out.push_back(kHex[byte >> 4]);
      out.push_back(kHex[byte & 0x0f]);
    }
    return out;
  }(*encoded));

  ThreadMessage message;
  ASSERT_TRUE(ChatPayloadCodec::ApplyRowToMessage(*encoded, message));
  EXPECT_EQ(message.text, "Hello");
}

class DeleteThreadFilesTest : public ::testing::Test {
protected:
  void SetUp() override {
    data_dir_ = std::filesystem::temp_directory_path() / ("pp_browser_delete_thread_files_" + util::GenerateUuid());
    store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
    AssertStoreUnlocked(*store_);
  }

  void TearDown() override {
    store_.reset();
    std::error_code ec;
    std::filesystem::remove_all(data_dir_, ec);
  }

  std::filesystem::path data_dir_;
  std::unique_ptr<SqliteThreadStore> store_;
};

// A chat's folder goes file by file: one that is refused (a view another program holds open) leaves only itself, and
// the chat's rows are gone either way.
TEST_F(DeleteThreadFilesTest, AFileThatCannotBeRemovedLeavesOnlyItself) {
  Thread thread;
  thread.id = "thread-delete-1";
  thread.kind = ThreadKind::Ai;
  thread.title = "AI";
  thread.updated_at = 1;
  ASSERT_TRUE(store_->UpsertThread(thread));
  const std::filesystem::path folder = SqliteThreadDir(data_dir_.string(), thread.id);
  using platform::test_files::Touch;
  Touch(folder / "blobs_view" / "a.jpg");
  Touch(folder / "blobs_view" / "b.jpg");
  platform::test_files::RefusedFile refused(folder / "blobs_view" / "held" / "c.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";

  auto deleted = store_->DeleteThread(thread.id);
  ASSERT_TRUE(deleted);
  EXPECT_TRUE(*deleted);
  EXPECT_FALSE(std::filesystem::exists(SqliteThreadDbFile(data_dir_.string(), thread.id)));
  EXPECT_FALSE(std::filesystem::exists(folder / "blobs_view" / "a.jpg"));
  EXPECT_FALSE(std::filesystem::exists(folder / "blobs_view" / "b.jpg"));
  EXPECT_TRUE(std::filesystem::exists(folder / "blobs_view" / "held" / "c.jpg"));
  auto found = store_->GetThread(thread.id);
  ASSERT_TRUE(found);
  EXPECT_FALSE(found->has_value()) << "the rows went";
}

// A removed chat stays gone: nothing makes its folder again, and a folder of it that stayed is never a chat again.
class RemovedChatTest : public ::testing::Test {
protected:
  void SetUp() override {
    data_dir_ = std::filesystem::temp_directory_path() / ("pp_browser_removed_chat_" + util::GenerateUuid());
    Reopen();
  }

  void TearDown() override {
    store_.reset();
    std::error_code ec;
    std::filesystem::remove_all(data_dir_, ec);
  }

  void Reopen() {
    store_.reset();
    store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
    AssertStoreUnlocked(*store_);
  }

  Thread MakeChat(const std::string& id) {
    Thread thread;
    thread.id = id;
    thread.kind = ThreadKind::Ai;
    thread.title = "AI";
    thread.updated_at = 1;
    EXPECT_TRUE(store_->UpsertThread(thread));
    ThreadMessage message;
    message.id = "msg-" + id;
    message.thread_id = id;
    message.sender_contact_id = kLocalSelfContactId;
    message.text = "hello";
    message.timestamp = 42;
    EXPECT_TRUE(store_->AppendMessage(message));
    return thread;
  }

  bool Listed(const std::string& id) {
    auto threads = store_->ListThreads();
    EXPECT_TRUE(threads);
    return threads && std::any_of(threads->begin(), threads->end(), [&](const Thread& t) { return t.id == id; });
  }

  std::filesystem::path Folder(const std::string& id) const { return SqliteThreadDir(data_dir_.string(), id); }

  static ThreadMessage MessageIn(const std::string& thread_id) {
    ThreadMessage message;
    message.id = "late-1";
    message.thread_id = thread_id;
    message.sender_contact_id = kLocalSelfContactId;
    message.text = "late";
    message.timestamp = 43;
    return message;
  }

  std::filesystem::path data_dir_;
  std::unique_ptr<SqliteThreadStore> store_;
};

// Every read of a chat the catalog does not list answers as for a chat with nothing in it, and makes nothing on disk.
TEST_F(RemovedChatTest, EveryReadOfAnUnlistedChatIsEmptyAndMakesNoFolder) {
  const std::string id = "never-made";
  auto messages = store_->GetMessages(id);
  ASSERT_TRUE(messages);
  EXPECT_TRUE(messages->empty());
  auto page = store_->GetMessagesPage(id, std::nullopt, 10);
  ASSERT_TRUE(page);
  EXPECT_TRUE(page->empty());
  auto context = store_->GetMessagesForContext(id, ContextBudget{});
  ASSERT_TRUE(context);
  EXPECT_TRUE(context->empty());
  auto memory = store_->GetThreadMemory(id);
  ASSERT_TRUE(memory);
  EXPECT_FALSE(memory->has_value());
  auto eligible_count = store_->CountContextEligibleMessagesAfter(id, 0);
  ASSERT_TRUE(eligible_count);
  EXPECT_EQ(*eligible_count, 0);
  auto annotation_count = store_->CountAnnotationsForTarget(id, "m");
  ASSERT_TRUE(annotation_count);
  EXPECT_EQ(*annotation_count, 0);
  auto eligible = store_->GetContextEligibleMessagesAfter(id, 0);
  ASSERT_TRUE(eligible);
  EXPECT_TRUE(eligible->empty());
  auto one = store_->GetMessage(id, "m");
  ASSERT_TRUE(one);
  EXPECT_FALSE(one->has_value());
  auto by_generation = store_->GetMessagesByGeneration(id, {"g"});
  ASSERT_TRUE(by_generation);
  EXPECT_TRUE(by_generation->empty());
  auto annotations = store_->GetAnnotationsForTarget(id, "m");
  ASSERT_TRUE(annotations);
  EXPECT_TRUE(annotations->empty());
  auto has = store_->HasMessageId(id, "m");
  ASSERT_TRUE(has);
  EXPECT_FALSE(*has);
  auto by_seq = store_->GetMessagesBySeqRange(id, SeqRangeQuery{});
  ASSERT_TRUE(by_seq);
  EXPECT_TRUE(by_seq->empty());
  auto exported = store_->ExportMessagesUpTo(id, std::nullopt);
  ASSERT_TRUE(exported);
  EXPECT_TRUE(exported->empty());
  // Changes to rows the chat would have: there are none, so none is made.
  auto updated = store_->UpdateMessage(MessageIn(id));
  ASSERT_TRUE(updated);
  EXPECT_FALSE(*updated);
  auto delivery = store_->UpdateMessageDelivery(id, "m", MessageDelivery::Relayed, std::nullopt, false);
  ASSERT_TRUE(delivery);
  EXPECT_FALSE(*delivery);
  auto relay = store_->AddMessageRelay(id, "m", "relay");
  ASSERT_TRUE(relay);
  EXPECT_FALSE(*relay);
  auto unsent = store_->RemoveUnsentMessage(id, "m");
  ASSERT_TRUE(unsent);
  EXPECT_FALSE(*unsent);
  EXPECT_TRUE(store_->ClearThreadMemory(id));
  EXPECT_TRUE(store_->CancelOldEpochPending(id, 1));

  EXPECT_FALSE(platform::test_files::Exists(Folder(id)));
  EXPECT_FALSE(Listed(id));
}

// Every write that would put something in a chat the catalog does not list is refused, and makes nothing on disk.
TEST_F(RemovedChatTest, EveryWriteToAnUnlistedChatIsRefusedAndMakesNoFolder) {
  const std::string id = "never-made";
  EXPECT_FALSE(store_->AppendMessage(MessageIn(id)));
  EXPECT_FALSE(store_->UpsertMessage(MessageIn(id)));
  EXPECT_FALSE(store_->SetThreadMemory(id, ConversationSummary{}));
  EXPECT_FALSE(store_->SetPeerSyncState(id, 1, PeerSyncState{}));
  EXPECT_FALSE(store_->BumpLocalChatTargetEpoch(id));
  EXPECT_FALSE(store_->AppendMessageWithPassiveEpochAdopt(MessageIn(id), 1, 2, PeerSyncState{}));
  EXPECT_FALSE(store_->ClearMessages(id, ClearMessagesOptions{})); // "no such chat", as for one never made

  EXPECT_FALSE(platform::test_files::Exists(Folder(id)));
  EXPECT_FALSE(Listed(id));
}

// A removed chat: a message that comes after the removal is not written, and the folder is not made again.
TEST_F(RemovedChatTest, AWriteAfterTheRemovalMakesNothing) {
  const Thread chat = MakeChat("chat-late");
  ASSERT_TRUE(store_->DeleteThread(chat.id));
  ASSERT_FALSE(platform::test_files::Exists(Folder(chat.id)));

  EXPECT_FALSE(store_->AppendMessage(MessageIn(chat.id)));
  auto messages = store_->GetMessages(chat.id);
  ASSERT_TRUE(messages);
  EXPECT_TRUE(messages->empty());
  EXPECT_FALSE(platform::test_files::Exists(Folder(chat.id)));

  Reopen();
  EXPECT_FALSE(Listed(chat.id));
  EXPECT_FALSE(platform::test_files::Exists(Folder(chat.id)));
}

// A removed chat whose folder stayed (a file another program held) is not a chat again at the next start; no chat is
// made under its id while the folder is there, and a later start takes the folder once it can.
TEST_F(RemovedChatTest, AFolderThatStayedIsNotAChatAgain) {
  const Thread chat = MakeChat("chat-held");
  platform::test_files::RefusedFile refused(Folder(chat.id) / "held.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";

  ASSERT_TRUE(store_->DeleteThread(chat.id));
  ASSERT_TRUE(platform::test_files::Exists(Folder(chat.id) / "held.jpg"));

  Reopen();
  EXPECT_FALSE(Listed(chat.id)) << "taken back in as a chat";
  EXPECT_FALSE(store_->UpsertThread(chat)) << "a chat made under a removed id while its folder is there";
  EXPECT_FALSE(Listed(chat.id));

  refused.Release();
  Reopen(); // the start tries the folder again
  EXPECT_FALSE(platform::test_files::Exists(Folder(chat.id)));
  EXPECT_FALSE(Listed(chat.id));
  EXPECT_TRUE(store_->UpsertThread(chat)) << "the id is free once the folder is gone";
}

// A chat store reset that left files: at the next open nothing of the old store comes back, the folders left go once
// they can, and what is made after the reset stays.
TEST_F(RemovedChatTest, AResetThatLeftFilesBringsNoOldChatBack) {
  const Thread held = MakeChat("chat-held");
  const Thread other = MakeChat("chat-other");
  store_.reset();
  platform::test_files::RefusedFile refused(Folder(held.id) / "held.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";
  ASSERT_GT(RemoveChatStoreFiles(data_dir_.string()), 0u);
  ASSERT_TRUE(platform::test_files::Exists(SqliteChatStoreResetMark(data_dir_.string())));

  Reopen();
  EXPECT_FALSE(Listed(held.id)) << "an old chat taken back in";
  EXPECT_FALSE(Listed(other.id));
  EXPECT_FALSE(platform::test_files::Exists(SqliteChatStoreResetMark(data_dir_.string())));
  const Thread fresh = MakeChat("chat-after-reset");

  refused.Release();
  Reopen();
  EXPECT_FALSE(platform::test_files::Exists(Folder(held.id)));
  EXPECT_FALSE(Listed(held.id));
  EXPECT_TRUE(Listed(fresh.id)) << "a chat made after the reset went";
  EXPECT_TRUE(platform::test_files::Exists(Folder(fresh.id)));
}

// While the reset mark stands, the old catalog is never read: a start after a reset that stopped halfway opens an empty
// one, and takes the old chats' folders.
TEST_F(RemovedChatTest, TheResetMarkKeepsTheOldCatalogUnread) {
  const Thread chat = MakeChat("chat-old");
  store_->Flush();
  store_.reset();
  std::ofstream(SqliteChatStoreResetMark(data_dir_.string())) << "";

  Reopen();
  EXPECT_FALSE(Listed(chat.id)) << "the old catalog was read";
  EXPECT_FALSE(platform::test_files::Exists(Folder(chat.id)));
  EXPECT_FALSE(platform::test_files::Exists(SqliteChatStoreResetMark(data_dir_.string())));
}

// A reset that took everything leaves no mark behind: the next open is a plain one.
TEST_F(RemovedChatTest, AResetThatTookEverythingLeavesNoMark) {
  (void)MakeChat("chat-one");
  store_.reset();
  ASSERT_EQ(RemoveChatStoreFiles(data_dir_.string()), 0u);
  EXPECT_FALSE(platform::test_files::Exists(SqliteChatStoreResetMark(data_dir_.string())));
}

class IncompatibleProfileDbTest : public ::testing::Test {
protected:
  void SetUp() override {
    data_dir_ = std::filesystem::temp_directory_path() / "pp_browser_sqlite_profile_version_guard_test";
    std::filesystem::remove_all(data_dir_);
  }

  void TearDown() override {
    store_.reset();
    std::filesystem::remove_all(data_dir_);
  }

  std::filesystem::path data_dir_;
  std::unique_ptr<SqliteThreadStore> store_;
};

TEST_F(IncompatibleProfileDbTest, FailsEveryCallNotJustTheFirst) {
  {
    auto bootstrap = std::make_unique<SqliteThreadStore>(data_dir_.string());
    AssertStoreUnlocked(*bootstrap);
    ASSERT_TRUE(bootstrap->ListThreads());
    bootstrap->Flush();
    bootstrap.reset();
  }

  const std::filesystem::path profile_db = data_dir_ / "threads" / "profile.db";
  ASSERT_TRUE(std::filesystem::exists(profile_db));
  {
    sqlite3* db = nullptr;
    ASSERT_EQ(sqlite3_open(profile_db.string().c_str(), &db), SQLITE_OK);
    // Newer than this build's (an older one is migrated or reset: sqlite_migrations_test).
    const std::string newer = "PRAGMA user_version = " + std::to_string(kSqliteThreadProfileUserVersion + 1) + ";";
    ASSERT_EQ(sqlite3_exec(db, newer.c_str(), nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(db);
  }

  store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
  AssertStoreUnlocked(*store_);

  auto first = store_->ListThreads();
  ASSERT_FALSE(first);
  EXPECT_NE(first.error().message.find("Incompatible"), std::string::npos);

  // The guard must fire on every call. A failed open still assigned profile_db_,
  // so the early return in OpenProfileDb() skipped the version check from the
  // second call on and the store went on to read an incompatible database.
  auto second = store_->ListThreads();
  ASSERT_FALSE(second);
  EXPECT_NE(second.error().message.find("Incompatible"), std::string::npos);
}

} // namespace
} // namespace pp::dude::storage
