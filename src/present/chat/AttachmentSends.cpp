#include "present/chat/AttachmentSends.h"

#include "common/runtime/AppRuntime.h"
#include "core/base/ImageMetadata.h"
#include "common/Metrics.h"
#include "core/base/PathUtf8.h"
#include "delivery/ChatPayloadCodec.h"
#include "messaging/AttachmentCache.h"
#include "messaging/voice/VoiceFile.h"
#include "platform/ImageThumbnail.h"
#include "platform/PickedFileName.h"
#include "present/AttachmentRetryNote.h"
#include "present/BlobQuotaRecoveryFlow.h"
#include "present/ErrorText.h"
#include "present/chat/VoiceBubble.h"
#include "present/chat/VoiceSendPolicy.h"
#include "view/AttachmentTypeLabel.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"
#include "view/chat/ChatDataModel.h"
#include "view/chat/PendingUploadDom.h"
#include "view/shell/DataModelHost.h"

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <utility>

namespace pp::dude::present {

namespace {

/** Milliseconds of a monotonic clock (the voice line's pace and timings). */
int64_t SteadyNowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

AttachmentSends::AttachmentSends(AttachmentSendsHost& host, ChatScreenState& chat) : host_(host), chat_(chat) {
  redirectLogger("ChatController"); // its lines stay where they were before the slot was its own part
  // Recordings made while another send is on wait in voice_queue_ and go out in order: the bar is refused only while
  // the open chat has kVoiceSendMaxPerChat of them out.
  VoiceSendPorts voice_queue_ports;
  voice_queue_ports.slot_free = [this]() {
    return host_.MessagingIsReady() && host_.Facade() && host_.MessagingReady() && !host_.SendSlotBusy();
  };
  voice_queue_ports.start = [this](const VoiceSendJob& job) {
    // Always a later UI task: never inside the send's own callback, which goes on after it.
    auto on_finished = [this, row_id = job.row_id,
                        alive = std::weak_ptr<int>(alive_)](const AttachmentSendOutcome outcome) {
      AppRuntime::PostUI([this, row_id, alive, outcome]() {
        if (alive.lock()) {
          voice_queue_->OnFinished(row_id, outcome);
        }
      });
    };
    if (job.kind == VoiceJobKind::Fresh) {
      StartAttachmentUpload(job.path, OutgoingPickSource::File, /*voice_file=*/true, job.thread_id,
                            PendingUploadKind::Voice, /*pick_serial=*/0, std::move(on_finished),
                            /*from_picture_queue=*/false, job.row_id);
      return;
    }
    const PendingUpload* item = pending_uploads_.Queue().Find(job.row_id);
    if (!item || item->record_id.empty()) {
      on_finished(AttachmentSendOutcome::Cancelled); // its bubble is gone (lock, reset): nothing to resend
      return;
    }
    StartAttachmentRetry(job.row_id, item->record_id, job.thread_id, VoiceRetryCompletion(std::move(on_finished)));
  };
  voice_queue_ports.remove_file = [](const std::string& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
  };
  voice_queue_ports.now_ms = []() { return SteadyNowMs(); };
  voice_queue_ports.report = [this](const VoiceSendJob& job, const AttachmentSendOutcome outcome,
                                    const VoiceSendTiming& timing) {
    // Content-free: sizes, lengths and times only (the first stage numbers are the send's own: direct_ms / relay_ms
    // in the AttachmentClient line).
    logging::MetricsLine line("voice.send");
    switch (outcome) {
      case AttachmentSendOutcome::Sent:
        line.Add("result", "sent");
        break;
      case AttachmentSendOutcome::Cancelled:
        line.Add("result", "cancelled");
        break;
      case AttachmentSendOutcome::FailedStaged:
        line.Add("result", "failed_staged");
        break;
      default:
        line.Add("result", "failed");
        break;
    }
    if (outcome == AttachmentSendOutcome::Sent) {
      if (voice_send_won_ == "direct") {
        line.Add("won", "direct");
      } else if (voice_send_won_ == "server") {
        line.Add("won", "server");
      } else {
        line.Add("won", "-");
      }
    }
    voice_send_won_.clear();
    line.Add("retry", job.kind == VoiceJobKind::Retry)
        .Add("bytes", job.bytes)
        .Add("duration_ms", job.duration_ms)
        .Add("wait_ms", timing.wait_ms)
        .Add("send_ms", timing.send_ms)
        .Emit();
  };
  voice_queue_ports.schedule_tick = [this](const int64_t delay_ms) {
    AppRuntime::ScheduleCoordinatorOneShot(std::chrono::milliseconds(std::max<int64_t>(delay_ms, 1)),
                                           [this, alive = std::weak_ptr<int>(alive_)]() {
                                             AppRuntime::PostUI([this, alive]() {
                                               if (alive.lock() && voice_queue_) {
                                                 voice_queue_->Tick(); // the send pace may allow the next one now
                                               }
                                             });
                                           });
  };
  voice_queue_ports.abandoned = [this](const VoiceSendJob& job) {
    SettleLeftVoiceJob(job); // its bubble goes quietly (or, for a retry, shows Failed with its staged copy)
  };
  voice_queue_ports.changed = [this]() {
    host_.SendsVoiceRefresh(); // a chat at kVoiceSendMaxPerChat greys its bar; one ending frees it at once
  };
  voice_queue_ = std::make_unique<VoiceSendQueue>(std::move(voice_queue_ports));
}

void AttachmentSends::ExpirePreparing(const std::chrono::steady_clock::time_point now) {
  if (preparing_.Expire(now)) {
    log().warning << "attachment preparing timed out";
    SyncAttachmentPreparing();
  }
}

void AttachmentSends::PumpVoice() {
  if (voice_queue_) {
    voice_queue_->Pump();
  }
}

std::vector<std::string> AttachmentSends::VoiceFilesInUse() const {
  std::vector<std::string> files = voice_queue_ ? voice_queue_->FilesInUse() : std::vector<std::string>();
  if (!failed_voice_path_.empty()) {
    files.push_back(failed_voice_path_);
  }
  for (const PendingUpload& item : pending_uploads_.Queue().Items()) {
    if (!item.voice_path.empty()) {
      files.push_back(item.voice_path); // a failed voice message's own recording, behind its Retry
    }
  }
  return files;
}

bool AttachmentSends::VoiceChatFull(const std::string& thread_id) const {
  return voice_queue_ && voice_queue_->ChatFull(thread_id);
}

void AttachmentSends::DropThumbnailsOnLock(ui::Element* root) {
  for (const PendingUpload& item : std::vector<PendingUpload>(pending_uploads_.Queue().Items())) {
    if (item.thumb_path.empty()) {
      continue;
    }
    pending_uploads_.Apply(item.row_id, OnAppLocked);
    if (root) {
      DropPendingThumbnail(root, item.row_id); // not drawn again under the lock
    }
  }
  if (pending_uploads_.RefreshTail(chat_.messages)) {
    DirtyChatTurns(); // the placeholder in the row shown too, so no later drawing points at the deleted file
  }
}

void AttachmentSends::OnChatDeleted(const std::string& thread_id) {
  if (picks_.State().serial != 0 && picks_.State().thread_id == thread_id) {
    AbandonPick(); // a pick of the deleted chat: its late results are dropped and released
  }
  DropWaitingVoice(thread_id);          // voice messages of the deleted chat that have not started: gone with it
  DropFailedVoiceRecordings(thread_id); // and its failed ones holding their recording: rows and files
}

void AttachmentSends::ForgetAll() {
  if (voice_queue_) {
    voice_queue_->DropWaiting(); // waiting recordings are deleted (their rows go with the Drop below)
  }
  pending_uploads_.Drop(); // the lock check never sees this teardown: the plaintext thumbnail goes here
  AbandonPick();
  video_bubble_thread_.clear();
}

void AttachmentSends::ResetPanel() {
  attachment_thread_.clear();
  chat_.attachment_uploading = false;
  chat_.attachment_failed = false;
  chat_.attachment_status = "";
  failed_record_id_.clear();
  pending_chip_thread_.clear();
  chat_.attachment_draft_name = "";
}

void AttachmentSends::BeginAttachmentPreparing(const std::string& name) {
  if (host_.SendSlotBusy() || !preparing_.Begin(std::chrono::steady_clock::now())) {
    return;
  }
  SyncAttachmentPreparing();
  chat_.attachment_draft_name = name.c_str(); // empty when the platform did not say
  DataModelHost::Instance().Dirty("chat", "attachment_draft_name");
}

void AttachmentSends::EndAttachmentPreparing() {
  preparing_.End();
  SyncAttachmentPreparing();
}

void AttachmentSends::SyncAttachmentPreparing() {
  if (chat_.attachment_preparing == preparing_.Busy()) {
    return;
  }
  chat_.attachment_preparing = preparing_.Busy();
  // Background time for the copy, so a quick switch to another app does not stall it.
  if (chat_.attachment_preparing) {
    preparing_activity_ = std::make_unique<BackgroundActivity>("attachment-prepare");
  } else {
    preparing_activity_.reset();
  }
  if (chat_.attachment_preparing) {
    attachment_thread_ = host_.ActiveThreadId();
    chat_.attachment_failed = false;
    chat_.attachment_draft_name = "";
    chat_.attachment_status = ViewText("chat.attachment.sending").c_str();
  } else {
    chat_.attachment_status = "";
  }
  host_.SyncComposerInputState();
  DirtyChatChrome();
  DirtyChatHeader();
}

void AttachmentSends::RefreshAttachmentHere() {
  const bool here =
      AttachmentChipHere(chat_.attachment_uploading || chat_.attachment_preparing || chat_.attachment_failed,
                         attachment_thread_, host_.ActiveThreadId());
  if (chat_.attachment_here != here) {
    chat_.attachment_here = here;
    DataModelHost::Instance().Dirty("chat", "attachment_here");
  }
  RefreshAttachmentInTranscript();
}

void AttachmentSends::RefreshAttachmentInTranscript() {
  // A video's bubble is on its way (its poster is being read): the card stays hidden meanwhile too.
  const bool shown = pending_uploads_.Queue().ShowsIn(host_.ActiveThreadId()) ||
                     (!video_bubble_thread_.empty() && video_bubble_thread_ == host_.ActiveThreadId());
  if (chat_.attachment_in_transcript != shown) {
    chat_.attachment_in_transcript = shown;
    DataModelHost::Instance().Dirty("chat", "attachment_in_transcript");
  }
}

void AttachmentSends::ApplyPendingUpload(PendingUploadStep step, const bool redraw) {
  const std::string thread_id =
      !step.next.thread_id.empty() ? step.next.thread_id : pending_uploads_.Upload().thread_id;
  const bool changed = pending_uploads_.Apply(std::move(step));
  host_.SyncComposerInputState(); // the bubble decides whether the input stays typeable (attachment_in_transcript)
  if (changed && redraw && host_.MessagingIsReady() && !thread_id.empty() && thread_id == host_.ActiveThreadId()) {
    host_.SyncDisplayFromThread(); // the row drawn again (or gone) with the transcript's own rules
    DirtyChatTurns();
  }
}

void AttachmentSends::ApplyPendingUploadTo(const std::string& row_id, const PendingUploadRows::Event& event,
                                           const bool redraw) {
  const PendingUpload* item = pending_uploads_.Queue().Find(row_id);
  const std::string thread_id = item ? item->thread_id : std::string();
  const bool changed = item && pending_uploads_.Apply(row_id, event);
  host_.SyncComposerInputState(); // the bubble decides whether the input stays typeable (attachment_in_transcript)
  if (changed && redraw && host_.MessagingIsReady() && !thread_id.empty() && thread_id == host_.ActiveThreadId()) {
    host_.SyncDisplayFromThread(); // the row drawn again (or gone) with the transcript's own rules
    DirtyChatTurns();
  }
}

uint64_t AttachmentSends::ArmPick() {
  const uint64_t serial = picks_.Arm(host_.ActiveThreadId());
  RefreshPickOverlay();
  return serial;
}

void AttachmentSends::ShowPick(const uint64_t serial) {
  if (!picks_.IsCurrent(serial) || picks_.State().showing) {
    return;
  }
  picks_.Show(serial, util::MonotonicNowMs());
  RefreshPickOverlay();
  // The second line after kPickSlowMs, only for this pick and only while its overlay still shows.
  AppRuntime::ScheduleCoordinatorOneShot(std::chrono::milliseconds(kPickSlowMs),
                                         [this, serial, alive = std::weak_ptr<int>(alive_)]() {
                                           AppRuntime::PostUI([this, serial, alive]() {
                                             if (alive.lock() && picks_.IsCurrent(serial)) {
                                               RefreshPickOverlay();
                                             }
                                           });
                                         });
}

void AttachmentSends::EndPick(const uint64_t serial) {
  if (!picks_.IsCurrent(serial)) {
    return;
  }
  picks_.End(serial);
  RefreshPickOverlay();
}

std::optional<std::string> AttachmentSends::TakePickResult(const uint64_t serial,
                                                           const std::vector<std::string>& files) {
  // Only to the chat the pick was armed in, and only while it is open (never host_.ActiveThreadId() of later).
  const bool left_chat = picks_.LeftChat(serial, host_.ActiveThreadId());
  std::optional<std::string> thread = picks_.TakeResult(serial, host_.ActiveThreadId(), files,
                                                        [this](const std::string& path) { release_pick_(path); });
  if (!thread && left_chat &&
      std::any_of(files.begin(), files.end(), [](const std::string& f) { return !f.empty(); })) {
    // Never dropped without a word. A camera shot is only our temp copy (iOS tmp/pp-picks, Android cache/capture):
    // it was deleted with the rest, so no plaintext stays behind.
    UserFeedback::Fail(ViewText("chat.attach.not_sent_left_chat"));
  }
  if (!thread && picks_.State().serial == 0) {
    EndAttachmentPreparing(); // no pick is waiting any more: the entries come back
    RefreshPickOverlay();
  }
  return thread;
}

void AttachmentSends::AbandonPick() {
  picks_.EndCurrent();
  EndAttachmentPreparing();
  RefreshPickOverlay();
}

void AttachmentSends::RefreshPickOverlay() {
  const PickOverlay overlay =
      PickOverlayOf(picks_.State(), host_.ActiveThreadId(), /*choice_shown=*/host_.SendsPreviewOpen(),
                    /*bubble_built=*/false, util::MonotonicNowMs());
  const bool busy = overlay != PickOverlay::Hidden;
  const bool slow = overlay == PickOverlay::TwoLines;
  if (chat_.picking_busy != busy || chat_.picking_busy_slow != slow) {
    chat_.picking_busy = busy;
    chat_.picking_busy_slow = slow;
    DataModelHost::Instance().Dirty("chat", "picking_busy");
    DataModelHost::Instance().Dirty("chat", "picking_busy_slow");
  }
}

void AttachmentSends::OnCancelPicking() {
  if (picks_.State().serial == 0) {
    return;
  }
  // A video waiting for its poster is a send already: it stops, and the screen is free at once (the worker's late
  // poster and preparation are dropped: their send is no longer the current one).
  if (!video_bubble_thread_.empty() && send_cancel_) {
    send_cancel_->store(true);
    send_cancel_.reset();
    video_bubble_thread_.clear();
    chat_.attachment_uploading = false;
    ResetUploadCard(std::string());
    chat_.attachment_draft_name = "";
    chat_.attachment_status = "";
    chat_.status = "";
    DirtyChatChrome();
    DirtyChatHeader();
  }
  AbandonPick(); // what the copy or the poster brings back later is dropped and released
  host_.SyncComposerInputState();
}

std::function<bool(uint64_t done, uint64_t total)> AttachmentSends::MakeSendProgress(
    std::shared_ptr<std::atomic<bool>> offline_stop) {
  const uint64_t stay_hint_bytes =
      host_.Parts().files ? host_.Parts().files->CurrentAttachmentLimits().stay_hint_bytes : 0;
  auto last_percent = std::make_shared<std::atomic<int>>(-1);
  ConversationsFacade* const facade = host_.Facade();
  struct Held {
    std::mutex mutex;
    OfflineHold hold;
  };
  auto held = std::make_shared<Held>();
  return [this, last_percent, stay_hint_bytes, facade, held, offline_stop](const uint64_t done, const uint64_t total) {
    // Offline for kOfflineStopMs without a break (no link under any tunnel): the transfer stops at its next tick
    // instead of waiting out the network timeout (30 s on the iPhone); the staged copy stays, so the bubble turns to
    // Retry. A short drop (a Wi-Fi / cellular handover) never stops it: the transfer's own retries carry on.
    if (facade) {
      bool stop = false;
      {
        const std::lock_guard<std::mutex> lock(held->mutex);
        stop = held->hold.Update(facade->DeviceOffline(), SteadyNowMs());
      }
      if (stop) {
        if (offline_stop) {
          offline_stop->store(true); // the result says "no connection" (the HTTP layer calls it a cancel)
        }
        return false;
      }
    }
    if (total == 0) {
      return true;
    }
    const int percent = static_cast<int>(std::min<uint64_t>(100, done * 100 / total));
    if (last_percent->exchange(percent) == percent) {
      return true; // the line changes only when the number does
    }
    const bool large = total >= stay_hint_bytes;
    AppRuntime::PostUI([this, percent, large]() {
      if (!chat_.attachment_uploading) {
        return;
      }
      chat_.attachment_status = ViewText(large ? "chat.attachment.uploading_stay" : "chat.attachment.uploading_percent",
                                         {{"percent", std::to_string(percent)}})
                                    .c_str();
      chat_.attachment_progress_width = (std::to_string(percent) + "%").c_str();
      chat_.attachment_ring_decor = PendingRingDecorator(percent).c_str();
      DataModelHost::Instance().Dirty("chat", "attachment_status");
      DataModelHost::Instance().Dirty("chat", "attachment_progress_width");
      DataModelHost::Instance().Dirty("chat", "attachment_ring_decor");
      // The picture bubble: only its ring and its percent line change (every 5%), the row is not drawn again.
      if (const std::optional<std::string> id = pending_uploads_.Progress(percent);
          id && pending_uploads_.Queue().Find(*id)->ShowsIn(host_.ActiveThreadId()) && host_.SendsPageRoot()) {
        (void)DrawPendingProgress(host_.SendsPageRoot(), *id, pending_uploads_.Queue().Find(*id)->percent);
      }
    });
    return true;
  };
}

void AttachmentSends::ShowFailedAttachment(const std::string& record_id, const std::string& name) {
  failed_record_id_ = record_id;
  chat_.attachment_failed = true;
  chat_.attachment_uploading = false;
  attachment_thread_ = host_.ActiveThreadId(); // every caller shows the open chat's pending file
  chat_.attachment_draft_name = name.c_str();
  chat_.attachment_status = ViewText("chat.attachment.send_failed").c_str();
  host_.SyncComposerInputState();
  DirtyChatChrome();
  DirtyChatHeader();
}

void AttachmentSends::RefreshPendingAttachmentChip(const bool force) {
  if (!host_.Facade() || !host_.MessagingIsReady() || host_.SendSlotBusy()) {
    return;
  }
  const std::string thread_id = host_.ActiveThreadId();
  if (!force && thread_id == pending_chip_thread_) {
    return;
  }
  pending_chip_thread_ = thread_id;
  failed_record_id_.clear();
  if (!failed_voice_path_.empty() && thread_id == failed_voice_thread_) {
    ShowFailedAttachment(std::string(), std::filesystem::path(failed_voice_path_).filename().string());
    return; // a voice recording that was not staged: its own Retry / Discard
  }
  const bool had_chip = chat_.attachment_failed;
  chat_.attachment_failed = false;
  if (!thread_id.empty() && !host_.InAiComposerContext()) {
    const auto pending = host_.Parts().files->PendingOutgoingAttachments(thread_id);
    if (!pending.empty()) {
      ShowFailedAttachment(pending.front().id, pending.front().fields.filename);
      return;
    }
  }
  if (had_chip) {
    chat_.attachment_draft_name = "";
    chat_.attachment_status = "";
    host_.SyncComposerInputState();
    DirtyChatChrome();
    DirtyChatHeader();
  }
}

void AttachmentSends::KeepVoiceForRetry(const std::string& path, const std::string& thread_id) {
  if (!VoiceRecordingRetryable(path)) {
    return; // gone (wiped at start and on lock) or empty: nothing a Retry could send
  }
  std::error_code ec;
  if (!failed_voice_path_.empty() && failed_voice_path_ != path) {
    std::filesystem::remove(failed_voice_path_, ec); // only one kept recording: the older one goes, not left behind
  }
  failed_voice_path_ = path;
  failed_voice_thread_ = thread_id;
  failed_record_id_.clear();
  if (thread_id == host_.ActiveThreadId()) {
    ShowFailedAttachment(std::string(), std::filesystem::path(path).filename().string());
  }
}

void AttachmentSends::FailVoiceKeepingRecording(const std::string& row_id, const std::string& path,
                                                const std::string& thread_id) {
  if (row_id.empty()) {
    KeepVoiceForRetry(path, thread_id); // no bubble of its own (an older caller): the chip's single Retry
    return;
  }
  const PendingUpload* item = pending_uploads_.Queue().Find(row_id);
  const bool keep = item && item->state == PendingUploadState::Uploading && VoiceRecordingRetryable(path);
  if (!keep) {
    std::error_code ec;
    std::filesystem::remove(path, ec); // cancelled meanwhile, or empty / gone: nothing a Retry could send
  }
  ApplyPendingUploadTo(row_id, [keep, path](const PendingUpload& now) {
    return keep ? OnVoiceFailedKeepingRecording(now, path)
                : OnUploadSendFinished(now, UploadSendOutcome::FailedNotStaged);
  });
}

void AttachmentSends::EnqueueVoiceResend(const std::string& row_id, const std::string& thread_id,
                                         const std::string& path) {
  bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
  ApplyPendingUploadTo(row_id, [](const PendingUpload& now) {
    PendingUploadStep step = OnUploadRetryTapped(now); // uploading again from 0%, its disc cancels the wait
    step.next.voice_path.clear();                      // the job holds the recording now
    return step;
  });
  VoiceSendJob job;
  job.row_id = row_id;
  job.thread_id = thread_id;
  job.path = path;
  std::error_code ec;
  job.bytes = std::filesystem::file_size(path, ec);
  if (ec) {
    job.bytes = 0;
  }
  job.duration_ms = ParseVoiceFileName(std::filesystem::path(path).filename().string()).value_or(0);
  voice_queue_->Enqueue(std::move(job));
}

void AttachmentSends::NoteVoiceSendWon(const ThreadMessage& sent) {
  // The attachment's link: empty when the contact got it straight from this device, the server's link otherwise.
  auto fields = ChatPayloadCodec::DecodeAttachmentJson(sent.payload_json);
  voice_send_won_ = !fields ? std::string() : fields->url.empty() ? "direct" : "server";
}

void AttachmentSends::EnqueueVoiceSend(const std::string& path, const std::string& thread_id) {
  if (!host_.Facade() || thread_id.empty()) {
    if (!thread_id.empty()) {
      KeepVoiceForRetry(path, thread_id); // a finished recording is never thrown away
    }
    return;
  }
  // The voice bubble at once (the finished one's size: its length is in the recording's name), also when it has to wait.
  PendingUpload voice = StartPendingUpload(++pending_upload_serial_, thread_id, std::nullopt, PendingUploadKind::Voice);
  voice.title = (std::filesystem::path(path).filename().string()).c_str();
  VoiceSendJob job;
  job.row_id = voice.row_id;
  job.thread_id = thread_id;
  job.path = path;
  std::error_code ec;
  job.bytes = std::filesystem::file_size(path, ec);
  if (ec) {
    job.bytes = 0;
  }
  job.duration_ms = ParseVoiceFileName(voice.title).value_or(0);
  bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
  ApplyPendingUpload({std::move(voice), {}});
  host_.SendsScrollToLatest();
  voice_queue_->Enqueue(std::move(job));
}

void AttachmentSends::EnqueueVoiceRetry(const std::string& row_id, const std::string& thread_id) {
  bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
  ApplyPendingUploadTo(row_id, OnUploadRetryTapped); // uploading again from 0%, its disc cancels the wait
  VoiceSendJob job;
  job.kind = VoiceJobKind::Retry;
  job.row_id = row_id;
  job.thread_id = thread_id;
  voice_queue_->Enqueue(std::move(job));
}

void AttachmentSends::SettleLeftVoiceJob(const VoiceSendJob& job) {
  if (job.kind == VoiceJobKind::Fresh) {
    ApplyPendingUploadTo(
        job.row_id, [](const PendingUpload& now) { return OnUploadSendFinished(now, UploadSendOutcome::Cancelled); });
    return;
  }
  // A retry that never started: its staged copy is still there, the bubble is Failed again.
  ApplyPendingUploadTo(job.row_id, [](const PendingUpload& now) { return OnUploadResumeFinished(now, false, true); });
}

void AttachmentSends::DropFailedVoiceRecordings(const std::optional<std::string>& thread_id) {
  for (const PendingUpload& item : FailedVoiceRecordings(pending_uploads_.Queue(), thread_id)) {
    std::error_code ec;
    std::filesystem::remove(item.voice_path, ec);
    ApplyPendingUploadTo(item.row_id, OnUploadDiscardTapped);
  }
}

void AttachmentSends::DropWaitingVoice(const std::optional<std::string>& thread_id) {
  if (!voice_queue_) {
    return;
  }
  for (const VoiceSendJob& job : voice_queue_->DropWaiting(thread_id)) {
    SettleLeftVoiceJob(job);
  }
}

void AttachmentSends::OnDiscardAttachmentSend(const std::string& item_id) {
  if (!item_id.empty()) {
    // A bubble's ✕ (its id): that failed item only; its staged copy goes, then the chip shows any other one.
    const PendingUpload* item = pending_uploads_.Queue().Find(item_id);
    if (!host_.Facade() || !item || item->state != PendingUploadState::Failed ||
        !item->ShowsIn(host_.ActiveThreadId())) {
      return;
    }
    if (!item->voice_path.empty()) {
      std::error_code ec;
      std::filesystem::remove(item->voice_path, ec); // a voice message's own recording (nothing was staged)
    } else if (item->record_id.empty()) {
      return; // a bubble acts only on its own staged copy
    } else {
      host_.Parts().files->DiscardOutgoingAttachment(item->record_id);
    }
    pending_uploads_.Apply(item_id, OnUploadDiscardTapped);
    RefreshAttachmentInTranscript();
    host_.SyncDisplayFromThread();
    DirtyChatTurns();
    RefreshPendingAttachmentChip(/*force=*/true);
    return;
  }
  // No id: the chip above the composer (a send left over from before a restart, or a voice recording).
  if (FailedVoiceTakesTheTap(!failed_voice_path_.empty(), failed_voice_thread_, host_.ActiveThreadId(),
                             pending_uploads_.Queue().ShowsIn(host_.ActiveThreadId()))) {
    std::error_code ec;
    std::filesystem::remove(failed_voice_path_, ec);
    failed_voice_path_.clear();
    failed_voice_thread_.clear();
    chat_.attachment_failed = false;
    chat_.attachment_draft_name = "";
    chat_.attachment_status = "";
    pending_chip_thread_.clear();
    RefreshPendingAttachmentChip(/*force=*/true);
    host_.SyncComposerInputState();
    DirtyChatChrome();
    DirtyChatHeader();
    return;
  }
  if (!host_.Facade() || failed_record_id_.empty()) {
    return;
  }
  host_.Parts().files->DiscardOutgoingAttachment(failed_record_id_);
  RefreshPendingAttachmentChip(/*force=*/true);
}

void AttachmentSends::OnCancelAttachmentSend(const std::string& item_id) {
  // A bubble's disc carries its id (only the item in flight cancels); the upload card's ✕ none.
  if (!item_id.empty()) {
    const PendingUpload* item = pending_uploads_.Queue().Find(item_id);
    if (!item || item->state != PendingUploadState::Uploading) {
      return;
    }
    if (std::chrono::steady_clock::now() < bubble_tap_guard_until_) {
      // The tap that started or retried this item, landing again on the cancel disc drawn in the same place.
      return;
    }
    if (voice_queue_) {
      if (const auto left = voice_queue_->CancelWaiting(item_id)) {
        SettleLeftVoiceJob(*left); // a voice message still waiting for its turn: it leaves the line, nothing else stops
        return;
      }
    }
  }
  if (!chat_.attachment_uploading || !send_cancel_ || send_cancel_->exchange(true)) {
    return;
  }
  // The card goes when the send stops (the upload at its next step; a direct push when it answers). The bubble's
  // disc only spins until then.
  if (!item_id.empty()) {
    pending_uploads_.Apply(item_id, OnUploadCancelTapped);
    if (pending_uploads_.Queue().Find(item_id)->ShowsIn(host_.ActiveThreadId())) {
      host_.SyncDisplayFromThread();
      DirtyChatTurns();
    }
  }
  chat_.attachment_status = ViewText("chat.attachment.cancelling").c_str();
  chat_.attachment_cancelling = true;
  DataModelHost::Instance().Dirty("chat", "attachment_status");
  DataModelHost::Instance().Dirty("chat", "attachment_cancelling");
}

void AttachmentSends::ResetUploadCard(const std::string& name) {
  if (!chat_.attachment_thumb.empty()) {
    std::error_code ec;
    std::filesystem::remove(std::string(chat_.attachment_thumb.c_str()), ec); // a copy in "picked": ours to delete
  }
  chat_.attachment_thumb = "";
  chat_.attachment_progress_width = "0%";
  chat_.attachment_ring_decor = "none";
  chat_.attachment_type_label = AttachmentTypeLabel(name, AttachmentMimeFromFilename(name)).c_str();
  chat_.attachment_cancelling = false;
}

void AttachmentSends::OnRetryAttachmentSend(const std::string& item_id) {
  // A bubble's retry carries its id (that failed item, its own staged copy); the chip above the composer none.
  const PendingUpload* item = item_id.empty() ? nullptr : pending_uploads_.Queue().Find(item_id);
  if (!item_id.empty() &&
      (!item || item->state != PendingUploadState::Failed || !item->ShowsIn(host_.ActiveThreadId()))) {
    return;
  }
  if (!item && FailedVoiceTakesTheTap(!failed_voice_path_.empty(), failed_voice_thread_, host_.ActiveThreadId(),
                                      pending_uploads_.Queue().ShowsIn(host_.ActiveThreadId()))) {
    if (host_.Facade()) {
      // Goes behind whatever is being sent (never refused for that): the chip gives way to its bubble.
      const std::string path = failed_voice_path_;
      const std::string thread_id = failed_voice_thread_;
      failed_voice_path_.clear();
      failed_voice_thread_.clear();
      EnqueueVoiceSend(path, thread_id);
    }
    return;
  }
  if (item && item->kind == PendingUploadKind::Voice && !item->voice_path.empty()) {
    EnqueueVoiceResend(item_id, item->thread_id, item->voice_path); // its own recording, nothing was staged
    return;
  }
  if (item && item->kind == PendingUploadKind::Voice) {
    EnqueueVoiceRetry(item_id, item->thread_id); // behind the recordings already waiting; never refused for being busy
    return;
  }
  // A bubble acts only on its own staged copy; the chip on the one it shows.
  const std::string record_id = item ? item->record_id : failed_record_id_;
  if (!host_.Facade() || record_id.empty()) {
    return;
  }
  if (host_.SendSlotBusy() || chat_.voice_recording) {
    UserFeedback::Fail(ViewText("chat.attach.previous_still_sending")); // a recording or another send first
    return;
  }
  const std::string thread_id = host_.ActiveThreadId();
  if (thread_id.empty()) {
    return;
  }
  StartAttachmentRetry(item_id, record_id, thread_id);
}

void AttachmentSends::StartAttachmentRetry(const std::string& item_id, const std::string& record_id,
                                           const std::string& thread_id, std::function<void(bool)> on_done) {
  chat_.attachment_failed = false;
  chat_.attachment_uploading = true;
  attachment_thread_ = thread_id;
  send_cancel_ = std::make_shared<std::atomic<bool>>(false);
  const auto cancel = send_cancel_;
  ResetUploadCard(chat_.attachment_draft_name.c_str());
  chat_.attachment_status = ViewText("chat.attachment.uploading").c_str();
  // A failed picture's bubble uploads again from 0% (the staged ciphertext is what goes; the thumbnail stays).
  const bool picture = !item_id.empty();
  if (picture) {
    bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
    pending_uploads_.Apply(item_id, OnUploadRetryTapped);
    RefreshAttachmentInTranscript();
    host_.SyncDisplayFromThread();
    DirtyChatTurns();
  }
  host_.SyncComposerInputState();
  DirtyChatChrome();
  DirtyChatHeader();
  // Same dialog as a first send when the space is full: free the oldest file, then send the staged ciphertext again.
  auto offline_stop = std::make_shared<std::atomic<bool>>(false);
  BlobQuotaRecoveryFlow::RunUploadAsync<ThreadMessage>(
      [this, thread_id, record_id, cancel, offline_stop](std::function<void(Roe<ThreadMessage>)> done) {
        host_.Parts().files->ResumeAttachmentAsync(thread_id, record_id, std::move(done),
                                                   MakeSendProgress(offline_stop), cancel);
      },
      [this, cancel, thread_id, record_id, picture, item_id, offline_stop,
       on_done = std::move(on_done)](Roe<ThreadMessage> sent) {
        if (sent) {
          NoteVoiceSendWon(*sent);
        }
        if (on_done) {
          on_done(static_cast<bool>(sent)); // the voice queue goes on (its own later UI task: after this one)
        }
        chat_.attachment_uploading = false;
        ResetUploadCard(std::string());
        chat_.attachment_status = "";
        chat_.attachment_draft_name = "";
        failed_record_id_.clear();
        host_.SyncComposerInputState();
        const bool stale_chip =
            !sent && sent.error().category == 0 && sent.error().code == OutgoingAttachmentStore::kWrongThread;
        if (picture) {
          // A resume never deletes the staged copy: while it is there the bubble stays Failed (also after a cancel of
          // the retry), with the same record; only a copy that is really gone removes it.
          bool staged = false;
          if (!sent && !stale_chip) {
            for (const auto& record : host_.Parts().files->PendingOutgoingAttachments(thread_id)) {
              staged = staged || record.id == record_id;
            }
          }
          pending_uploads_.Apply(item_id, [sent = static_cast<bool>(sent), staged](const PendingUpload& now) {
            return OnUploadResumeFinished(now, sent, staged);
          });
          RefreshAttachmentInTranscript();
          if (!sent && thread_id == host_.ActiveThreadId()) {
            host_.SyncDisplayFromThread(); // sent: the display sync below brings the real row in this same task
            DirtyChatTurns();
          }
        }
        if (!sent && !stale_chip && !cancel->load()) {
          UserFeedback::Fail(AttachmentFailureText(sent.error(), host_.Facade() && host_.Facade()->DeviceOffline(),
                                                   offline_stop->load()));
        } else if (sent && cancel->load()) {
          UserFeedback::Fail(ViewText("chat.attachment.already_sent")); // the cancel came after it reached the contact
        }
        RefreshPendingAttachmentChip(/*force=*/true); // still staged: Retry again; gone or sent: nothing shown
        if (sent) {
          host_.SyncDisplayFromThread();
          DirtyChatTurns();
          host_.SendsScrollToLatest();
          host_.UpdateSidebarPreview(sent->text);
        }
        DirtyChatChrome();
        DirtyChatHeader();
      },
      [this](const Error& quota_error) { return host_.Parts().files->PlanRelayQuotaRecovery(quota_error); },
      [this](const std::string& blob_id) { return host_.Parts().files->DeleteRelayFileById(blob_id); });
}

void AttachmentSends::StartAttachmentUpload(const std::string& path, const OutgoingPickSource source,
                                            const bool voice_file, const std::string& to_thread,
                                            const std::optional<PendingUploadKind> bubble, const uint64_t pick_serial,
                                            std::function<void(AttachmentSendOutcome)> on_finished,
                                            const bool from_picture_queue, const std::string& reuse_row) {
  // Every way out below reports once through this (a second report is ignored; a dropped callback reports at the end).
  const AttachmentSendOnce finished(std::move(on_finished));
  // A picture, a video, a file or a voice message shows as a bubble in the transcript while it is sent.
  const bool with_bubble = bubble.has_value();
  const bool picture = with_bubble && *bubble == PendingUploadKind::Picture;
  const bool video = with_bubble && *bubble == PendingUploadKind::Video;
  // Always the chat the caller names (a pick's armed chat, a recording's own): never the one open by the time this
  // runs, so nothing can land in a chat it was not chosen for.
  const std::string& thread_id = to_thread;
  // A picture queue holds the slot between its items: anyone else waits, its own next item only for a running send.
  const bool busy =
      from_picture_queue ? chat_.attachment_uploading || chat_.attachment_preparing : host_.SendSlotBusy();
  if (!from_picture_queue && !thread_id.empty() && host_.SendRefusedWhileHeld(thread_id)) {
    // B236: the chat sends nothing for now. A recording already made is kept behind Retry (never thrown away); a picked
    // file is let go.
    EndPick(pick_serial);
    if (voice_file) {
      FailVoiceKeepingRecording(reuse_row, path, thread_id);
    } else {
      release_pick_(path);
    }
    finished.Fire(ClassifyUploadOutcome(/*sent=*/false, /*cancelled=*/false, /*staged=*/false, false));
    return;
  }
  if (!host_.Facade() || thread_id.empty() || !picks_.Accept(pick_serial, busy)) {
    EndPick(pick_serial);
    if (voice_file && !thread_id.empty()) {
      // A finished recording is never thrown away: it waits behind Retry (the queue's job: its own bubble's), and the
      // pill says why.
      FailVoiceKeepingRecording(reuse_row, path, thread_id);
      UserFeedback::Fail(ViewText("chat.attach.previous_still_sending"));
      finished.Fire(ClassifyUploadOutcome(/*sent=*/false, /*cancelled=*/false, /*staged=*/false, false));
      return;
    }
    if (!from_picture_queue) {
      release_pick_(path); // a queue's file stays the queue's: it releases each one once
    }
    if (busy) {
      // The entries are greyed meanwhile, so this is the safety net: never drop a pick without a word.
      UserFeedback::Fail(ViewText("chat.attach.previous_still_sending"));
    }
    RefreshPickOverlay();
    finished.Fire(ClassifyUploadOutcome(/*sent=*/false, /*cancelled=*/false, /*staged=*/false, false));
    return;
  }
  if (!reuse_row.empty() && !pending_uploads_.Queue().Find(reuse_row)) {
    // The queue's job whose bubble is gone (a lock, a reset): nothing to show or send; the recording goes.
    std::error_code ec;
    std::filesystem::remove(path, ec);
    finished.Fire(ClassifyUploadOutcome(/*sent=*/false, /*cancelled=*/true, /*staged=*/false, false));
    return;
  }
  if (voice_file && failed_voice_path_ == path) {
    failed_voice_path_.clear(); // this attempt is the retry
    failed_voice_thread_.clear();
  }
  // A failed picture still shown in its chat gives way to this send (its staged copy stays, as the chip's did). Not
  // to a picture queue's own item: its failed ones stay with Retry until the queue has ended (each send has its row).
  for (const PendingUpload& item : std::vector<PendingUpload>(pending_uploads_.Queue().Items())) {
    if (from_picture_queue || voice_file) {
      break; // a voice message leaves every failed bubble as it is: each keeps its own Retry and ✕
    }
    if (pending_uploads_.Apply(item.row_id, OnOtherAttachmentStarted) && item.ShowsIn(host_.ActiveThreadId()) &&
        host_.MessagingIsReady()) {
      host_.SyncDisplayFromThread();
      DirtyChatTurns();
    }
  }
  // What is staged in this chat already: a bubble's failure keeps the new record's id (its Retry / Discard act on that
  // copy, never on an older one the chip shows later).
  std::vector<std::string> staged_ids_before;
  if (voice_file || with_bubble) {
    for (const auto& record : host_.Parts().files->PendingOutgoingAttachments(thread_id)) {
      staged_ids_before.push_back(record.id);
    }
  }
  const size_t staged_before = staged_ids_before.size();

  chat_.attachment_uploading = true;
  chat_.attachment_failed = false;
  attachment_thread_ = thread_id;
  failed_record_id_.clear();
  send_cancel_ = std::make_shared<std::atomic<bool>>(false);
  const auto cancel = send_cancel_;
  const std::string shown_name = DisplayNameFromPickedPath(path); // a content:// URI is not a name
  chat_.attachment_draft_name = (shown_name.empty() ? PathToUtf8(PathFromUtf8(path).filename()) : shown_name).c_str();
  ResetUploadCard(chat_.attachment_draft_name.c_str());
  chat_.status = ViewText("chat.attachment.uploading").c_str();
  chat_.attachment_status = ViewText("chat.attachment.uploading").c_str();
  // This send's own bubble (its id: every later event of this send goes to it, never to "the first row"); a video's is
  // made when its poster is in.
  const auto bubble_row = std::make_shared<std::string>();
  if (picture) {
    // The bubble at once, sized from the file's head (only the head is read here); a head that cannot be read here
    // (an Android content:// pick) gives 4:3 until the worker has the real size.
    std::optional<PicturePixels> upright;
    if (const auto header = ReadImageHeader(path)) {
      upright = UprightPixels(header->width, header->height, header->exif_orientation);
    }
    bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
    PendingUpload item = StartPendingUpload(++pending_upload_serial_, thread_id, upright);
    *bubble_row = item.row_id;
    ApplyPendingUpload({std::move(item), {}});
    host_.SendsScrollToLatest(); // as a text send does
  } else if (with_bubble && *bubble == PendingUploadKind::File) {
    // The file's bubble at once: its name now, its size once the preparation has read it.
    PendingUpload file = StartPendingUpload(++pending_upload_serial_, thread_id, std::nullopt, PendingUploadKind::File);
    file.title = chat_.attachment_draft_name.c_str();
    *bubble_row = file.row_id;
    bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
    ApplyPendingUpload({std::move(file), {}});
    host_.SendsScrollToLatest();
  } else if (with_bubble && *bubble == PendingUploadKind::Voice && !reuse_row.empty()) {
    *bubble_row = reuse_row; // made when the recording was finished (it waited for its turn); only its percent is new
  } else if (with_bubble && *bubble == PendingUploadKind::Voice) {
    // The voice bubble at once, the finished one's size: its length is in the recording's name.
    PendingUpload voice =
        StartPendingUpload(++pending_upload_serial_, thread_id, std::nullopt, PendingUploadKind::Voice);
    voice.title = (std::filesystem::path(path).filename().string()).c_str();
    *bubble_row = voice.row_id;
    bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
    ApplyPendingUpload({std::move(voice), {}});
    host_.SendsScrollToLatest();
  } else if (video) {
    // A video's bubble waits for its poster (so its size never changes); no card meanwhile, the overlay instead.
    video_bubble_thread_ = thread_id;
    RefreshAttachmentInTranscript();
    ShowPick(pick_serial);
  }
  if (!video) {
    EndPick(pick_serial); // the file's bubble is up (a picture's choice ended its pick already)
  }
  host_.SyncComposerInputState();
  DirtyChatChrome();
  DirtyChatHeader();

  const auto finish_uploading = [this, pick_serial, cancel]() {
    if (send_cancel_ != cancel) {
      return; // the overlay's Cancel let this send go already (another may run now): its state is not ours
    }
    chat_.attachment_uploading = false;
    video_bubble_thread_.clear();
    EndPick(pick_serial); // a video that failed or was cancelled before its bubble: the overlay goes
    ResetUploadCard(std::string());
    chat_.attachment_draft_name = "";
    chat_.attachment_status = "";
    chat_.status = "";
    host_.SyncComposerInputState();
    DirtyChatChrome();
    DirtyChatHeader();
  };

  // Reading, decoding and shrinking a photo is blocking work: off the UI thread, reply on it.
  const AttachmentLimits limits = host_.Parts().files->CurrentAttachmentLimits();
  const std::string scratch_dir = (std::filesystem::path(host_.Facade()->ProfileDataDir()) / "picked").string();
  const std::string shown_title = chat_.attachment_draft_name.c_str();
  AppRuntime::PostWorkerNormal([this, thread_id, path, source, limits, scratch_dir, finish_uploading, voice_file,
                                staged_before, staged_ids_before, cancel, picture, video, with_bubble, bubble_row,
                                shown_title, pick_serial, finished, from_picture_queue,
                                session = host_.MessagingSession()]() {
    if (video) {
      // The poster first, then the bubble, once: its size is known before it is drawn.
      const UploadThumbnail poster = WriteVideoPosterThumbnail(path, scratch_dir);
      AppRuntime::PostUI([this, thread_id, cancel, poster, shown_title, pick_serial, session, bubble_row,
                          from_picture_queue]() {
        // Still the pick that started it (not ended by Cancel, the lock, a sign-out or the chat deleted; a queue's
        // item has no pick), in the same messaging session, and this send not cancelled or replaced: only then is the
        // bubble built.
        const bool pick_current = from_picture_queue || picks_.IsCurrent(pick_serial);
        EndPick(pick_serial); // the bubble (or nothing) replaces the overlay
        const auto remove_poster = [&poster]() {
          if (!poster.path.empty()) {
            std::error_code ec;
            std::filesystem::remove(poster.path, ec);
          }
        };
        if (!pick_current || session != host_.MessagingSession() || send_cancel_ != cancel || cancel->load()) {
          remove_poster(); // no bubble, and the plaintext poster goes
          if (send_cancel_ == cancel) {
            cancel->store(true); // the pick is over: its video is not sent either
            video_bubble_thread_.clear();
            RefreshAttachmentInTranscript();
          }
          return;
        }
        video_bubble_thread_.clear();
        std::optional<PicturePixels> size;
        if (poster.width > 0 && poster.height > 0) {
          size = PicturePixels{poster.width, poster.height};
        }
        PendingUpload item = StartPendingUpload(++pending_upload_serial_, thread_id, size, PendingUploadKind::Video);
        item.title = shown_title;
        if (host_.MessagingIsReady() && !host_.MessagingReady()) {
          remove_poster(); // locked meanwhile: the plaintext goes, the frame keeps its size
        } else {
          item.thumb_path = poster.path;
        }
        bubble_tap_guard_until_ = std::chrono::steady_clock::now() + kBubbleTapGuard;
        *bubble_row = item.row_id;
        ApplyPendingUpload({std::move(item), {}});
        if (thread_id == host_.ActiveThreadId()) {
          host_.SendsScrollToLatest();
        }
      });
    }
    if (picture) {
      // The bubble's thumbnail first, before the picture is prepared, so it replaces the grey placeholder early.
      const UploadThumbnail bubble = WritePickedPictureThumbnail(path, scratch_dir, limits.max_original_image_bytes);
      AppRuntime::PostUI([this, bubble_row, bubble]() {
        const std::string row_id = *bubble_row; // read on the UI thread, where it was written
        if (!pending_uploads_.Queue().Find(row_id)) {
          if (!bubble.path.empty()) {
            std::error_code ec;
            std::filesystem::remove(bubble.path, ec); // its row is gone (given way, the lock, a reset)
          }
          return;
        }
        if (bubble.width > 0 && bubble.height > 0) {
          ApplyPendingUploadTo(row_id, [size = PicturePixels{bubble.width, bubble.height}](const PendingUpload& now) {
            return OnUploadSizeRead(now, size);
          });
        }
        if (!bubble.path.empty()) {
          // The app locked meanwhile: the plaintext goes at once and the placeholder stays.
          const bool locked = host_.MessagingIsReady() && !host_.MessagingReady();
          ApplyPendingUploadTo(row_id, [&bubble, locked](const PendingUpload& now) {
            return OnUploadThumbnail(now, bubble.path, locked);
          });
        }
      });
    }
    auto prepared = PrepareOutgoingAttachment(path, limits, source, scratch_dir);
    // The card's small picture: not for a picture, whose bubble is in the transcript.
    std::string thumb = prepared && !voice_file && !with_bubble
                            ? WriteUploadThumbnail(path, *prepared, scratch_dir).path
                            : std::string();
    if (!from_picture_queue) {
      release_pick_(path); // read by now (and kept as a CAS copy once sent); a queue's file is the queue's
    }
    AppRuntime::PostUI([this, thread_id, path, finish_uploading, voice_file, staged_before, staged_ids_before, cancel,
                        thumb, with_bubble, picture, bubble_row, finished, from_picture_queue,
                        prepared = std::move(prepared)]() mutable {
      if (send_cancel_ != cancel) {
        // Let go by the overlay's Cancel (another send may run now): nothing of this one goes on.
        if (!thumb.empty()) {
          std::error_code ec;
          std::filesystem::remove(thumb, ec);
        }
        finished.Fire(ClassifyUploadOutcome(/*sent=*/false, /*cancelled=*/true, /*staged=*/false, false));
        return;
      }
      if (chat_.attachment_uploading && send_cancel_ == cancel && prepared) {
        chat_.attachment_thumb = thumb.c_str(); // the card shows it; ResetUploadCard deletes it
        chat_.attachment_type_label = AttachmentTypeLabel(prepared->filename, prepared->mime).c_str();
        DataModelHost::Instance().Dirty("chat", "attachment_thumb");
        DataModelHost::Instance().Dirty("chat", "attachment_type_label");
      } else if (!thumb.empty()) {
        std::error_code ec;
        std::filesystem::remove(thumb, ec);
      }
      if (with_bubble && prepared && !picture && send_cancel_ == cancel) {
        // A file / video bubble: the name it goes under and its size, now known.
        ApplyPendingUploadTo(*bubble_row,
                             [title = prepared->filename, size = FormatAttachmentByteSize(prepared->bytes.size())](
                                 const PendingUpload& now) { return OnUploadDetails(now, title, size); });
      }
      if (!prepared) {
        finish_uploading();
        if (with_bubble && !voice_file) {
          // Nothing was staged: the bubble goes; the pill says why unless the person had cancelled.
          ApplyPendingUploadTo(*bubble_row, [](const PendingUpload& now) {
            return OnUploadSendFinished(now, UploadSendOutcome::FailedNotStaged);
          });
        }
        if (!(with_bubble && cancel->load())) {
          UserFeedback::Fail(UserErrorText(prepared.error()));
        }
        if (voice_file) {
          // Not read: the recording is the only copy. Its own bubble keeps it behind Retry (it goes when the file is
          // empty or gone, or the person had cancelled).
          FailVoiceKeepingRecording(*bubble_row, path, thread_id);
          RefreshPendingAttachmentChip(/*force=*/true);
        }
        finished.Fire(ClassifyUploadOutcome(/*sent=*/false, cancel->load(), /*staged=*/false, false));
        return;
      }
      // The bytes go to the hub once (moved: no second whole-file copy here). If the space is full the dialog's
      // retry sends the staged ciphertext (resume), so nothing is kept here after the first attempt.
      auto attachment = std::make_shared<OutgoingAttachment>(std::move(*prepared));
      auto attempts = std::make_shared<int>(0);
      auto offline_stop = std::make_shared<std::atomic<bool>>(false); // set when the progress stopped it for offline
      BlobQuotaRecoveryFlow::RunUploadAsync<ThreadMessage>(
          [this, thread_id, attachment, attempts, cancel, staged_ids_before,
           offline_stop](std::function<void(Roe<ThreadMessage>)> done) {
            if ((*attempts)++ == 0) {
              host_.Parts().files->SendAttachmentAsync(thread_id, std::move(*attachment), std::move(done),
                                                       MakeSendProgress(offline_stop), cancel);
              return;
            }
            // This send's own staged copy (not one left by an earlier send in this chat).
            std::string own;
            for (const auto& record : host_.Parts().files->PendingOutgoingAttachments(thread_id)) {
              if (std::find(staged_ids_before.begin(), staged_ids_before.end(), record.id) == staged_ids_before.end()) {
                own = record.id;
              }
            }
            if (own.empty()) {
              done(Error("The attachment is no longer staged").WithUser(ViewText("chat.attachment.pick_again")));
              return;
            }
            host_.Parts().files->ResumeAttachmentAsync(thread_id, own, std::move(done), MakeSendProgress(offline_stop),
                                                       cancel);
          },
          [this, thread_id, path, finish_uploading, voice_file, staged_before, staged_ids_before, cancel, with_bubble,
           offline_stop, bubble_row, finished, from_picture_queue](Roe<ThreadMessage> sent) {
            if (send_cancel_ != cancel && !voice_file) {
              finished.Fire(
                  ClassifyUploadOutcome(static_cast<bool>(sent), /*cancelled=*/true, /*staged=*/false, false));
              return; // let go by the overlay's Cancel: another send may own the screen now
            }
            finish_uploading();
            const bool cancelled = !sent && cancel->load(); // nothing was sent and nothing is kept: no message
            // This send's own staged copy, if it failed after staging (not one left by an earlier send in this chat).
            std::string new_record;
            if (!sent && !cancelled && (with_bubble || voice_file)) {
              for (const auto& record : host_.Parts().files->PendingOutgoingAttachments(thread_id)) {
                if (std::find(staged_ids_before.begin(), staged_ids_before.end(), record.id) ==
                    staged_ids_before.end()) {
                  new_record = record.id;
                }
              }
            }
            const AttachmentSendOutcome ended =
                ClassifyUploadOutcome(static_cast<bool>(sent), cancelled, !new_record.empty(),
                                      !sent && IsAttachmentRateLimited(sent.error()));
            if (voice_file && sent) {
              NoteVoiceSendWon(*sent);
            }
            finished.Fire(ended);
            // A voice message refused by the send pace goes again from the queue: its bubble keeps waiting, its file
            // stays. Any other voice failure with nothing staged keeps its recording behind its own bubble's Retry.
            const bool voice_waits = voice_file && ended == AttachmentSendOutcome::RateLimited;
            const bool voice_keeps = voice_file && ended == AttachmentSendOutcome::FailedNotStaged;
            if (with_bubble && !voice_waits && !voice_keeps) {
              // Sent: the bubble goes here and the real row comes with the display sync below, in this same task.
              const UploadSendOutcome outcome = sent                  ? UploadSendOutcome::Sent
                                                : cancelled           ? UploadSendOutcome::Cancelled
                                                : !new_record.empty() ? UploadSendOutcome::FailedStaged
                                                                      : UploadSendOutcome::FailedNotStaged;
              ApplyPendingUploadTo(
                  *bubble_row,
                  [outcome, new_record](const PendingUpload& now) {
                    PendingUploadStep step = OnUploadSendFinished(now, outcome);
                    step.next.record_id = new_record;
                    return step;
                  },
                  /*redraw=*/!sent);
            }
            if (voice_file && cancelled) {
              std::error_code ec;
              std::filesystem::remove(path, ec);
            } else if (voice_file) {
              // The recording's file goes once the message is out or its encrypted copy is staged for a retry; a send
              // refused before staging (the rate limit, for one) keeps it, with a Retry / Discard of its own.
              const size_t staged_after = host_.Parts().files->PendingOutgoingAttachments(thread_id).size();
              switch (DecideVoiceSendSettle(ended, static_cast<bool>(sent), staged_before, staged_after)) {
                case VoiceSendSettle::QueueKeeps:
                  break;
                case VoiceSendSettle::DeleteFileRemoveBubble:
                  ApplyPendingUploadTo(*bubble_row, [](const PendingUpload& now) {
                    return OnUploadSendFinished(now, UploadSendOutcome::FailedNotStaged);
                  });
                  [[fallthrough]];
                case VoiceSendSettle::DeleteFile: {
                  std::error_code ec;
                  std::filesystem::remove(path, ec);
                  break;
                }
                case VoiceSendSettle::KeepBehindRetry:
                  FailVoiceKeepingRecording(*bubble_row, path, thread_id);
                  break;
              }
            }
            if (!sent) {
              // A queue's item refused by the send pace says nothing: the queue sends it again shortly.
              const bool queue_retries =
                  (from_picture_queue || voice_file) && ended == AttachmentSendOutcome::RateLimited;
              if (!cancelled && !queue_retries) {
                UserFeedback::Fail(AttachmentFailureText(
                    sent.error(), host_.Facade() && host_.Facade()->DeviceOffline(), offline_stop->load()));
              }
              RefreshPendingAttachmentChip(/*force=*/true); // a kept ciphertext shows Retry
              return;
            }
            if (cancel->load()) {
              UserFeedback::Fail(
                  ViewText("chat.attachment.already_sent")); // the cancel came after it reached the contact
            }
            host_.SyncDisplayFromThread();
            if (with_bubble) {
              DirtyChatTurns();
            }
            if (thread_id == host_.ActiveThreadId()) {
              host_.SendsScrollToLatest();
              host_.UpdateSidebarPreview(sent->text);
            }
          },
          [this](const Error& quota_error) { return host_.Parts().files->PlanRelayQuotaRecovery(quota_error); },
          [this](const std::string& blob_id) { return host_.Parts().files->DeleteRelayFileById(blob_id); });
    });
  });
}

} // namespace pp::dude::present
