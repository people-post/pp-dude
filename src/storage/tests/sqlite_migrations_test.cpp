#include "core/people/IdentityStore.h"
#include "core/people/CardKeys.h"
#include "storage/SqliteCallSessionStore.h"
#include "common/Utilities.h"
#include "storage/SqliteChatDbLadders.h"
#include "storage/SqliteChatStoreGate.h"
#include "storage/SqliteThreadLocalPrefsStore.h"
#include "storage/SqliteThreadMentionsStore.h"
#include "storage/SqliteMigrations.h"
#include "storage/SqlitePeerSessionStore.h"
#include "storage/SqliteThreadSchema.h"
#include "storage/SqliteThreadStore.h"
#include "platform/testing/RefusedFile.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <sqlite3.h>
#include <string>
#include <utility>
#include <vector>
#include "storage/types/Names.h"

// D105 (DATA_LAYOUT § Schema versions): each chat database moves up a ladder of versions, from a floor. Release 1
// starts clean (release-compatibility RC017): each floor is release 1's schema, so a file below it is reset and one
// above it refused; the runner's steps are tested on a ladder of their own.

namespace pp::dude::storage {
namespace {

ByteVector TestDek() {
  ByteVector dek(32);
  for (size_t i = 0; i < dek.size(); ++i) {
    dek[i] = static_cast<uint8_t>(0x30 + i);
  }
  return dek;
}

class SqliteMigrationsTest : public ::testing::Test {
protected:
  void SetUp() override {
    data_dir_ = std::filesystem::temp_directory_path() /
                ("pp_browser_sqlite_migrations_" +
                 std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
    std::filesystem::remove_all(data_dir_);
    std::filesystem::create_directories(data_dir_);
  }

  void TearDown() override {
    sessions_.reset();
    store_.reset();
    CloseDb();
    std::filesystem::remove_all(data_dir_);
  }

  std::string ProfileDb() const { return SqliteThreadProfileDbFile(data_dir_.string()); }

  /** A store on the profile, unlocked. */
  SqliteThreadStore& OpenStore() {
    store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
    EXPECT_TRUE(store_->SetDek(TestDek()));
    return *store_;
  }

  void CloseStore() {
    if (store_) {
      store_->Flush();
      store_.reset();
    }
  }

  /** A profile whose catalog holds one AI chat with one message, written at today's schema. */
  void WriteProfileWithAChat() {
    SqliteThreadStore& store = OpenStore();
    Thread thread;
    thread.id = "thread-kept";
    thread.kind = ThreadKind::Ai;
    thread.title = "Kept";
    thread.updated_at = 7;
    ASSERT_TRUE(store.UpsertThread(thread));
    ThreadMessage message;
    message.id = "msg-kept";
    message.thread_id = thread.id;
    message.sender_contact_id = kLocalSelfContactId;
    message.text = "still here";
    message.timestamp = 7;
    ASSERT_TRUE(store.AppendMessage(message));
    CloseStore();
  }

  sqlite3* Db(const std::string& path) {
    CloseDb();
    EXPECT_EQ(sqlite3_open(path.c_str(), &db_), SQLITE_OK);
    return db_;
  }
  void CloseDb() {
    if (db_) {
      sqlite3_close(db_);
      db_ = nullptr;
    }
  }
  void Exec(sqlite3* db, const std::string& sql) {
    char* err = nullptr;
    ASSERT_EQ(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err), SQLITE_OK) << sql << ": " << (err ? err : "");
    sqlite3_free(err);
  }
  int Version(const std::string& path) {
    auto version = SqliteUserVersion(Db(path));
    CloseDb();
    return version ? *version : -1;
  }

  /** The profile's session store, unlocked (the chat store must be open: OpenStore). */
  SqlitePeerSessionStore& Sessions() {
    sessions_ = std::make_unique<SqlitePeerSessionStore>(ProfileDb(), "profile");
    EXPECT_TRUE(sessions_->SetDek(TestDek()));
    return *sessions_;
  }

  static PeerSessionRecord Session(const std::string& account, const CryptoChannel channel, const uint32_t epoch,
                                   const std::string& device = {}) {
    PeerSessionRecord record;
    record.key = PeerSessionKey{
        .peer_identity_kind = "account", .peer_identity_value = account, .channel = channel, .peer_device = device};
    record.session_epoch = epoch;
    record.master_psk_b64 = kTestPsk;
    return record;
  }

  /**
   * A chat and the sessions a reset tells apart, at today's schema: public ones with a key (an account's and a
   * device pair's), and what a reset drops — a private session, a public one with only a retired key.
   */
  void WriteProfileWithSessions() {
    WriteProfileWithAChat();
    OpenStore();
    SqlitePeerSessionStore& sessions = Sessions();
    ASSERT_TRUE(sessions.Save(Session("account:ann", CryptoChannel::E2ePublic, 7)));
    ASSERT_TRUE(sessions.Save(Session("account:ann", CryptoChannel::E2ePublic, 3, "QmAnnPhone")));
    ASSERT_TRUE(sessions.Save(Session("account:bob", CryptoChannel::E2e, 4)));
    PeerSessionRecord retired_only = Session("account:cat", CryptoChannel::E2ePublic, 2);
    retired_only.master_psk_b64.reset();
    retired_only.retired_psks = {RetiredPskEntry{.epoch = 1, .master_psk_b64 = kTestPsk, .retired_at = 1}};
    ASSERT_TRUE(sessions.Save(retired_only));
    ASSERT_EQ(sessions.List().value().size(), 4u);
    sessions_.reset();
    CloseStore();
  }

