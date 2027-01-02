#pragma once

#include "storage/SqliteThreadDb.h"

#include "core/crypto/CryptoTypes.h"
#include "core/crypto/IDekConsumer.h"
#include "common/Module.h"
#include "conversation/types/IThreadStore.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "storage/types/Names.h"

struct sqlite3;
struct sqlite3_stmt;

namespace pp::dude::storage {

/**
 * IThreadStore on SQLite — catalog / transcript / memory / sync over SqliteThreadDb (D028/D044/D102).
 * Connection cache + DEK live on SqliteThreadDb; this type owns row bind/query and product APIs.
 */
class SqliteThreadStore : public Module, public IThreadStore, public IDekConsumer {
public:
  explicit SqliteThreadStore(std::string data_dir);
  ~SqliteThreadStore() override = default;

  Roe<void> SetDek(ByteVector dek) override;
  void ClearDek() override;

  Roe<std::vector<Thread>> ListThreads() const override;
  Roe<std::optional<Thread>> GetThread(const std::string& thread_id) const override;
  Roe<Thread> UpsertThread(const Thread& thread) override;
  Roe<std::vector<ThreadMessage>> GetMessages(const std::string& thread_id) const override;
  Roe<std::vector<ThreadMessage>> GetMessagesPage(const std::string& thread_id,
                                                  std::optional<int64_t> before_display_order,
                                                  size_t limit) const override;
  Roe<std::vector<ThreadMessage>> GetMessagesForContext(const std::string& thread_id,
                                                        const ContextBudget& budget) const override;
  Roe<std::optional<ConversationSummary>> GetThreadMemory(const std::string& thread_id) const override;
  Roe<void> SetThreadMemory(const std::string& thread_id, const ConversationSummary& summary) override;
  Roe<void> ClearThreadMemory(const std::string& thread_id) override;
  Roe<int64_t> CountContextEligibleMessagesAfter(const std::string& thread_id,
                                                 int64_t after_display_order) const override;
  Roe<int64_t> CountAnnotationsForTarget(const std::string& thread_id,
                                         const std::string& target_message_id) const override;
  Roe<std::vector<ThreadMessage>> GetContextEligibleMessagesAfter(const std::string& thread_id,
                                                                  int64_t after_display_order) const override;
  Roe<ThreadMessage> AppendMessage(const ThreadMessage& message) override;
  Roe<ThreadMessage> UpsertMessage(const ThreadMessage& message) override;
  Roe<ThreadMessage> InsertMessageBefore(const ThreadMessage& message, const std::string& next_id) override;
  Roe<bool> UpdateMessage(const ThreadMessage& message) override;
  /** One statement on the two columns: the row's content is neither read nor written. */
  Roe<bool> UpdateMessageDelivery(const std::string& thread_id, const std::string& message_id, MessageDelivery delivery,
                                  std::optional<MessageTransport> transport, bool unless_delivered) override;
  /** One statement on `relays`: the key appended unless the row holds it already; the content is not read. */
  Roe<bool> AddMessageRelay(const std::string& thread_id, const std::string& message_id,
                            const std::string& relay_key) override;
  Roe<std::optional<ThreadMessage>> GetMessage(const std::string& thread_id,
                                               const std::string& message_id) const override;
  Roe<std::vector<ThreadMessage>> GetMessagesByGeneration(const std::string& thread_id,
                                                          const std::vector<std::string>& generations) const override;
  Roe<std::vector<ThreadMessage>> GetAnnotationsForTarget(const std::string& thread_id,
                                                          const std::string& target_message_id) const override;
  Roe<bool> HasMessageId(const std::string& thread_id, const std::string& message_id) const override;
  /** profile.db `removed_message_ids` (DATA_LAYOUT): per sender, pruned kRemovedMessageIdKeepMs after their removal. */
  Roe<bool> WasMessageRemoved(const std::string& sender, const std::string& message_id) const override;
  Roe<void> ClearMessages(const std::string& thread_id, const ClearMessagesOptions& options) override;
  /** A chat with a peer or a group: its rows' ids are remembered first (WasMessageRemoved). */
  Roe<bool> DeleteThread(const std::string& thread_id) override;
  Roe<std::optional<Thread>> FindDirectThread(const DirectChatTarget& target) const override;
  Roe<Thread> FindOrCreateDirectThread(const DirectChatTarget& target, const std::string& participant_contact_id,
                                       const std::string& title) override;
  Roe<std::optional<Thread>> FindGroupThread(const std::string& group_id) const override;
  Roe<Thread> FindOrCreateGroupThread(const std::string& group_id, const std::string& title,
                                      const std::vector<std::string>& participant_contact_ids) override;
  Roe<std::vector<ThreadMessage>> ExportMessagesUpTo(const std::string& thread_id,
                                                     const std::optional<std::string>& max_message_id) const override;
  Roe<uint64_t> AllocateSenderSeq(const std::string& thread_id) override;
  Roe<uint32_t> GetChatTargetSessionEpoch(const std::string& thread_id) const override;
  Roe<std::vector<ThreadMessage>> GetMessagesBySeqRange(const std::string& thread_id,
                                                        const SeqRangeQuery& query) const override;
  /** From the numbers alone (the seq index): no message is read or opened. */
  Roe<uint64_t> LastHeldInTurn(const std::string& thread_id, const SeqRangeQuery& query) const override;
  Roe<PeerSyncState> GetPeerSyncState(const std::string& thread_id, uint32_t session_epoch,
                                      const std::string& sender_device = {}) const override;
  Roe<void> SetPeerSyncState(const std::string& thread_id, uint32_t session_epoch, const PeerSyncState& state,
                             const std::string& sender_device = {}) override;
  Roe<void> CancelOldEpochPending(const std::string& thread_id, uint32_t old_session_epoch) override;
  Roe<bool> RemoveUnsentMessage(const std::string& thread_id, const std::string& message_id) override;
  Roe<void> AdoptChatTargetEpoch(const std::string& thread_id, uint32_t new_session_epoch) override;
  Roe<ThreadMessage> AppendMessageWithPassiveEpochAdopt(const ThreadMessage& message, uint32_t old_session_epoch,
                                                        uint32_t new_session_epoch,
                                                        const PeerSyncState& new_sync_state) override;
  Roe<uint32_t> BumpLocalChatTargetEpoch(const std::string& thread_id) override;
  Roe<void> ReconcileOutbox() override;
  Roe<std::vector<std::pair<std::string, std::string>>> ListPendingOutbox() const override;
  void Flush() override;

