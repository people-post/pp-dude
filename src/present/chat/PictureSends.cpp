#include "present/chat/PictureSends.h"

#include "common/runtime/AppRuntime.h"
#include "core/base/ImageMetadata.h"
#include "common/Metrics.h"
#include "core/base/PathUtf8.h"
#include "messaging/AttachmentCache.h"
#include "platform/ImageThumbnail.h"
#include "platform/PastedFiles.h"
#include "platform/PlatformOpenFile.h"
#include "present/AiPictureSend.h"
#include "present/ChatPresenter.h"
#include "present/PaymentFeedback.h"
#include "present/chat/AttachDropPaste.h"
#include "present/chat/OutgoingAttachmentPrep.h"
#include "present/chat/ThreadDrafts.h"
#include "view/NameWords.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatDataModel.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <utility>

namespace pp::dude::present {

namespace {

/** Milliseconds of a monotonic clock (the picker's clock, the queue's pace). */
int64_t SteadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

PictureSends::PictureSends(PictureSendsHost& host, AttachmentSends& sends) : host_(host), sends_(sends) {
  redirectLogger("ChatController"); // its lines stay where they were before the queue was its own part
}

bool PictureSends::RegisterModel(ui::Context* context) {
  page_.SetHost(MakePictureSendHost());
  return page_.RegisterModel(context);
}

void PictureSends::BeginPhotoBatch(const uint64_t pick_serial, const std::string& thread_id, const uint64_t session) {
  photo_batch_ = PhotoBatch{.pick_serial = pick_serial, .thread_id = thread_id, .session = session};
  picker_done_ms_ = 0;
}

void PictureSends::StartPickerClock() {
  picker_done_ms_ = SteadyNowMs();
}

void PictureSends::OnChatDeleted(const std::string& thread_id) {
  if (queue_ && queue_->ThreadId() == thread_id) {
    page_.CloseForExit();  // the page goes first, so its close is not a "Back" that would revive the draft
    queue_->ChatDeleted(); // never revived in its draft
    SettlePictureQueue();
  }
}

void PictureSends::OnLocked() {
  if (queue_ && !queue_->Ended()) {
    queue_->Locked(); // the rest is released, the text dropped; an item in flight still reports its end
    SettlePictureQueue();
  }
}

void PictureSends::ForgetAll() {
  page_.CloseForExit();
  if (queue_) {
    queue_->SignedOut(); // the rest released, the text dropped; an item in flight releases its own copy
    queue_.reset();
  }
}

PictureSendQueue* PictureSends::BeginPictureQueue(const std::string& thread_id) {
  if (queue_ || !host_.MessagingIsReady() || !host_.Facade() || thread_id.empty()) {
    return nullptr;
  }
  const uint64_t serial = ++queue_serial_;
  PictureSendPorts ports = MakePictureSendPorts(serial);
  // One decision, tested without the controller (RoutePictureQueue): the AI home and an AI thread send to the
  // assistant, a chat uploads to its people, anything else is refused.
  std::optional<ThreadKind> kind;
  if (thread_id != ThreadDrafts::kHome) {
    if (const auto thread = host_.Facade()->GetThread(thread_id); thread && *thread) {
      kind = (*thread)->kind;
    }
  }
  const auto make_ai_deps = [this, serial]() {
    AiPictureSendDeps deps;
    deps.send = [this](const std::string& thread, const std::string& path, const std::string& caption,
                       std::function<void(bool)> done) {
      host_.PicturesSendAi(thread, path, caption, std::move(done));
    };
    deps.caption = [this]() { return queue_ ? queue_->Text() : std::string(); };
    deps.post_ui = [alive = std::weak_ptr<int>(alive_)](std::function<void()> work) {
      AppRuntime::PostUI([alive, work = std::move(work)]() {
        if (alive.lock()) {
          work();
        }
      });
    };
    deps.queue_current = [this, serial]() { return queue_ && queue_serial_ == serial; };
    deps.finished = [this](const uint64_t id, const AttachmentSendOutcome outcome) {
      queue_->OnItemFinished(id, outcome);
      SettlePictureQueue();
    };
    // Its queue is gone (sign-out, lock): the copy it held is released here, as the peer path does.
    deps.release_gone = [this](const std::string& path, const bool owned) {
      if (owned) {
        ReleasePastedFile(path, AttachDropPaste::PastedDir());
      } else {
        sends_.ReleasePick(path);
      }
    };
    return deps;
  };
  if (!ApplyPictureRoute(ports, thread_id, ThreadDrafts::kHome, kind, make_ai_deps)) {
    return nullptr;
  }
  queue_ =
      std::make_unique<PictureSendQueue>(thread_id, host_.Parts().files->CurrentAttachmentLimits(), std::move(ports));
  return queue_.get();
}

PictureSendPorts PictureSends::MakePictureSendPorts(const uint64_t serial) {
  // Every answer that comes later (an item's end, a tick) checks it is still for queue `serial` on a live controller.
  const auto current = [this, serial, alive = std::weak_ptr<int>(alive_)]() {
    return alive.lock() && queue_ && queue_serial_ == serial;
  };
  PictureSendPorts ports;
  ports.send_item = [this, current](const PictureSendItem& item, const bool original) {
    const uint64_t id = item.id;
    const std::string path = item.path;
    const bool owned = item.owned;
    auto on_finished = [this, id, path, owned, current,
                        alive = std::weak_ptr<int>(alive_)](const AttachmentSendOutcome outcome) {
      // Always a later UI task: never inside StartAttachmentUpload's own callback, which goes on after it.
      AppRuntime::PostUI([this, id, path, owned, current, alive, outcome]() {
        if (!alive.lock()) {
          return;
        }
        if (!current()) {
          // its queue is gone (sign-out, teardown): the copy it held is released here, once
          if (owned) {
            ReleasePastedFile(path, AttachDropPaste::PastedDir());
          } else {
            sends_.ReleasePick(path);
          }
          return;
        }
        queue_->OnItemFinished(id, outcome);
        SettlePictureQueue();
      });
    };
    // A file goes the way a file picked with "attach file" goes (source File, a file bubble); a picture as it is or
    // shrunk; a video as it is. One send path for all three.
    const bool file = item.kind == PictureSendKind::File;
    const bool video = item.kind == PictureSendKind::Video;
    const OutgoingPickSource source =
        file ? OutgoingPickSource::File
             : (original && !video ? OutgoingPickSource::Original : OutgoingPickSource::Photo);
    const PendingUploadKind bubble =
        file ? PendingUploadKind::File : (video ? PendingUploadKind::Video : PendingUploadKind::Picture);
    sends_.StartAttachmentUpload(path, source, /*voice_file=*/false, queue_->ThreadId(), bubble,
                                 /*pick_serial=*/0, std::move(on_finished), /*from_picture_queue=*/true);
  };
  ports.send_text = [this](const std::string& thread_id, const std::string& text) {
    if (!host_.MessagingIsReady() || !host_.Facade()) {
      return false;
    }
    if (auto valid = ChatPresenter::ValidateDraft(text); !valid) {
      host_.PicturesToast(ViewText(valid.error().message));
      return false;
    }
    // A plain message in the chat the pictures went to (never the one open now), as if typed there.
    if (auto routed = host_.Facade()->RouteMessage(thread_id, text, std::nullopt); !routed) {
      log().warning << "picture queue: the text did not go: " << routed.error().message;
      UserFeedback::Fail(PaymentErrorUserMessage(routed.error()));
      return false;
    }
    if (thread_id == host_.ActiveThreadId()) {
      host_.SyncDisplayFromThread();
      DirtyChatTurns();
      host_.SendsScrollToLatest();
    }
    host_.SyncShellSessions();
    return true;
  };
  ports.put_back_text = [this](const std::string& thread_id, const std::string& text) {
    host_.PicturesPutTextBack(thread_id, text);
  };
  ports.release = [this](const std::string& path) { sends_.ReleasePick(path); };
  ports.release_owned = [dir = AttachDropPaste::PastedDir()](const std::string& path) { ReleasePastedFile(path, dir); };
  ports.remove_file = [](const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(PathFromUtf8(path), ec);
  };
  ports.now_ms = []() { return SteadyNowMs(); };
  ports.schedule_tick = [this, current](const int64_t delay_ms) {
    AppRuntime::ScheduleCoordinatorOneShot(std::chrono::milliseconds(std::max<int64_t>(delay_ms, 1)),
                                           [this, current]() {
                                             AppRuntime::PostUI([this, current]() {
                                               if (current()) {
                                                 queue_->Tick();
                                                 SettlePictureQueue();
                                               }
                                             });
                                           });
  };
  ports.offline = [this]() { return host_.Facade() && host_.Facade()->DeviceOffline(); };
  ports.done = [this](const PictureSendReport& report) { OnPictureQueueDone(report); };
  return ports;
}

namespace {

/**
 * The preview page's two pictures of a picked file, on a worker: the large one (long edge 1280) from the file, the
 * small one from the large one. The cancel flag is looked at before and after each write; what was written is deleted
 * when it says stop.
 */
PictureSendPreviewFiles MakePicturePreviewFiles(const std::string& path, const PictureSendKind kind,
                                                const std::string& dir, const uint64_t max_bytes,
                                                const std::function<bool()>& cancelled) {
  constexpr int kPreviewLongEdgePx = 1280;
  constexpr int kThumbLongEdgePx = 144;
  PictureSendPreviewFiles files;
  if (cancelled()) {
    return files;
  }
  const UploadThumbnail large = kind == PictureSendKind::Video
                                    ? WriteVideoPosterThumbnail(path, dir, kPreviewLongEdgePx)
                                    : WritePickedPictureThumbnail(path, dir, max_bytes, kPreviewLongEdgePx);
  const auto drop = [](const std::string& file) {
    if (!file.empty()) {
      std::error_code ec;
      std::filesystem::remove(PathFromUtf8(file), ec);
    }
  };
  if (large.path.empty()) {
    return files;
  }
  if (cancelled()) {
    drop(large.path);
    return files;
  }
  const UploadThumbnail small = WritePickedPictureThumbnail(large.path, dir, max_bytes, kThumbLongEdgePx);
  if (cancelled()) {
    drop(large.path);
    drop(small.path);
    return files;
  }
  files.preview_path = large.path;
  files.thumb_path = small.path;
  files.width = large.width;
  files.height = large.height;
  return files;
}

} // namespace

PictureSendHost PictureSends::MakePictureSendHost() {
  PictureSendHost host;
  host.queue = [this]() { return queue_.get(); };
  host.preview_root = [this]() {
    return host_.Facade() ? PathToUtf8(PathFromUtf8(host_.Facade()->ProfileDataDir()) / "picked" / "preview")
                          : std::string();
  };
  host.make_preview = &MakePicturePreviewFiles;
  // The computer page names who it goes to (the chat header's own title) and says how many items a batch with a file has.
  host.is_desktop = []() { return !ViewOnMobile(); };
  host.recipient = [this]() {
    // The queue's own chat, not whichever chat is open now (the title there can have changed or the chat can be another).
    return ViewText("picture_send.recipient",
                    {{"name", host_.ThreadTitleFor(queue_ ? queue_->ThreadId() : std::string())}});
  };
  host.recipient_words = [this]() {
    const std::string name = host_.ThreadTitleFor(queue_ ? queue_->ThreadId() : std::string());
    return SplitAtNameMarker(ViewText("picture_send.recipient", {{"name", std::string(1, kNameMarker)}}), name);
  };
  host.items_title = [](const size_t items) {
    return ViewText(PictureSendItemsTitleKey(items), {{"n", std::to_string(items)}});
  };
  host.play_video = [](const std::string& path) {
    // The system player a chat video opens in (AttachmentOpener::Open): QuickLook on the iPhone, over the page.
    if (!PlatformOpenFile(path)) {
      UserFeedback::Fail(ViewText("chat.attachment.video_unplayable"));
      return false;
    }
    return true;
  };
  host.release_textures = [this](std::vector<std::string> srcs) { host_.QueueTextureRelease(std::move(srcs)); };
  host.queue_changed = [this]() { SettlePictureQueue(); };
  host.left = [this]() {
    picker_done_ms_ = 0;
    sends_.AbandonPick(); // later pictures of the pick are released as they arrive
  };
  host.first_preview_shown = [this]() {
    if (picker_done_ms_ > 0) {
      logging::MetricsLine("picture.preview_open").Add("first_ms", SteadyNowMs() - picker_done_ms_).Emit();
      picker_done_ms_ = 0;
    }
  };
  // B236: the preview's Send in a held chat says why and leaves the page open (nothing is queued).
  host.may_send = [this]() {
    // The assistant's page: Send waits while the assistant answers (the picture is not queued), with its own pill.
    if (queue_ && host_.IsAiThread(queue_->ThreadId())) {
      return host_.PicturesMayStartAi(queue_->ThreadId());
    }
    return !host_.SendRefusedWhileHeld(host_.ActiveThreadId());
  };
  host.allow_original = [this]() { return !(queue_ && host_.IsAiThread(queue_->ThreadId())); };
  host.send_label = [](const size_t sendable) {
    return sendable <= 1 ? ViewText("picture_send.send_one")
                         : ViewText("picture_send.send_n", {{"n", std::to_string(sendable)}});
  };
  host.size_label = [](const uint64_t bytes) {
    return ViewText("picture_send.size_total", {{"size", FormatPickedSize(bytes)}});
  };
  return host;
}

void PictureSends::OnPhotoBatchItem(const uint64_t pick_serial, const size_t /*index*/, const size_t total,
                                    std::string path) {
  const auto drop = [this](const std::string& file) {
    if (!file.empty()) {
      sends_.ReleasePick(file);
    }
  };
  if (!photo_batch_ || photo_batch_->pick_serial != pick_serial) {
    drop(path); // an older pick's late picture
    return;
  }
  PhotoBatch& batch = *photo_batch_;
  ++batch.seen;
  const bool more = batch.seen < total;
  PictureSendQueue* queue =
      batch.queue_serial != 0 && queue_ && queue_serial_ == batch.queue_serial ? queue_.get() : nullptr;
  if (path.empty()) {
    // This one could not be copied: the rest carry on.
    if (queue) {
      queue->SetArriving(more);
      if (!queue->Started()) {
        page_.SetArriving(more);
      }
    }
    return;
  }
  // Every picture is checked as it arrives: the vault still unlocked, the same session, the pick not over (cancelled,
  // replaced, or the page left), and its queue still there once there was one. Otherwise its copy is released here.
  if (!host_.MessagingIsReady() || !host_.MessagingReady() || batch.session != host_.MessagingSession() ||
      !sends_.PickCurrent(pick_serial) || (batch.queue_serial != 0 && !queue)) {
    drop(path);
    return;
  }
  const bool started = queue && queue->Started();
  if (!started && batch.thread_id != host_.ActiveThreadId()) {
    drop(path); // its chat is no longer the open one: nothing is sent, and the rest of the pick is let go
    sends_.AbandonPick();
    UserFeedback::Fail(ViewText("chat.attach.not_sent_left_chat"));
    return;
  }
  if (!queue) {
    queue = BeginPictureQueue(batch.thread_id);
    if (!queue) {
      drop(path);
      sends_.AbandonPick();
      UserFeedback::Fail(ViewText("chat.attach.previous_still_sending"));
      return;
    }
    batch.queue_serial = queue_serial_;
    sends_.EndAttachmentPreparing(); // the page replaces "Preparing…"
  }
  std::error_code ec;
  const uint64_t bytes = static_cast<uint64_t>(std::filesystem::file_size(path, ec));
  const PictureSendKind kind =
      AttachmentMimeFromFilename(path).rfind("video/", 0) == 0 ? PictureSendKind::Video : PictureSendKind::Picture;
  uint64_t pixels = 0;
  if (kind == PictureSendKind::Picture) {
    if (const auto header = ReadImageHeader(path)) {
      pixels = static_cast<uint64_t>(header->width) * static_cast<uint64_t>(header->height);
    }
  }
  const std::optional<uint64_t> id = queue->Add(path, kind, ec ? 0 : bytes, pixels); // a full queue releases it
  queue->SetArriving(more);
  if (!id) {
    return;
  }
  if (!queue->Started()) {
    if (!page_.OnItemAdded(*id)) {
      queue->Back(); // no page to show them on: nothing is sent, the copies are released
      sends_.AbandonPick();
    } else {
      page_.SetArriving(more);
      sends_.RefreshPickOverlay();
    }
  }
  SettlePictureQueue();
}

bool PictureSends::OpenAttachItems(const std::string& thread_id, std::vector<AttachPlannedItem> items) {
  // Every item has exactly one owner from here: the queue once it took it (Add / Back release what it holds), this
  // function for the ones it never handed over. AttachIntake releases nothing after this call (N1).
  const auto release_from = [&items](const size_t from) {
    for (size_t i = from; i < items.size(); ++i) {
      if (items[i].owned) {
        ReleasePastedFile(items[i].path, AttachDropPaste::PastedDir());
      }
    }
  };
  PictureSendQueue* queue = BeginPictureQueue(thread_id);
  if (!queue) {
    host_.PicturesToast(ViewText("chat.attach.previous_still_sending"));
    release_from(0);
    return false;
  }
  picker_done_ms_ = 0;
  bool shown = false;
  for (size_t index = 0; index < items.size(); ++index) {
    AttachPlannedItem& item = items[index];
    const std::optional<uint64_t> id = queue->Add(std::move(item.path), item.kind, item.bytes, item.pixels,
                                                  std::move(item.display_name), item.owned); // a full queue releases it
    if (!id) {
      continue;
    }
    if (!page_.OnItemAdded(*id)) {
      queue->Back(); // no page to show them on: nothing is sent, the copies are released
      SettlePictureQueue();
      release_from(index + 1); // the ones after it never reached the queue
      return false;
    }
    shown = true;
  }
  if (!shown) {
    queue->Back();
  }
  SettlePictureQueue();
  return shown;
}

void PictureSends::OnPhotoBatchDone(const uint64_t pick_serial) {
  if (!photo_batch_ || photo_batch_->pick_serial != pick_serial) {
    return;
  }
  const bool had_queue = photo_batch_->queue_serial != 0;
  PictureSendQueue* queue = had_queue && queue_ && queue_serial_ == photo_batch_->queue_serial ? queue_.get() : nullptr;
  photo_batch_.reset();
  if (queue) {
    queue->SetArriving(false); // a started queue that waited only for these goes on (or ends)
    if (!queue->Started()) {
      page_.SetArriving(false);
    }
    SettlePictureQueue();
  }
  sends_.EndPick(pick_serial);
  if (!had_queue) {
    sends_.EndAttachmentPreparing(); // nothing came: cancelled, or every copy failed
  }
}

void PictureSends::ShowPictureProgress() {
  if (!queue_ || !queue_->Active()) {
    return;
  }
  const PictureSendProgress progress = queue_->Progress();
  const int64_t now = SteadyNowMs();
  if (progress.paced && !paced_) {
    paced_ = true;
    pace_since_ms_ = now;
  } else if (!progress.paced && paced_) {
    paced_ = false;
    wait_ms_ += now - pace_since_ms_;
  }
  if (progress.of <= 1 && !progress.paced) {
    return; // one picture: its own bubble shows the sending
  }
  const std::string text = progress.paced ? ViewText("picture_send.paced")
                                          : ViewText("picture_send.progress", {{"i", std::to_string(progress.number)},
                                                                               {"n", std::to_string(progress.of)}});
  if (text != progress_text_) {
    progress_text_ = text;
    UserFeedback::Note(text);
  }
}

void PictureSends::OnPictureQueueDone(const PictureSendReport& report) {
  log().info << "picture queue ended: exit=" << static_cast<int>(report.exit) << " sent=" << report.sent
             << " not_sent=" << report.NotSent() << " text=" << static_cast<int>(report.text);
  if (paced_) {
    paced_ = false;
    wait_ms_ += SteadyNowMs() - pace_since_ms_;
  }
  const bool went = report.exit == PictureSendExit::Finished || report.exit == PictureSendExit::Cancelled ||
                    report.exit == PictureSendExit::Offline;
  if (went) {
    logging::MetricsLine("picture.send_batch")
        .Add("count", report.sent + report.NotSent() + report.in_flight)
        .Add("original", queue_ && queue_->Original())
        .Add("not_sent", report.NotSent())
        .Add("wait_ms", wait_ms_)
        .Emit();
  }
  wait_ms_ = 0;
  const bool pill_shown = !progress_text_.empty();
  progress_text_.clear();
  if (report.exit == PictureSendExit::Offline) {
    UserFeedback::Fail(ViewText("picture_send.offline_stop"));
  } else if (went && report.NotSent() > 0) {
    UserFeedback::Fail(ViewText("picture_send.not_sent", {{"n", std::to_string(report.NotSent())}}));
  } else if (pill_shown) {
    UserFeedback::DismissToast(); // the progress words end with the sending
  }
}

void PictureSends::SettlePictureQueue() {
  ShowPictureProgress();
  if (queue_ && queue_->Settled()) {
    queue_.reset();
    sends_.RefreshPendingAttachmentChip(/*force=*/true); // the chip waited while the queue held the slot
  }
  host_.SyncComposerInputState(); // the entries follow AttachmentBusy()
}

} // namespace pp::dude::present
