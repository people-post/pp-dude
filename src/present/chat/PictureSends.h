#pragma once

#include "product/MessagingParts.h"
#include "common/Module.h"
#include "messaging/hub/ConversationsFacade.h"
#include "present/AttachIntake.h"
#include "present/PictureSendQueue.h"
#include "present/chat/AttachmentSends.h"
#include "present/chat/PictureSendController.h"
#include "present/types/Names.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::present {

/** What the pictures of one pick and their send-preview page need from the chat screen (ChatController). UI thread. */
class PictureSendsHost {
public:
  virtual ~PictureSendsHost() = default;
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
  /** The composer's locks follow the slot the queue holds. */
  virtual void SyncComposerInputState() = 0;
  virtual void SendsScrollToLatest() = 0;
  /** The chat list's rows (a text sent to the queue's chat). */
  virtual void SyncShellSessions() = 0;
  /** B236: `thread_id` sends nothing for now; the pill says why. True = refused. */
  virtual bool SendRefusedWhileHeld(const std::string& thread_id) = 0;
  /** `thread_id` is an AI conversation (its pictures go to the assistant, not to a peer). */
  virtual bool IsAiThread(const std::string& thread_id) const = 0;
  /** The chat title the header shows for `thread_id`; empty when unknown. */
  virtual std::string ThreadTitleFor(const std::string& thread_id) = 0;
  /** The page's pictures leave video memory once they are no longer drawn. */
  virtual void QueueTextureRelease(std::vector<std::string> srcs) = 0;
  virtual void PicturesToast(const std::string& text) = 0;
  /** The queue's text goes back into `thread_id`'s draft (appended). */
  virtual void PicturesPutTextBack(const std::string& thread_id, const std::string& text) = 0;
  /** A picture to the assistant of `thread_id` (`done` hears whether it went). */
  virtual void PicturesSendAi(const std::string& thread_id, const std::string& path, const std::string& caption,
                              std::function<void(bool)> done) = 0;
  /** The assistant's page: Send waits while the assistant answers. */
  virtual bool PicturesMayStartAi(const std::string& thread_id) = 0;
};

/**
 * The pictures (and files) of one pick, sent one at a time (PictureSendQueue, DEV/PLAN-picture-send-preview.md), and
 * their send-preview page (PictureSendController): the queue holds the attachment slot between its items and sends each
 * through AttachmentSends; the library's several-photo pick fills it as the copies arrive; the bottom pill says how far
 * it is. Owns the queue, the page, the photo batch and the pill.
 *
 * UI thread.
 */
class PictureSends : public Module {
public:
  /** `sends`: the attachment slot each item goes through. */
  PictureSends(PictureSendsHost& host, AttachmentSends& sends);

  PictureSendController& Page() { return page_; }
  const PictureSendController& Page() const { return page_; }
  /** The page's model, with this part as its host (once, at setup). */
  bool RegisterModel(ui::Context* context);
  /** A queue has started and not ended (its gaps and pace waits included): it holds the slot. */
  bool Active() const { return queue_ && queue_->Active(); }
  /** AttachIntake's last step: the queue and the page for `items` in `thread_id`; false when the page could not open. */
  bool OpenAttachItems(const std::string& thread_id, std::vector<AttachPlannedItem> items);
  /** The iPhone library's several-photo pick `pick_serial` of `thread_id` starts (no picture yet). */
  void BeginPhotoBatch(uint64_t pick_serial, const std::string& thread_id, uint64_t session);
  /** The system picker has finished: the preview page's first picture is timed from now. */
  void StartPickerClock();
  /** One picture of a several-photo pick arrived from the library (`path` empty: it could not be copied). */
  void OnPhotoBatchItem(uint64_t pick_serial, size_t index, size_t total, std::string path);
  /** The library has handed over every picture of the pick (or none: it was cancelled). */
  void OnPhotoBatchDone(uint64_t pick_serial);
  /** `thread_id` was deleted: its queue goes and the page closes, never revived in its draft. */
  void OnChatDeleted(const std::string& thread_id);
  /** The vault locked: the queue's rest is released, the text dropped; an item in flight still reports its end. */
  void OnLocked();
  /** Sign-out or teardown: the page closes; the queue's rest is released, its text dropped. */
  void ForgetAll();

private:
  /**
   * A queue for the pictures of one pick in `thread_id` (DEV/PLAN-picture-send-preview.md), wired to
   * AttachmentSends::StartAttachmentUpload, the drafts, the clock and the pills; null when one is still there or messaging is down.
   */
  PictureSendQueue* BeginPictureQueue(const std::string& thread_id);
  /** The queue's ports: everything it asks for, for queue `serial` only (a late call for an older one does nothing). */
  PictureSendPorts MakePictureSendPorts(uint64_t serial);
  /** After any call into the queue: the composer follows the slot, and a queue with nothing left to happen goes. */
  void SettlePictureQueue();
  /** What the picture preview page needs from this screen (its queue, files, textures, words). */
  PictureSendHost MakePictureSendHost();
  /** The bottom pill follows the queue: "Sending 3 of 9" while it runs. */
  void ShowPictureProgress();
  /** How the queue ended: the pill's last word, and the metrics line. */
  void OnPictureQueueDone(const PictureSendReport& report);

  PictureSendsHost& host_;
  AttachmentSends& sends_;
  /** The pictures of one pick being chosen or sent one at a time (none most of the time); see BeginPictureQueue. */
  std::unique_ptr<PictureSendQueue> queue_;
  /** Names the current queue: an item's late end or a late tick for an older one is told apart. */
  uint64_t queue_serial_ = 0;
  /** The preview page of the pictures picked together. */
  PictureSendController page_;
  /** The several-photo pick being copied out of the library (iPhone / iPad); none otherwise. */
  struct PhotoBatch {
    uint64_t pick_serial = 0;
    std::string thread_id;
    uint64_t session = 0;
    /** The queue made for it (0: none yet). */
    uint64_t queue_serial = 0;
    size_t seen = 0;
  };
  /** When the system picker finished (the preview page's first picture is timed from here); 0: not timing. */
  int64_t picker_done_ms_ = 0;
  std::optional<PhotoBatch> photo_batch_;
  /** The progress pill's last text, and the time spent waiting out the send pace (the batch metric). */
  std::string progress_text_;
  bool paced_ = false;
  int64_t pace_since_ms_ = 0;
  int64_t wait_ms_ = 0;
  /** Held by every later task of this part: a task that outlives it does nothing. */
  std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

} // namespace pp::dude::present
