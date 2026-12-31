#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "core/runtime/BackgroundActivity.h"
#include "messaging/hub/ConversationsFacade.h"
#include "platform/NativeFileDialog.h"
#include "present/AttachmentPicks.h"
#include "present/PendingUpload.h"
#include "present/PictureSendQueue.h"
#include "present/VoiceSendQueue.h"
#include "present/chat/OutgoingAttachmentPrep.h"
#include "present/chat/PendingUploadRows.h"
#include "present/types/Names.h"
#include "view/chat/AttachmentPreparing.h"
#include "view/chat/ChatScreenState.h"
#include "view/chat/DownloadRings.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {

/** What the attachment slot needs from the chat screen (ChatController). UI thread. */
class AttachmentSendsHost {
public:
  virtual ~AttachmentSendsHost() = default;
  virtual ConversationsFacade* Facade() const = 0;
  /** The parts of messaging, bound with the facade (one bundle): null while it is. */
  virtual const MessagingParts& Parts() const = 0;
  virtual bool MessagingIsReady() const = 0;
  /** The vault is unlocked now (false under a lock that came after messaging was ready). */
  virtual bool MessagingReady() const = 0;
  /** One up each time messaging is wired or goes away (a result of another session is dropped). */
  virtual uint64_t MessagingSession() const = 0;
  virtual const std::string& ActiveThreadId() const = 0;
  virtual void SyncDisplayFromThread() = 0;
  /** The composer sends to an AI thread: an open AI thread, or Home. */
  virtual bool InAiComposerContext() const = 0;
  /**
   * The one "an attachment is on its way" check (ChatController::AttachmentBusy): preparing, uploading, a picture
   * queue that has started and not ended, or a forward's upload.
   */
  virtual bool SendSlotBusy() const = 0;
  /** B236: `thread_id` sends nothing for now; the pill says why. True = refused. */
  virtual bool SendRefusedWhileHeld(const std::string& thread_id) = 0;
  /** The composer's locks, the microphone and the capture entry follow the slot (it calls RefreshAttachmentHere,
   *  RefreshPickOverlay and PumpVoice back). */
  virtual void SyncComposerInputState() = 0;
  virtual void SendsScrollToLatest() = 0;
  virtual void UpdateSidebarPreview(const std::string& preview_text) = 0;
  /** The picture send-preview page is open (the pick's overlay gives way to it). */
  virtual bool SendsPreviewOpen() const = 0;
  /** The voice bar follows the voice line (a chat at kVoiceSendMaxPerChat greys it). */
  virtual void SendsVoiceRefresh() = 0;
  /** The chat page's root, when there is a document (the bubble's ring is drawn in place); null otherwise. */
  virtual ui::Element* SendsPageRoot() const = 0;
};

/**
 * The attachment slot: one attachment at a time, from its pick (the wait while the system copies it) through
 * preparing and uploading to sent or failed, with the bubbles of the sends in the transcript (PendingUploadRows), the
 * chip above the composer for a staged send that did not finish, and the voice line (VoiceSendQueue: recordings wait
 * for the slot and go one at a time). The only writer of the chat's attachment_* fields and picking_busy(_slow).
 *
 * UI thread.
 */
class AttachmentSends : public Module {
public:
  /** `chat`: the chat screen's state; this writes its attachment fields and reads the rest. */
  AttachmentSends(AttachmentSendsHost& host, ChatScreenState& chat);