  void SetProfileBelowTheFloor() {
    Exec(Db(ProfileDb()), "PRAGMA user_version = " + std::to_string(kSqliteThreadProfileFloorVersion - 1) + ";");
    CloseDb();
  }

  /** After the reset: the chats are gone, and the sessions left are `expected` (key → epoch), each to restart. */
  void ExpectResetKeeping(const std::vector<std::pair<PeerSessionKey, uint32_t>>& expected) {
    SqliteThreadStore& store = OpenStore();
    ASSERT_TRUE(store.ListThreads().value().empty()) << "the chats were reset";
    EXPECT_TRUE(TakeChatStoreResetNotice(data_dir_.string()));
    auto listed = Sessions().List();
    ASSERT_TRUE(listed) << listed.error().message;
    ASSERT_EQ(listed->size(), expected.size());
    for (const auto& [key, epoch] : expected) {
      auto loaded = sessions_->Load(key);
      ASSERT_TRUE(loaded) << loaded.error().message;
      ASSERT_TRUE(*loaded) << key.peer_identity_value << " " << key.peer_device << " is kept";
      EXPECT_EQ((*loaded)->session_epoch, epoch) << "its epoch is kept";
      EXPECT_EQ((*loaded)->master_psk_b64, std::optional<std::string>(kTestPsk)) << "its key reads under the DEK";
      EXPECT_TRUE((*loaded)->restart_pending) << "the pair starts its next epoch";
    }
    sessions_.reset();
    CloseStore();
    EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion);
  }

  static constexpr const char* kTestPsk = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=";

  std::filesystem::path data_dir_;
  std::unique_ptr<SqliteThreadStore> store_;
  std::unique_ptr<SqlitePeerSessionStore> sessions_;
  sqlite3* db_ = nullptr;
};

TEST_F(SqliteMigrationsTest, AFreshInstallGetsTheCurrentSchema) {
  SqliteThreadStore& store = OpenStore();
  ASSERT_TRUE(store.ListThreads());
  CloseStore();
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion);
  EXPECT_FALSE(TakeChatStoreResetNotice(data_dir_.string())) << "nothing was reset";
}

TEST_F(SqliteMigrationsTest, BelowTheFloorTheChatStoreIsResetAndSaysSoOnce) {
  WriteProfileWithAChat();
  Exec(Db(ProfileDb()), "PRAGMA user_version = " + std::to_string(kSqliteThreadProfileFloorVersion - 1) + ";");
  CloseDb();

  SqliteThreadStore& store = OpenStore();
  auto threads = store.ListThreads();
  ASSERT_TRUE(threads) << threads.error().message;
  EXPECT_TRUE(threads->empty()) << "too old to upgrade: the chats were reset";
  CloseStore();
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion);
  EXPECT_FALSE(std::filesystem::exists(SqliteThreadDbFile(data_dir_.string(), "thread-kept")));
  EXPECT_TRUE(TakeChatStoreResetNotice(data_dir_.string()));
  EXPECT_FALSE(TakeChatStoreResetNotice(data_dir_.string())) << "once";
}

// Our own account card lives beside the identity, outside the chat store: a store too old to upgrade goes, it stays
// (so the next start's card is the account's list, not a fresh one that signs out the other devices).
TEST_F(SqliteMigrationsTest, BelowTheFloorTheResetLeavesOurCardBesideTheIdentity) {
  {
    IdentityStore identity(data_dir_.string(), "profile");
    ASSERT_TRUE(identity.SetDek(TestDek()));
    const LocalIdentity me = identity.LoadOrCreate().value();
    AccountCard card;
    card.keys = MakeKeyCard(me.account_id, me.account_signing_public_key_b64, me.kem_public_key_b64,
                            [&identity](const ByteVector& bytes) { return identity.SignBytes(bytes); })
                    .value();
    card.devices = {AccountCardDevice{
        .peer_id = me.peer_id,
        .signing_public_key_b64 = TypedKeyB64(pp::crypto::BlobKind::kSignaturePublicKey, me.public_key_b64).value(),
        .kem_public_key_b64 = TypedKeyB64(pp::crypto::BlobKind::kKemPublicKey, me.device_kem_public_key_b64).value()}};
    card.issued_at = 1'761'235'200'000;
    ASSERT_TRUE(identity.KeepOwnCard(
        SignAccountCard(card, [&identity](const ByteVector& bytes) { return identity.SignBytes(bytes); }).value()));
  }
  WriteProfileWithAChat();
  Exec(Db(ProfileDb()), "PRAGMA user_version = " + std::to_string(kSqliteThreadProfileFloorVersion - 1) + ";");
  CloseDb();

  SqliteThreadStore& store = OpenStore();
  ASSERT_TRUE(store.ListThreads().value().empty()) << "the chats were reset";
  CloseStore();
  IdentityStore identity(data_dir_.string(), "profile");
  ASSERT_TRUE(identity.SetDek(TestDek()));
  auto kept = identity.OwnCard();
  ASSERT_TRUE(kept) << kept.error().message;
  ASSERT_TRUE(*kept) << "our card outlived the reset";
  EXPECT_EQ((*kept)->issued_at, 1'761'235'200'000);
}