  std::string ProfileDbPath() const;
  /** Opens profile.db: creates it, or brings an older one to the current schema. */
  Roe<void> Open() const;

private:
  /** `next_id` set (InsertMessageBefore): the message takes that row's place, which with every later one moves by one. */
  Roe<ThreadMessage> AppendMessageImpl(const ThreadMessage& message, bool upsert, const std::string& next_id = {});
  /** Under profile_mutex, in the chat's write: rows at or after `display_order` move by one; a summary there goes. */
  Roe<void> MakePlaceUnlocked(sqlite3* thread_db, const std::string& thread_id, int64_t display_order) const;
  Roe<ThreadMessage> ReadMessageRow(const std::string& thread_id, sqlite3_stmt* stmt) const;
  /** The chat's messages still to go out (delivery Pending, relay-visible), oldest first: ReconcileOutbox. */
  Roe<std::vector<ThreadMessage>> PendingRelayVisibleMessages(const std::string& thread_id) const;
  Roe<ByteVector> EncryptMessageContent(const std::string& thread_id, const ThreadMessage& message) const;
  Roe<std::optional<ByteVector>> EncryptPreviewBlob(const std::string& thread_id, const std::string& preview) const;
  Roe<std::string> DecryptPreviewBlob(const std::string& thread_id, const void* blob, int blob_size) const;
  Roe<int64_t> NextDisplayOrder(sqlite3* thread_db) const;
  /** `in_place`: a message put before a later one (InsertMessageBefore) moves only a chat not listed yet. */
  Roe<void> UpdateThreadCatalogFromMessage(const ThreadMessage& message, bool increment_unread,
                                           bool in_place = false) const;
  Roe<void> BindMessageInsert(sqlite3_stmt* stmt, const std::string& thread_id, const ThreadMessage& message,
                              const ByteVector& content_enc) const;
  Roe<void> BindMessageUpdate(sqlite3_stmt* stmt, const std::string& thread_id, const ThreadMessage& message,
                              const ByteVector& content_enc) const;
  Roe<std::vector<ThreadMessage>> QueryMessages(const std::string& thread_id, const char* sql,
                                                std::optional<int64_t> before_display_order, size_t limit) const;
  Roe<void> UpsertChatTarget(const DirectChatTarget& target, const std::string& participant_contact_id,
                             const std::string& local_thread_id) const;
  Roe<void> ClearChatTargetThreadLink(const std::string& thread_id) const;
  void ClearChatTargetThreadLinkUnlocked(const std::string& thread_id) const;
  Roe<void> UpsertOutboxRow(const std::string& message_id, const std::string& thread_id) const;
  Roe<void> RemoveOutboxRow(const std::string& message_id) const;
  Roe<Thread> ReadThreadRow(sqlite3_stmt* stmt) const;
  Roe<DirectChatTarget> DirectTargetForThread(const Thread& thread) const;
  Roe<void> EnsurePeerSyncState(const std::string& thread_id, const DirectChatTarget& target,
                                uint32_t session_epoch) const;
  Roe<void> CancelOldEpochPendingUnlocked(sqlite3* thread_db, const std::string& thread_id,
                                          uint32_t old_session_epoch) const;
  Roe<void> AdoptChatTargetEpochUnlocked(const std::string& thread_id, uint32_t new_session_epoch) const;
  Roe<void> UpsertPeerSyncStateUnlocked(sqlite3* thread_db, const DirectChatTarget& target, uint32_t session_epoch,
                                        const PeerSyncState& state) const;
  /** A private chat's floor (`chat_targets.history_floor_seq`) and the epoch of the target it is at. */
  struct PrivateFloor {
    uint32_t session_epoch = 0;
    uint64_t floor = 0;
  };
  /**
   * Under profile_mutex: the floor of `thread`'s target. Empty for any chat but a private one (ThreadKind::Direct,
   * ThreadChannel::E2e), or one with no target row.
   */
  Roe<std::optional<PrivateFloor>> PrivateFloorUnlocked(const Thread& thread) const;
  /** Under profile_mutex: the target's floor at `session_epoch` rises to `floor`; a lower one is passed over. */
  Roe<void> RaisePrivateFloorUnlocked(const Thread& thread, uint32_t session_epoch, uint64_t floor) const;
  /**
   * Under profile_mutex: the floor raised to the highest number seen of the peer at its epoch — the floor there is,
   * each receive state's (every device's), and each of the peer's rows — before the rows go (ClearMessages,
   * DeleteThread). What it was raised to; empty for any chat but a private one.
   */
  Roe<std::optional<PrivateFloor>> RaisePrivateFloorToSeenUnlocked(const Thread& thread, sqlite3* thread_db) const;
  /**
   * Under profile_mutex: the (sender, id) of `thread`'s rows (every one) go into
   * `removed_message_ids` before the rows go — a chat with a peer or a group; nothing for another (an AI chat). Prunes
   * the ids past kRemovedMessageIdKeepMs.
   */
  Roe<void> RememberRemovedRowsUnlocked(const Thread& thread, sqlite3* thread_db) const;
  /** Under profile_mutex: WasMessageRemoved. */
  bool WasMessageRemovedUnlocked(const std::string& sender, const std::string& message_id) const;

  mutable SqliteThreadDb db_;
};

} // namespace pp::dude::storage