  uint64_t ArmPick();
  void ShowPick(uint64_t serial);
  void EndPick(uint64_t serial);
  /**
   * A late result of pick `serial`: the chat it was armed in when it is current and that chat is still open (the only
   * chat it may go to); otherwise none, and its files are released.
   */
  std::optional<std::string> TakePickResult(uint64_t serial, const std::vector<std::string>& files);
  /** The current pick ends now (lock, sign-out, chat deleted, Cancel): preparing ends too, the entries come back. */
  void AbandonPick();
  /** chat_.picking_busy / picking_busy_slow from the pick and the open chat (PickOverlayOf). */
  void RefreshPickOverlay();
  /** The overlay's Cancel: the pick ends; a video waiting for its poster stops sending. */
  void OnCancelPicking();
  /** A pick is armed and not over. */
  bool PickWaiting() const { return picks_.State().serial != 0; }
  bool PickCurrent(uint64_t serial) const { return picks_.IsCurrent(serial); }
  /** The current pick ends without its result (a picture's choice is up). */
  void EndCurrentPick() { picks_.EndCurrent(); }
  /** Deletes a picked / captured file once it is read or given up. */
  void ReleasePick(const std::string& path) { release_pick_(path); }
  /** Tests count the releases. */
  void SetReleasePick(std::function<void(const std::string& path)> release) { release_pick_ = std::move(release); }
  /** A video was accepted and is being copied out by the system (iOS): the chip says "Sending…" until it arrives. */
  void BeginAttachmentPreparing(const std::string& name);
  /** Every way out of that wait (path arrived, nothing came, cancelled, failed) ends it. */
  void EndAttachmentPreparing();
  /** chat_.attachment_here: an attachment is in flight (or failed) in the chat that is open now. */
  void RefreshAttachmentHere();
  /** Show the chip for a staged send of the open thread that did not finish (also after the app was killed). */
  void RefreshPendingAttachmentChip(bool force);
  /**
   * Sends `path` to `to_thread` and only there: the chat a pick was armed in, a recording's own (never whatever
   * chat is open when this runs; empty: nothing is sent). `voice_file`: a voice recording of ours; it is deleted once
   * the send succeeded or is staged for a retry, otherwise it is kept and the chip offers Retry / Discard.
   * `reuse_row`: a voice message from voice_queue_, whose bubble was made when the recording was finished.
   * `on_finished` hears how the send ended exactly once, on every way out (AttachmentSendOnce; empty: nobody asks).
   * `from_picture_queue`: an item of picture_queue_, which holds the attachment slot between its items, so only a send
   * really running refuses it; its file is the queue's (released by the queue, never here), it has no pick, a pace
   * refusal says nothing (the queue tries again), and a failed bubble does not give way to it.
   */
  void StartAttachmentUpload(const std::string& path, OutgoingPickSource source, bool voice_file,
                             const std::string& to_thread, std::optional<PendingUploadKind> bubble = std::nullopt,
                             uint64_t pick_serial = 0, std::function<void(AttachmentSendOutcome)> on_finished = {},
                             bool from_picture_queue = false, const std::string& reuse_row = {});
  /**
   * A finished recording: its bubble goes up at once and its send joins voice_queue_, which sends the recordings one
   * at a time in the order they were made, behind any other attachment in flight. Never refused for being busy.
   */
  void EnqueueVoiceSend(const std::string& path, const std::string& thread_id);
  /** The voice jobs that have not started leave (lock, sign-out, a deleted chat: `thread_id`) and their bubbles are fixed. */
  void DropWaitingVoice(const std::optional<std::string>& thread_id = std::nullopt);
  /**
   * Failed voice bubbles holding their own recording go, rows and files: all of them on the lock (it wipes the
   * recording folder), or `thread_id`'s when that chat is deleted.
   */
  void DropFailedVoiceRecordings(const std::optional<std::string>& thread_id = std::nullopt);
  /**
   * Retry / discard the failed send: a bubble's carries its item id (that item and its own staged copy); the chip's
   * none (the send it shows). The staged ciphertext is what a retry sends again.
   */
  void OnRetryAttachmentSend(const std::string& item_id = {});
  void OnDiscardAttachmentSend(const std::string& item_id = {});
  /** Cancel the send in flight (a bubble's disc carries its id): its upload stops, its staged copy goes, nothing is sent. */
  void OnCancelAttachmentSend(const std::string& item_id = {});
  /** Per frame: a preparing wait that ran too long ends. */
  void ExpirePreparing(std::chrono::steady_clock::time_point now);
  /** A video's bubble waits for its poster (the camera's pick stays up meanwhile). */
  bool VideoWaitsForPoster() const { return !video_bubble_thread_.empty(); }
  /** Lets the next waiting voice message go when the slot is free. */
  void PumpVoice();
  /** The recordings the voice line and the failed bubbles still need (the recording folder's sweep keeps them). */
  std::vector<std::string> VoiceFilesInUse() const;
  /** `thread_id` has kVoiceSendMaxPerChat voice messages out. */
  bool VoiceChatFull(const std::string& thread_id) const;
  const PendingUploadRows& Rows() const { return pending_uploads_; }
  /** The transcript with the bubbles of `thread_id` after it (PendingUploadRows::Render). */
  std::vector<MessageDisplayRow> RenderRows(std::vector<TranscriptRow> entries, TranscriptFacts facts,
                                            const std::optional<MentionRoster>& mentions, const std::string& thread_id,
                                            bool at_tip, const ViaNodeLabel& via_node = {},
                                            const TextFolding& folding = {}, const CardFileFaces& card_files = {}) {
    return pending_uploads_.Render(std::move(entries), std::move(facts), mentions, thread_id, at_tip, via_node, folding,
                                   card_files);
  }
  /** The vault locked: the bubbles' plaintext thumbnails go (`root`: the page, where the drawn ones are dropped). */
  void DropThumbnailsOnLock(ui::Element* root);
  /** `thread_id` was deleted: its pick, its waiting voice messages and its failed recordings go with it. */
  void OnChatDeleted(const std::string& thread_id);
  /** Sign-out or teardown: waiting recordings, the bubbles (their thumbnails), the pick and a video's wait go. */
  void ForgetAll();
  /** The chat panel starts over: no chip, no upload shown. */
  void ResetPanel();

private:
  /** Mirror preparing_ into the chat fields (the one place chat_.attachment_preparing is written). */
  void SyncAttachmentPreparing();
  /**
   * The picture being sent shows as a bubble at the end of its chat (`picture` above; DEV/PLAN-picture-upload-bubble.md):
   * an event's result is taken, and the transcript drawn again when the row changed and its chat is open (`redraw`:
   * false when the caller draws it right after, in the same UI task).
   */
  void ApplyPendingUpload(PendingUploadStep step, bool redraw = true);
  /**
   * `event` applied to the bubble `row_id` (each send carries its own row: several bubbles may show while a picture
   * queue runs, its failed ones kept); nothing when that row is gone. Redrawn as ApplyPendingUpload.
   */
  void ApplyPendingUploadTo(const std::string& row_id, const PendingUploadRows::Event& event, bool redraw = true);
  /** chat_.attachment_in_transcript: the open chat shows that bubble, so the composer's upload card / chip stay hidden. */
  void RefreshAttachmentInTranscript();
  /** A voice recording that could not be sent and was not staged: the chip offers Retry / Discard for the file. */
  void KeepVoiceForRetry(const std::string& path, const std::string& thread_id);
  /**
   * A voice send ended with nothing staged: the bubble `row_id` shows Failed with `path` behind its own Retry / ✕; the
   * bubble goes when the recording is empty or gone or it was cancelled. No bubble: the chip's single Retry.
   */
  void FailVoiceKeepingRecording(const std::string& row_id, const std::string& path, const std::string& thread_id);
  /** A failed voice bubble's Retry when it holds its own recording: a fresh job for that file, at the end of the line. */
  void EnqueueVoiceResend(const std::string& row_id, const std::string& thread_id, const std::string& path);
  /** Which way the voice message just sent went (`voice_send_won_`), for its voice.send line. */
  void NoteVoiceSendWon(const ThreadMessage& sent);
  /** A failed voice bubble's Retry: the row shows uploading again and its resend joins voice_queue_. */
  void EnqueueVoiceRetry(const std::string& row_id, const std::string& thread_id);
  /** The row of a voice job that left the line before it started: a recording's goes, a retry's is Failed again. */
  void SettleLeftVoiceJob(const VoiceSendJob& job);
  /** Resends the staged copy `record_id` (the Retry of a bubble `item_id`, or of the chip: empty); `on_done` once it ends. */
  void StartAttachmentRetry(const std::string& item_id, const std::string& record_id, const std::string& thread_id,
                            std::function<void(bool sent)> on_done = {});
  /** The upload card for a send starting (`name`: the file's name) or ended (empty): bar, badge, picture, ✕. */
  void ResetUploadCard(const std::string& name);
  void ShowFailedAttachment(const std::string& record_id, const std::string& name);
  /** Progress for the chip: the percent line, with a "please stay in PP" hint for a large file. */
  /**
   * `offline_stop`: set when the progress stopped the transfer because the device stayed offline (OfflineHold); the
   * result handler then says "no connection" (the HTTP layer reports a cancelled request).
   */
  std::function<bool(uint64_t done, uint64_t total)> MakeSendProgress(
      std::shared_ptr<std::atomic<bool>> offline_stop = nullptr);