// A reset below the floor keeps what Me → Storage → Reset chats keeps: the public sessions with a key, each pair to
// restart in its next epoch — else this device numbers from 1 again in an epoch the peer holds messages of, and the
// peer drops them (D014, #378). Read from the old file as it is.
TEST_F(SqliteMigrationsTest, BelowTheFloorTheResetKeepsThePublicSessions) {
  WriteProfileWithSessions();
  SetProfileBelowTheFloor();

  const PeerSessionKey account{"account", "account:ann", CryptoChannel::E2ePublic, ""};
  const PeerSessionKey device{"account", "account:ann", CryptoChannel::E2ePublic, "QmAnnPhone"};
  ExpectResetKeeping({{account, 7}, {device, 3}});
  OpenStore();
  auto seq = Sessions().AllocateSenderSeq(device);
  ASSERT_TRUE(seq) << seq.error().message;
  EXPECT_EQ(*seq, 1u) << "the device pair's numbering starts over (in the next epoch, restart_pending)";
}

// A file from before some of today's session columns: what it has is kept, the rest reads as the store's default.
TEST_F(SqliteMigrationsTest, BelowTheFloorAnOlderSessionTableStillKeepsItsPublicSessions) {
  WriteProfileWithSessions();
  sqlite3* db = Db(ProfileDb());
  for (const char* column : {"auto_key_session_id", "auto_key_init_pending", "auto_key_peer_heard_ms",
                             "restart_pending", "key_scope", "thread_kem_pk_b64", "psk_fingerprint"}) {
    Exec(db, std::string("ALTER TABLE chat_targets DROP COLUMN ") + column + ";");
  }
  Exec(db, "DROP TABLE device_sessions;");
  CloseDb();
  SetProfileBelowTheFloor();

  ExpectResetKeeping({{PeerSessionKey{"account", "account:ann", CryptoChannel::E2ePublic, ""}, 7}});
}

TEST_F(SqliteMigrationsTest, BelowTheFloorAFileWithoutSessionTablesResetsCleanly) {
  WriteProfileWithSessions();
  sqlite3* db = Db(ProfileDb());
  Exec(db, "DROP TABLE chat_targets;");
  Exec(db, "DROP TABLE device_sessions;");
  CloseDb();
  SetProfileBelowTheFloor();

  ExpectResetKeeping({});
}

// A reset below the floor whose profile.db stayed (or an app stopped between the reset mark and the removal): the
// next start finishes it from the mark, and keeps the public sessions the old file holds.
TEST_F(SqliteMigrationsTest, AResetFinishedFromItsMarkKeepsThePublicSessionsBelowTheFloor) {
  WriteProfileWithSessions();
  SetProfileBelowTheFloor();
  NoteChatStoreReset(data_dir_.string(), "profile.db"); // as the reset below the floor says it
  std::ofstream(SqliteChatStoreResetMark(data_dir_.string())) << "";

  const PeerSessionKey account{"account", "account:ann", CryptoChannel::E2ePublic, ""};
  const PeerSessionKey device{"account", "account:ann", CryptoChannel::E2ePublic, "QmAnnPhone"};
  ExpectResetKeeping({{account, 7}, {device, 3}});
  EXPECT_FALSE(platform::test_files::Exists(SqliteChatStoreResetMark(data_dir_.string())));
}

// Reset chats stopped between its mark and the removal, at today's schema: the next start keeps the public sessions.
TEST_F(SqliteMigrationsTest, AResetFinishedFromItsMarkKeepsThePublicSessions) {
  WriteProfileWithSessions();
  std::ofstream(SqliteChatStoreResetMark(data_dir_.string())) << "";
  NoteChatStoreReset(data_dir_.string(), "profile.db"); // ExpectResetKeeping takes the notice

  const PeerSessionKey account{"account", "account:ann", CryptoChannel::E2ePublic, ""};
  const PeerSessionKey device{"account", "account:ann", CryptoChannel::E2ePublic, "QmAnnPhone"};
  ExpectResetKeeping({{account, 7}, {device, 3}});
}

// A reset whose mark cannot be taken (here a folder with a file in it) keeps the store shut; the next start finishes it
// from the new catalog, which already holds the kept public sessions.
TEST_F(SqliteMigrationsTest, AResetFinishedFromAMarkThatStaysKeepsThePublicSessionsBelowTheFloor) {
  WriteProfileWithSessions();
  SetProfileBelowTheFloor();
  NoteChatStoreReset(data_dir_.string(), "profile.db"); // as the reset below the floor says it
  const std::filesystem::path mark = SqliteChatStoreResetMark(data_dir_.string());
  platform::test_files::Touch(mark / "in the way");
  {
    SqliteThreadStore store(data_dir_.string());
    EXPECT_TRUE(store.SetDek(TestDek())) << "the unlock goes on";
    EXPECT_FALSE(store.ListThreads()) << "the chat store stays shut while the mark stays";
  }
  std::filesystem::remove(mark / "in the way");

  const PeerSessionKey account{"account", "account:ann", CryptoChannel::E2ePublic, ""};
  const PeerSessionKey device{"account", "account:ann", CryptoChannel::E2ePublic, "QmAnnPhone"};
  ExpectResetKeeping({{account, 7}, {device, 3}});
  EXPECT_FALSE(platform::test_files::Exists(mark));
}

TEST_F(SqliteMigrationsTest, AResetFinishedFromAMarkThatStaysKeepsThePublicSessions) {
  WriteProfileWithSessions();
  NoteChatStoreReset(data_dir_.string(), "profile.db"); // ExpectResetKeeping takes the notice
  const std::filesystem::path mark = SqliteChatStoreResetMark(data_dir_.string());
  platform::test_files::Touch(mark / "in the way");
  {
    SqliteThreadStore store(data_dir_.string());
    EXPECT_TRUE(store.SetDek(TestDek())) << "the unlock goes on";
    EXPECT_FALSE(store.ListThreads()) << "the chat store stays shut while the mark stays";
  }
  std::filesystem::remove(mark / "in the way");

  const PeerSessionKey account{"account", "account:ann", CryptoChannel::E2ePublic, ""};
  const PeerSessionKey device{"account", "account:ann", CryptoChannel::E2ePublic, "QmAnnPhone"};
  ExpectResetKeeping({{account, 7}, {device, 3}});
  EXPECT_FALSE(platform::test_files::Exists(mark));
}

// The reset takes every file it can: one that is refused (a file another program holds open) leaves only itself.
TEST_F(SqliteMigrationsTest, BelowTheFloorAFileThatCannotBeRemovedLeavesOnlyItself) {
  WriteProfileWithAChat();
  const std::filesystem::path chat = SqliteThreadDir(data_dir_.string(), "thread-kept");
  platform::test_files::Touch(chat / "blobs_view" / "a.jpg");
  platform::test_files::RefusedFile refused(chat / "blobs_view" / "held" / "b.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";
  SetProfileBelowTheFloor();

  {
    SqliteThreadStore store(data_dir_.string());
    EXPECT_TRUE(store.SetDek(TestDek())) << "the unlock goes on; the log says files stayed";
  }
  EXPECT_FALSE(std::filesystem::exists(SqliteThreadDbFile(data_dir_.string(), "thread-kept")));
  EXPECT_FALSE(std::filesystem::exists(chat / "blobs_view" / "a.jpg"));
  EXPECT_TRUE(std::filesystem::exists(chat / "blobs_view" / "held" / "b.jpg"));
}

// A file that stays does not stop the reset below the floor: the public sessions it keeps are kept, and the person is
// told the chats were reset.
TEST_F(SqliteMigrationsTest, BelowTheFloorAFileThatStaysCostsNoPublicSession) {
  WriteProfileWithSessions();
  const std::filesystem::path chat = SqliteThreadDir(data_dir_.string(), "thread-kept");
  {
    platform::test_files::RefusedFile refused(chat / "blobs_view" / "held" / "b.jpg");
    ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";
    SetProfileBelowTheFloor();
    SqliteThreadStore store(data_dir_.string());
    ASSERT_TRUE(store.SetDek(TestDek()));
  }
  OpenStore(); // the next start
  auto sessions = Sessions().List();
  ASSERT_TRUE(sessions);
  EXPECT_EQ(sessions->size(), 2u);
  EXPECT_TRUE(TakeChatStoreResetNotice(data_dir_.string())) << "the person is told";
}

// Me → Storage → Reset chats removes the chat store through RemoveChatStoreFiles once its stores are closed: a file
// that is refused leaves only itself, profile.db and every other chat's files go.
TEST_F(SqliteMigrationsTest, ResetChatsTakesEveryFileItCanWhenOneIsRefused) {
  WriteProfileWithAChat();
  CloseStore();
  const std::filesystem::path chat = SqliteThreadDir(data_dir_.string(), "thread-kept");
  // Enough files that some are read after the refused one, whatever order the folders are read in.
  std::vector<std::filesystem::path> views;
  for (int i = 0; i < 16; ++i) {
    views.push_back(chat / "blobs_view" / ("v" + std::to_string(i) + ".jpg"));
    platform::test_files::Touch(views.back());
  }
  platform::test_files::RefusedFile refused(chat / "blobs_view" / "held" / "b.jpg");
  ASSERT_TRUE(refused.Holds()) << "the refusal this test is about is not made on this machine";

  EXPECT_EQ(RemoveChatStoreFiles(data_dir_.string()), 1u);
  EXPECT_FALSE(std::filesystem::exists(ProfileDb()));
  EXPECT_FALSE(std::filesystem::exists(SqliteThreadDbFile(data_dir_.string(), "thread-kept")));
  for (const std::filesystem::path& view : views) {
    EXPECT_FALSE(std::filesystem::exists(view)) << view;
  }
  EXPECT_TRUE(std::filesystem::exists(chat / "blobs_view" / "held" / "b.jpg"));
}

TEST_F(SqliteMigrationsTest, ANewerDatabaseIsRefusedAndLeftAlone) {
  WriteProfileWithAChat();
  Exec(Db(ProfileDb()), "PRAGMA user_version = " + std::to_string(kSqliteThreadProfileUserVersion + 1) + ";");
  CloseDb();

  SqliteThreadStore& store = OpenStore();
  auto threads = store.ListThreads();
  ASSERT_FALSE(threads);
  EXPECT_NE(threads.error().message.find("Incompatible profile.db"), std::string::npos) << threads.error().message;
  CloseStore();
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion + 1);
  EXPECT_TRUE(std::filesystem::exists(SqliteThreadDbFile(data_dir_.string(), "thread-kept"))) << "nothing reset";
}