  AttachmentSendsHost& host_;
  ChatScreenState& chat_;
  std::string failed_record_id_;
  /** The sends' bubbles at the end of their chats. */
  PendingUploadRows pending_uploads_;
  uint64_t pending_upload_serial_ = 0;
  /** Voice messages waiting for the attachment slot (always there; empty most of the time). */
  std::unique_ptr<VoiceSendQueue> voice_queue_;
  AttachmentPicks picks_;
  /**
   * A bubble's disc ignores a cancel tap this long after the tap that started or retried it: the retry disc and the
   * cancel disc sit in the same place, and a tap delivered twice (touch and the mouse made from it) must not cancel.
   */
  static constexpr std::chrono::milliseconds kBubbleTapGuard{600};
  std::chrono::steady_clock::time_point bubble_tap_guard_until_{};
  /** The chat whose video bubble waits for its poster (the card stays hidden there); empty when none. */
  std::string video_bubble_thread_;
  /** Set by Cancel on the chip while a send is in flight; a new one for each send. */
  std::shared_ptr<std::atomic<bool>> send_cancel_;
  /** A voice recording waiting for Retry / Discard (nothing was staged), and the chat it is for. */
  std::string failed_voice_path_;
  /** "direct" or "server": the last voice send's winning leg, read once by the voice.send line. */
  std::string voice_send_won_;
  std::string failed_voice_thread_;
  /** Deletes a picked / captured file once it is read or given up; tests swap it to count the releases. */
  std::function<void(const std::string& path)> release_pick_ = [](const std::string& path) { ReleasePickedFile(path); };
  AttachmentPreparing preparing_;
  /** Held while the system copies a picked / captured video, so the copy gets background time on iOS. */
  std::unique_ptr<BackgroundActivity> preparing_activity_;
  std::string pending_chip_thread_;
  /** The chat the attachment in flight (preparing, uploading, or the failed one) belongs to. */
  std::string attachment_thread_;
  /** Held by every later task of this part: a task that outlives it does nothing. */
  std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

} // namespace pp::dude::present