TEST_F(SqliteMigrationsTest, AThreadDbBelowItsFloorLosesItsMessagesNotItsChat) {
  WriteProfileWithAChat();
  const std::string thread_db = SqliteThreadDbFile(data_dir_.string(), "thread-kept");
  Exec(Db(thread_db), "PRAGMA user_version = " + std::to_string(kSqliteThreadFloorVersion - 1) + ";");
  CloseDb();

  SqliteThreadStore& store = OpenStore();
  auto page = store.GetMessagesPage("thread-kept", std::nullopt, 10);
  ASSERT_TRUE(page) << page.error().message;
  EXPECT_TRUE(page->empty());
  auto threads = store.ListThreads();
  ASSERT_TRUE(threads);
  EXPECT_EQ(threads->size(), 1u) << "the chat stays in the catalog";
  CloseStore();
  EXPECT_EQ(Version(thread_db), kSqliteThreadUserVersion);
  EXPECT_TRUE(TakeChatStoreResetNotice(data_dir_.string()));
}

// thread.db 4 → 5 adds `messages.relays` (the relays that carried a message): a version-4 chat keeps its rows, each
// with no relay, and takes relays from then on.
TEST_F(SqliteMigrationsTest, AVersion4ThreadDbKeepsItsMessagesAndGainsTheirRelays) {
  WriteProfileWithAChat();
  const std::string thread_db = SqliteThreadDbFile(data_dir_.string(), "thread-kept");
  Exec(Db(thread_db),
       "ALTER TABLE messages DROP COLUMN relays; ALTER TABLE messages DROP COLUMN received_at; "
       "PRAGMA user_version = 4;"); // version 4's shape
  EXPECT_FALSE(*SqliteColumnExists(db_, "messages", "relays"));
  CloseDb();

  SqliteThreadStore& store = OpenStore();
  auto row = store.GetMessage("thread-kept", "msg-kept");
  ASSERT_TRUE(row) << row.error().message;
  ASSERT_TRUE(row->has_value());
  EXPECT_EQ((*row)->text, "still here");
  EXPECT_TRUE((*row)->relays.empty());
  auto added = store.AddMessageRelay("thread-kept", "msg-kept", "node-relay:0a0b");
  ASSERT_TRUE(added) << added.error().message;
  EXPECT_TRUE(*added);
  CloseStore();
  EXPECT_EQ(Version(thread_db), kSqliteThreadUserVersion);
  EXPECT_TRUE(*SqliteColumnExists(Db(thread_db), "messages", "relays"));
  CloseDb();
  EXPECT_FALSE(std::filesystem::exists(thread_db + ".pre-migration"));
  EXPECT_FALSE(TakeChatStoreResetNotice(data_dir_.string())) << "nothing reset";
}

// thread.db 5 → 6 adds `messages.received_at`: a version-5 chat keeps its rows, each with none (a row kept from
// before: MessageGotMs gives its timestamp, held to now); a row written after has the time it is given.
TEST_F(SqliteMigrationsTest, AVersion5ThreadDbKeepsItsMessagesWithNoTimeOfReceipt) {
  WriteProfileWithAChat();
  const std::string thread_db = SqliteThreadDbFile(data_dir_.string(), "thread-kept");
  Exec(Db(thread_db), "ALTER TABLE messages DROP COLUMN received_at; PRAGMA user_version = 5;"); // version 5's shape
  CloseDb();

  SqliteThreadStore& store = OpenStore();
  auto row = store.GetMessage("thread-kept", "msg-kept");
  ASSERT_TRUE(row && row->has_value());
  EXPECT_EQ((*row)->text, "still here");
  EXPECT_EQ((*row)->received_at, 0);
  ThreadMessage got;
  got.id = "msg-got";
  got.thread_id = "thread-kept";
  got.sender_contact_id = "account:bob";
  got.text = "got";
  got.timestamp = 8;
  got.received_at = 9;
  ASSERT_TRUE(store.AppendMessage(got));
  EXPECT_EQ(store.GetMessage("thread-kept", "msg-got").value()->received_at, 9);
  CloseStore();
  EXPECT_EQ(Version(thread_db), kSqliteThreadUserVersion);
  EXPECT_FALSE(TakeChatStoreResetNotice(data_dir_.string())) << "nothing reset";
}

// Nothing opens, creates, migrates or resets the chat store before the PIN is entered: the thread store holds
// profile.db shut until it gets the data key, and the stores sharing the file are refused meanwhile.
TEST_F(SqliteMigrationsTest, NothingIsOpenedOrResetBeforeUnlock) {
  WriteProfileWithAChat();
  SetProfileBelowTheFloor();

  store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
  auto locked = store_->ListThreads();
  ASSERT_FALSE(locked);
  SqliteThreadLocalPrefsStore prefs(ProfileDb());
  EXPECT_FALSE(prefs.List()) << "a store on the same file waits for the unlock too";
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileFloorVersion - 1) << "not touched before unlock";
  EXPECT_TRUE(std::filesystem::exists(SqliteThreadDbFile(data_dir_.string(), "thread-kept"))) << "nothing reset";

  ASSERT_TRUE(store_->SetDek(TestDek())) << "the unlock opens the store";
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion) << "reset at unlock";
  EXPECT_TRUE(prefs.List()) << "open once the chat store is";
  EXPECT_TRUE(store_->ListThreads().value().empty());
  CloseStore();
}

// profile.db 9 → 10 adds `call_participants.removal_n` (MC007): a version-9 file keeps its call rows, each with 0.
TEST_F(SqliteMigrationsTest, AVersion9ProfileDbKeepsItsCallRowsAndGainsTheirRemovalCount) {
  WriteProfileWithAChat();
  sqlite3* db = Db(ProfileDb());
  Exec(db,
       "INSERT INTO call_participants (call_id, identity, state) VALUES ('call:kept', 'account:bob', 'removed');"
       "ALTER TABLE call_participants DROP COLUMN removal_n; ALTER TABLE threads DROP COLUMN last_sent_at; "
       "ALTER TABLE chat_targets DROP COLUMN history_floor_seq;"
       "PRAGMA user_version = 9;"); // version 9's shape
  EXPECT_FALSE(*SqliteColumnExists(db, "call_participants", "removal_n"));
  CloseDb();

  OpenStore();
  CloseStore();
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion);
  db = Db(ProfileDb());
  EXPECT_TRUE(*SqliteColumnExists(db, "call_participants", "removal_n"));
  sqlite3_stmt* stmt = nullptr;
  ASSERT_EQ(sqlite3_prepare_v2(db, "SELECT state, removal_n FROM call_participants WHERE call_id = 'call:kept';", -1,
                               &stmt, nullptr),
            SQLITE_OK);
  ASSERT_EQ(sqlite3_step(stmt), SQLITE_ROW) << "the row is kept";
  EXPECT_STREQ(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)), "removed");
  EXPECT_EQ(sqlite3_column_int64(stmt, 1), 0) << "comms counts a removed row stored with 0 as one removal";
  sqlite3_finalize(stmt);
  CloseDb();
}

// profile.db 10 → 11: a chat's `last_sent_at` is kept as its `updated_at`, and a mention's one time (`created_at`,
// the message's) becomes both of its times, the time it came held to now.
TEST_F(SqliteMigrationsTest, AVersion10ProfileDbKeepsItsChatsPlacesAndItsMentions) {
  WriteProfileWithAChat();
  const int64_t ahead = util::NowUnixMs() + 365LL * 24 * 60 * 60 * 1000;
  sqlite3* db = Db(ProfileDb());
  Exec(db,
       "ALTER TABLE threads DROP COLUMN last_sent_at; ALTER TABLE chat_targets DROP COLUMN history_floor_seq;"
       "DROP TABLE IF EXISTS thread_mentions; DROP TABLE IF EXISTS thread_mentions_read;"
       "CREATE TABLE thread_mentions (thread_id TEXT NOT NULL, message_id TEXT NOT NULL, "
       "created_at INTEGER NOT NULL DEFAULT 0, PRIMARY KEY (thread_id, message_id));"
       "CREATE TABLE thread_mentions_read (thread_id TEXT NOT NULL PRIMARY KEY, message_id TEXT NOT NULL, "
       "created_at INTEGER NOT NULL DEFAULT 0);"
       "INSERT INTO thread_mentions VALUES ('thread-kept', 'm-kept', 5);"
       "INSERT INTO thread_mentions_read VALUES ('thread-read', 'm-ahead', " +
           std::to_string(ahead) +
           ");"
           "PRAGMA user_version = 10;"); // version 10's shape
  CloseDb();

  const int64_t before = util::NowUnixMs();
  SqliteThreadStore& store = OpenStore();
  const auto threads = store.ListThreads();
  ASSERT_TRUE(threads && threads->size() == 1u);
  EXPECT_EQ(threads->front().updated_at, 7);
  EXPECT_EQ(threads->front().last_sent_at, 7);
  SqliteThreadMentionsStore mentions(ProfileDb());
  EXPECT_EQ(mentions.Oldest("thread-kept").value(), std::optional<std::string>("m-kept"));
  const auto latest = mentions.Latest().value();
  ASSERT_TRUE(latest);
  EXPECT_EQ(latest->message_id, "m-ahead") << "got last: held to now";
  EXPECT_EQ(latest->sent_at, ahead);
  EXPECT_GE(latest->received_at, before);
  EXPECT_LE(latest->received_at, util::NowUnixMs());
  ASSERT_TRUE(mentions.MarkThreadRead("thread-kept"));
  CloseStore();
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion);
  EXPECT_FALSE(TakeChatStoreResetNotice(data_dir_.string())) << "nothing reset";
}

// profile.db 11 → 12 adds `chat_targets.history_floor_seq` (IThreadSync::GetPeerSyncState): a version-11 file keeps
// its sessions, each private chat's target with no floor.
TEST_F(SqliteMigrationsTest, AVersion11ProfileDbKeepsItsSessionsAndGainsTheirFloor) {
  WriteProfileWithSessions();
  sqlite3* db = Db(ProfileDb());
  Exec(db, "ALTER TABLE chat_targets DROP COLUMN history_floor_seq; PRAGMA user_version = 11;"); // version 11's shape
  EXPECT_FALSE(*SqliteColumnExists(db, "chat_targets", "history_floor_seq"));
  CloseDb();

  OpenStore();
  EXPECT_EQ(Sessions().List().value().size(), 4u) << "the sessions are kept";
  sessions_.reset();
  CloseStore();
  EXPECT_EQ(Version(ProfileDb()), kSqliteThreadProfileUserVersion);
  db = Db(ProfileDb());
  EXPECT_TRUE(*SqliteColumnExists(db, "chat_targets", "history_floor_seq"));
  sqlite3_stmt* stmt = nullptr;
  ASSERT_EQ(sqlite3_prepare_v2(db,
                               "SELECT session_epoch, history_floor_seq FROM chat_targets WHERE peer_identity_value = "
                               "'account:bob';",
                               -1, &stmt, nullptr),
            SQLITE_OK);
  ASSERT_EQ(sqlite3_step(stmt), SQLITE_ROW) << "the private session's row is kept";
  EXPECT_EQ(sqlite3_column_int64(stmt, 0), 4);
  EXPECT_EQ(sqlite3_column_int64(stmt, 1), 0) << "no floor: nothing was cleared at it";
  sqlite3_finalize(stmt);
  CloseDb();
}

// Release 1 is every store's start (RC017): the floors are its schemas, profile.db 9 and thread.db 4, and no step
// from before it is kept. A later change adds a step above the floor; only a milestone moves the floor.
TEST_F(SqliteMigrationsTest, TheFloorsAreRelease1sSchemas) {
  EXPECT_EQ(ProfileDbLadder().floor, 9) << "the signed-format cutover (SIGNED_FORMATS) moved it";
  EXPECT_EQ(ThreadDbLadder().floor, 4);
  EXPECT_GE(ProfileDbLadder().current, ProfileDbLadder().floor);
  EXPECT_GE(ThreadDbLadder().current, ThreadDbLadder().floor);
}

TEST_F(SqliteMigrationsTest, AFreshProfileCreatesNothingBeforeUnlock) {
  store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
  EXPECT_FALSE(store_->ListThreads());
  EXPECT_FALSE(std::filesystem::exists(ProfileDb())) << "no file before unlock";
  ASSERT_TRUE(store_->SetDek(TestDek()));
  EXPECT_TRUE(std::filesystem::exists(ProfileDb()));
  EXPECT_TRUE(store_->ListThreads());
}

// A chat store newer than this build does not fail the unlock: it stays shut and says why, so the app can offer a
// recovery; a reset (the chat store removed, a new store opened) continues as on a fresh profile.
TEST_F(SqliteMigrationsTest, ANewerStoreStaysShutAndSaysWhyThenAResetOpensAFreshOne) {
  WriteProfileWithAChat();
  Exec(Db(ProfileDb()), "PRAGMA user_version = " + std::to_string(kSqliteThreadProfileUserVersion + 1) + ";");
  CloseDb();

  store_ = std::make_unique<SqliteThreadStore>(data_dir_.string());
  ASSERT_TRUE(store_->SetDek(TestDek())) << "the unlock itself goes through";
  auto failure = chat_store_gate::OpenFailure(ProfileDb());
  ASSERT_TRUE(failure.has_value());
  EXPECT_EQ(failure->problem, ChatStoreProblem::Newer);
  EXPECT_FALSE(store_->ListThreads());
  SqliteThreadLocalPrefsStore prefs(ProfileDb());
  EXPECT_FALSE(prefs.List()) << "the stores sharing the file are refused too";

  // Reset chats: the hub's stores go, the chat store is removed, new stores open at the unlock.
  store_.reset();
  std::filesystem::remove_all(SqliteThreadsRoot(data_dir_.string()));
  SqliteThreadStore& fresh = OpenStore();
  EXPECT_FALSE(chat_store_gate::OpenFailure(ProfileDb()).has_value());
  auto threads = fresh.ListThreads();
  ASSERT_TRUE(threads) << threads.error().message;
  EXPECT_TRUE(threads->empty());
  EXPECT_TRUE(prefs.List());
}

// The runner itself, on a ladder of its own: a step that fails leaves the database as it was — the steps before it
// undone too, at its old version — and the backup copy gone.
TEST_F(SqliteMigrationsTest, AFailedStepRestoresTheBackupAtTheOldVersion) {
  const std::string path = (data_dir_ / "ladder.db").string();
  sqlite3* db = Db(path);
  Exec(db, "PRAGMA journal_mode=WAL;");
  Exec(db, "CREATE TABLE kept (v TEXT); INSERT INTO kept VALUES ('row'); PRAGMA user_version = 1;");
  int ran = 0;
  const ByteVector* seen_dek = nullptr;
  const ByteVector dek = TestDek();
  SqliteSchemaLadder ladder{
      "ladder.db",
      1,
      3,
      [](const SqliteMigrationContext&) { return Roe<void>(); },
      {
          {1,
           [&ran, &seen_dek](const SqliteMigrationContext& c) -> Roe<void> {
             ++ran;
             seen_dek = c.dek;
             return sqlite3_exec(c.db, "CREATE TABLE added (v TEXT); DELETE FROM kept;", nullptr, nullptr, nullptr) ==
                            SQLITE_OK
                        ? Roe<void>()
                        : Roe<void>(Error("step 1"));
           }},
          {2, [](const SqliteMigrationContext&) -> Roe<void> { return Error("step 2 fails"); }},
      },
  };
  auto outcome = RunSqliteLadder(db, path, ladder, &dek);
  ASSERT_FALSE(outcome);
  EXPECT_EQ(seen_dek, &dek) << "a step gets the profile's data key (it runs after unlock)";
  EXPECT_NE(outcome.error().message.find("left at schema 1"), std::string::npos) << outcome.error().message;
  EXPECT_EQ(ran, 1);
  auto version = SqliteUserVersion(db);
  ASSERT_TRUE(version);
  EXPECT_EQ(*version, 1);
  EXPECT_FALSE(*SqliteTableExists(db, "added")) << "the first step's change is undone with it";
  sqlite3_stmt* stmt = nullptr;
  ASSERT_EQ(sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM kept;", -1, &stmt, nullptr), SQLITE_OK);
  ASSERT_EQ(sqlite3_step(stmt), SQLITE_ROW);
  EXPECT_EQ(sqlite3_column_int(stmt, 0), 1) << "the row the first step deleted is back";
  sqlite3_finalize(stmt);
  EXPECT_FALSE(std::filesystem::exists(path + ".pre-migration"));

  // The same ladder with its second step fixed runs both once, and again nothing.
  ladder.steps[1].apply = [](const SqliteMigrationContext&) { return Roe<void>(); };
  auto fixed = RunSqliteLadder(db, path, ladder);
  ASSERT_TRUE(fixed) << fixed.error().message;
  EXPECT_EQ(*fixed, SqliteLadderOutcome::Migrated);
  auto again = RunSqliteLadder(db, path, ladder);
  ASSERT_TRUE(again);
  EXPECT_EQ(*again, SqliteLadderOutcome::Current);
  EXPECT_EQ(ran, 2);
  CloseDb();
}

TEST_F(SqliteMigrationsTest, ALadderWithAMissingStepIsRefused) {
  sqlite3* db = Db((data_dir_ / "gap.db").string());
  SqliteSchemaLadder ladder{"gap.db",
                            1,
                            3,
                            [](const SqliteMigrationContext&) { return Roe<void>(); },
                            {{1, [](const SqliteMigrationContext&) { return Roe<void>(); }}}};
  EXPECT_FALSE(RunSqliteLadder(db, (data_dir_ / "gap.db").string(), ladder));
  CloseDb();
}

// Which ladder outcomes leave the chat store needing a recovery (the app's start-up screen): only Newer and a failed
// migration; created, current, migrated and a reset below the floor open it.
TEST(ChatStoreProblemTest, OnlyANewerStoreOrAFailedUpgradeNeedsARecovery) {
  for (const SqliteLadderOutcome opened : {SqliteLadderOutcome::Created, SqliteLadderOutcome::Current,
                                           SqliteLadderOutcome::Migrated, SqliteLadderOutcome::BelowFloor}) {
    EXPECT_FALSE(ChatStoreProblemFor(opened).has_value()) << static_cast<int>(opened);
  }
  EXPECT_EQ(ChatStoreProblemFor(SqliteLadderOutcome::Newer), ChatStoreProblem::Newer);
  EXPECT_EQ(ChatStoreProblemFor(Roe<SqliteLadderOutcome>(Error("step failed"))), ChatStoreProblem::NotUpgraded);
}

} // namespace
} // namespace pp::dude::storage
