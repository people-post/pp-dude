#include "present/chat/AttachmentOpener.h"

#include "common/Utilities.h"
#include "common/runtime/AppRuntime.h"
#include "core/base/PathUtf8.h"
#include "delivery/ChatPayloadCodec.h"
#include "messaging/AttachmentCache.h"
#include "messaging/hub/ConversationsFacade.h"
#include "messaging/voice/AudioFilePlayer.h"
#include "messaging/voice/VoiceSupport.h"
#include "platform/NativeFileDialog.h"
#include "platform/PlatformOpenFile.h"
#include "platform/PlatformShareFile.h"
#include "platform/SavedFileCopy.h"
#include "platform/os/OsDownloadMark.h"
#include "platform/os/OsFolderName.h"
#include "platform/ui/RmlUi_Backend.h"
#include "present/CardFileNote.h"
#include "present/chat/ChatMenus.h"
#include "present/document/DocumentBytes.h"
#include "present/picture/ProfilePhoto.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"

#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>

namespace pp::dude::present {

AttachmentOpener::AttachmentOpener(AttachmentOpenerHost& host, const ShellFeedbackPorts& feedback,
                                   const ReaderPagePorts& readers)
    : host_(host), feedback_(feedback), readers_(readers) {
  redirectLogger("ChatController"); // its lines stay where they were before the opener was its own part

  // Desktop "Save as" of a received attachment (DEV/PLAN-received-file-save-as.md): AttachmentSaveFlow decides, these
  // are its ports. Only "saved / cancelled / failed" and the size go to the log, never a name or a path.
  AttachmentSavePorts save_ports;
  save_ports.choose_path = [](const std::string& suggested_name, std::function<void(SaveChoice)> done) {
    ChooseSavePath(Backend::GetWindow(), suggested_name, DefaultSaveFolder(),
                   [done = std::move(done)](const SavePathResult& result) {
                     SaveChoice choice;
                     choice.path = result.path;
                     choice.kind = result.kind == SavePathResult::Kind::Chosen      ? SaveChoice::Kind::Chosen
                                   : result.kind == SavePathResult::Kind::Cancelled ? SaveChoice::Kind::Cancelled
                                                                                    : SaveChoice::Kind::Unavailable;
                     done(std::move(choice));
                   });
  };
  save_ports.post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); };
  save_ports.post_worker = [](std::function<void()> task) { AppRuntime::PostWorkerNormal(std::move(task)); };
  save_ports.view_path = [this](const std::string& thread_id,
                                const std::string& message_id) -> std::optional<std::string> {
    ChatFiles* files = host_.Parts().files;
    return files ? files->AttachmentOpenPathForMessage(thread_id, message_id) : std::nullopt;
  };
  save_ports.copy = [this](const std::string& from, const std::string& to) {
    const auto copied = CopyFileInChunks(from, to);
    if (copied) {
      std::error_code ec;
      log().info << "attachment save: copied " << std::filesystem::file_size(PathFromUtf8(to), ec) << " bytes";
    }
    return static_cast<bool>(copied);
  };
  save_ports.mark_downloaded = [this](const std::string& path) {
    if (!os::MarkFileAsDownloaded(path)) {
      log().warning << "attachment save: the downloaded mark was not set";
    }
  };
  save_ports.folder_name = [](const std::string& folder) { return os::FolderDisplayName(folder); };
  save_ports.ok = [](const std::string& text) { UserFeedback::Ok(text); };
  save_ports.fail = [](const std::string& text) { UserFeedback::Fail(text); };
  save_flow_ = std::make_unique<AttachmentSaveFlow>(std::move(save_ports));

  // Phones' "Share…": the view handed to the system share sheet through share_file_ (deletes nothing).
  share_file_ = [](const std::string& path, const std::string& mime, const ShareAnchor anchor) {
    return PlatformShareFile(Backend::GetWindow(), path, mime, anchor);
  };
  AttachmentSharePorts share_ports;
  share_ports.post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); };
  share_ports.post_worker = [](std::function<void()> task) { AppRuntime::PostWorkerNormal(std::move(task)); };
  share_ports.view_path = [this](const std::string& thread_id,
                                 const std::string& message_id) -> std::optional<std::string> {
    ChatFiles* files = host_.Parts().files;
    return files ? files->AttachmentOpenPathForMessage(thread_id, message_id) : std::nullopt;
  };
  share_ports.share = [this](const std::string& path, const std::string& mime, const int x, const int y) {
    return share_file_ && share_file_(path, mime, ShareAnchor{static_cast<float>(x), static_cast<float>(y), 1.f, 1.f});
  };
  share_ports.fail = [](const std::string& text) { UserFeedback::Fail(text); };
  share_flow_ = std::make_unique<AttachmentShareFlow>(std::move(share_ports));

  // A text, Markdown or PDF file read in the app (projects/in-app-reader): the message's declared facts, the stored
  // copy's size and its plaintext in memory, all on a worker; never a view file. Only sizes and outcomes are logged.
  AttachmentReadPorts read_ports;
  read_ports.post_ui = [](std::function<void()> task) { AppRuntime::PostUI(std::move(task)); };
  read_ports.post_worker = [](std::function<void()> task) { AppRuntime::PostWorkerNormal(std::move(task)); };
  read_ports.facts = [this](const std::string& thread_id,
                            const std::string& message_id) -> std::optional<AttachmentReadFacts> {
    ConversationsFacade* facade = host_.Facade();
    if (!facade) {
      return std::nullopt;
    }
    const auto message = facade->GetMessage(thread_id, message_id);
    if (!message || !*message) {
      return std::nullopt;
    }
    auto fields = ChatPayloadCodec::DecodeAttachmentJson((*message)->payload_json);
    if (!fields || fields->content_hash.empty()) {
      return std::nullopt;
    }
    AttachmentReadFacts facts;
    facts.mime = fields->mime;
    facts.filename = fields->filename;
    facts.declared_bytes = fields->byte_length;
    facts.content_hash = std::move(fields->content_hash);
    return facts;
  };
  read_ports.stored_bytes = [this](const std::vector<uint8_t>& content_hash) -> uint64_t {
    ChatFiles* files = host_.Parts().files;
    return files ? files->AttachmentStoredBytes(content_hash) : 0;
  };
  read_ports.plaintext = [this](const std::vector<uint8_t>& content_hash) -> Roe<ByteVector> {
    ChatFiles* files = host_.Parts().files;
    if (!files) {
      return Error("messaging is not ready");
    }
    return files->StoredAttachmentPlaintext(content_hash);
  };
  read_ports.decode_picture = DecodeViewerPicture;
  read_ports.show = [this](ReadDocument document) {
    log().info << "attachment read: " << document.blocks.size() << " blocks"
               << (document.note_key.empty() ? "" : ", note ") << document.note_key;
    if (readers_.open_document) {
      readers_.open_document(std::move(document));
    }
  };
  read_ports.show_picture = [this](ReadPicture picture) {
    const DocumentSource source = picture.source;
    if (picture.pixels) {
      log().info << "picture read: " << picture.pixels->width << "x" << picture.pixels->height << " of "
                 << picture.pixels->full_width << "x" << picture.pixels->full_height;
    } else {
      log().info << "picture read: note " << picture.note_key;
    }
    PictureViewCallbacks callbacks;
    callbacks.open_elsewhere = [this, source]() { OpenElsewhere(source); };
    if (PlatformCanShareFile()) {
      callbacks.share = [this, source](const int x, const int y) {
        if (source.thread_id == host_.ActiveThreadId()) {
          Share(source.message_id, ui::Vector2i(x, y));
        }
      };
    }
    if (readers_.open_picture) {
      readers_.open_picture(std::move(picture), std::move(callbacks));
    }
    EndPictureSpinner(source.message_id); // the viewer is up over it
  };
  read_ports.fail = [this](const std::string& message_id, const std::string& text) {
    EndPictureSpinner(message_id);
    UserFeedback::Fail(text);
  };
  read_flow_ = std::make_unique<AttachmentReadFlow>(std::move(read_ports));
}

void AttachmentOpener::BeginDrawing(const std::string& thread_id) {
  const bool another_chat = drawn_attachments_thread_ != thread_id;
  drawn_attachments_.clear();
  drawn_attachments_thread_ = thread_id;
  if (another_chat) {
    ForgetCardViews();
    save_flow_->ReleaseChoosing(); // a save dialog that never answered must not outlive the chat it was for
  }
}

void AttachmentOpener::OpenPicture(const std::string& message_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty() ||
      opening_message_ids_.count(message_id) != 0) {
    return;
  }
  // An AI question's picture: its stored copy opens in the same system viewer (the chat's picture path below finds a
  // received or sent attachment, which an AI question is not).
  if (host_.OpenerOpensAiPicture(message_id)) {
    return;
  }
  if (!readers_.open_picture) {
    // No viewer (a build or a host without one): the system viewer, as before ir3.
    if (feedback_.mount_photo_preview && photo_preview_.Begin(message_id)) {
      feedback_.mount_photo_preview(PhotoPreviewRml());
    }
    Open(message_id);
    return;
  }
  if (read_flow_->Reading(message_id)) {
    return; // a second tap waits for the first
  }
  // A spinner in this frame (B203: no picture under it, the bubble only has the small preview); the viewer opens over
  // it with the full picture, read from the message's stored copy and decoded on a worker (ir3).
  if (feedback_.mount_photo_preview && photo_preview_.Begin(message_id)) {
    feedback_.mount_photo_preview(PhotoPreviewRml());
  }
  if (!read_flow_->Begin(host_.ActiveThreadId(), message_id, AttachmentReadKind::Picture)) {
    EndPictureSpinner(message_id);
  }
}

void AttachmentOpener::EndPictureSpinner(const std::string& message_id) {
  if (photo_preview_.Finish(message_id) && feedback_.mount_photo_preview) {
    // On the next frame, so what opened over it is already presenting.
    AppRuntime::PostUI([this]() { feedback_.mount_photo_preview(std::string()); });
  }
}

void AttachmentOpener::ForgetReads() {
  read_flow_->Forget();
  ForgetCardViews();
  if (photo_preview_.Clear() && feedback_.mount_photo_preview) {
    feedback_.mount_photo_preview(std::string());
  }
}

namespace {

std::optional<DrawnAttachment> DescribeDrawnAttachment(const ThreadMessage& message,
                                                       const TranscriptAttachmentView& view, const bool voice_bubbles,
                                                       const int voice_max_seconds) {
  auto fields = ChatPayloadCodec::DecodeAttachmentJson(message.payload_json);
  if (!fields) {
    return std::nullopt;
  }
  DrawnAttachment drawn;
  drawn.kind = KindOfAttachment(fields->mime, fields->filename, fields->byte_length, voice_max_seconds, voice_bubbles);
  drawn.ready = view.state == AttachmentDownloadState::Ready;
  drawn.mime = fields->mime;
  drawn.suggested_name = SuggestedSaveName(fields->filename, fields->mime);
  return drawn;
}

} // namespace

void AttachmentOpener::Remember(const ThreadMessage& message, const TranscriptAttachmentView& view,
                                const bool voice_bubbles, const int voice_max_seconds) {
  if (auto drawn = DescribeDrawnAttachment(message, view, voice_bubbles, voice_max_seconds)) {
    drawn_attachments_[message.id] = std::move(*drawn);
  }
}

std::optional<DrawnAttachment> AttachmentOpener::LookUp(const std::string& message_id) {
  if (!host_.Facade()) {
    return std::nullopt;
  }
  const auto message = host_.Facade()->GetMessage(host_.ActiveThreadId(), message_id);
  const TranscriptFacts facts = host_.Facade()->TranscriptFactsFor();
  if (!message || !*message || !facts.attachment) {
    return std::nullopt;
  }
  return DescribeDrawnAttachment(**message, facts.attachment(**message), VoicePlaybackSupported(),
                                 host_.Parts().files->CurrentAttachmentLimits().voice_max_seconds);
}

std::optional<DrawnAttachment> AttachmentOpener::DrawnOf(const std::string& message_id) const {
  if (drawn_attachments_thread_.empty() || drawn_attachments_thread_ != host_.ActiveThreadId()) {
    return std::nullopt;
  }
  const auto found = drawn_attachments_.find(message_id);
  return found == drawn_attachments_.end() ? std::nullopt : std::optional<DrawnAttachment>(found->second);
}

void AttachmentOpener::Tap(const std::string& message_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty()) {
    return;
  }
  const std::optional<DrawnAttachment> drawn = DrawnOf(message_id);
  if (!drawn) {
    // Not drawn (chat just switched): a file the app reads is looked up (it never goes to another app by itself);
    // for anything else nothing is known to decide with, as before.
    const std::optional<DrawnAttachment> looked = LookUp(message_id);
    if (looked && looked->kind == AttachmentExitKind::Document && looked->ready) {
      Read(message_id);
      return;
    }
    if (looked && looked->kind == AttachmentExitKind::Picture && looked->ready) {
      OpenPicture(message_id);
      return;
    }
    if (looked && looked->kind == AttachmentExitKind::CardFile && looked->ready) {
      OpenCardFile(message_id);
      return;
    }
    Open(message_id);
    return;
  }
  switch (DecideAttachmentTap(CurrentAttachmentLayout(), drawn->kind, drawn->ready, host_.OpenerPlaysSoundFiles(),
                              save_flow_->Busy())) {
    case AttachmentTap::Read:
      Read(message_id);
      return;
    case AttachmentTap::ViewPicture:
      OpenPicture(message_id);
      return;
    case AttachmentTap::OpenCard:
      OpenCardFile(message_id);
      return;
    case AttachmentTap::Open:
    case AttachmentTap::PlayInApp: // a sound card drawn as a file row: today's path, never a save dialog
      Open(message_id);
      return;
    case AttachmentTap::Save:
      SaveAs(message_id);
      return;
    case AttachmentTap::NotReady:
      UserFeedback::Fail(ViewText("chat.attachment.not_ready"));
      return;
    case AttachmentTap::Ignore:
      return;
  }
}

void AttachmentOpener::SaveAs(const std::string& message_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty()) {
    return;
  }
  std::optional<DrawnAttachment> drawn = DrawnOf(message_id);
  if (!drawn) {
    drawn = LookUp(message_id); // not drawn (chat just switched): look this one message up, assume nothing
  }
  if (!drawn) {
    return; // no such attachment any more
  }
  (void)save_flow_->Begin(host_.ActiveThreadId(), message_id, drawn->suggested_name, drawn->ready);
}

void AttachmentOpener::Share(const std::string& message_id, const ui::Vector2i position) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty()) {
    return;
  }
  std::optional<DrawnAttachment> drawn = DrawnOf(message_id);
  if (!drawn) {
    drawn = LookUp(message_id); // not drawn (chat just switched): look this one message up, assume nothing
  }
  if (!drawn) {
    return; // no such attachment any more
  }
  (void)share_flow_->Begin(host_.ActiveThreadId(), message_id, drawn->mime, drawn->ready, position.x, position.y);
}

void AttachmentOpener::Read(const std::string& message_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty()) {
    return;
  }
  (void)read_flow_->Begin(host_.ActiveThreadId(), message_id);
}

void AttachmentOpener::OpenCardFile(const std::string& message_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty()) {
    return;
  }
  if (!opening_message_ids_.insert(message_id).second) {
    return; // a second tap waits for the first
  }
  const std::string thread_id = host_.ActiveThreadId();
  // The lookup and the decrypt of the stored copy are blocking work: off the UI thread.
  AppRuntime::PostWorkerNormal([this, thread_id, message_id]() {
    std::optional<std::string> text = ReadCardFileText(thread_id, message_id);
    AppRuntime::PostUI([this, thread_id, message_id, text = std::move(text)]() {
      opening_message_ids_.erase(message_id);
      if (thread_id != host_.ActiveThreadId()) {
        return; // another chat now: nothing pops up over it
      }
      if (!text) {
        UserFeedback::Fail(ViewText("chat.attachment.open_failed"));
        return;
      }
      std::string save_label;
      std::function<void()> save;
      if (CurrentAttachmentLayout() == AttachmentLayout::Desktop) {
        save_label = ViewText("chat.menu.save_as");
        save = [this, message_id]() { SaveAs(message_id); };
      }
      host_.OpenerOfferCardFile(*text, save_label, std::move(save));
    });
  });
}

std::optional<TranscriptCardFile> AttachmentOpener::CardFileFaceOf(const std::string& message_id,
                                                                   const CardFilePerson& person) {
  if (const auto found = card_views_.find(message_id); found != card_views_.end()) {
    return found->second ? CardFileFace(*found->second, person) : std::nullopt;
  }
  const bool readable = host_.Facade() != nullptr || static_cast<bool>(card_read_for_test_);
  if (!host_.MessagingIsReady() || !readable || message_id.empty() || !card_reads_.insert(message_id).second) {
    return std::nullopt;
  }
  const std::string thread_id = host_.ActiveThreadId();
  AppRuntime::PostWorkerNormal([this, thread_id, message_id, epoch = card_reads_epoch_, read = card_read_for_test_]() {
    const std::optional<std::string> text =
        read ? read(thread_id, message_id) : ReadCardFileText(thread_id, message_id);
    std::optional<CardView> view =
        text && !text->empty() ? ReadCardFileView(*text, pp::util::NowUnixMs()) : std::nullopt;
    AppRuntime::PostUI([this, thread_id, message_id, epoch, view = std::move(view)]() mutable {
      if (epoch != card_reads_epoch_) {
        return; // another chat, or the lock: this read is not kept
      }
      card_reads_.erase(message_id);
      card_views_[message_id] = std::move(view);
      // One redraw for the reads a drawing started: when the last of them ends (many card files, one sync).
      if (card_reads_.empty() && thread_id == host_.ActiveThreadId()) {
        host_.SyncDisplayFromThread();
      }
    });
  });
  return std::nullopt;
}

void AttachmentOpener::ForgetCardViews() {
  card_views_.clear();
  card_reads_.clear();
  ++card_reads_epoch_;
}

std::optional<std::string> AttachmentOpener::ReadCardFileText(const std::string& thread_id,
                                                              const std::string& message_id) {
  ConversationsFacade* facade = host_.Facade();
  ChatFiles* files = host_.Parts().files;
  if (!facade || !files) {
    return std::nullopt;
  }
  const auto message = facade->GetMessage(thread_id, message_id);
  if (!message || !*message) {
    return std::nullopt;
  }
  auto fields = ChatPayloadCodec::DecodeAttachmentJson((*message)->payload_json);
  if (!fields || fields->content_hash.empty()) {
    return std::nullopt;
  }
  // Never read whole when it is too large to be a card: the note says it does not read.
  if (fields->byte_length > kMaxCardFileBytes ||
      files->AttachmentStoredBytes(fields->content_hash) > kMaxCardFileBytes + kReadStoredOverheadSlack) {
    log().info << "card file: over " << kMaxCardFileBytes << " bytes, not read";
    return std::string();
  }
  auto plaintext = files->StoredAttachmentPlaintext(fields->content_hash);
  if (!plaintext) {
    log().warning << "card file: the stored copy does not read";
    return std::nullopt;
  }
  if (plaintext->size() > kMaxCardFileBytes) {
    return std::string();
  }
  return std::string(plaintext->begin(), plaintext->end());
}

void AttachmentOpener::OpenElsewhere(const DocumentSource& source) {
  if (!host_.MessagingIsReady() || !host_.Facade() || source.message_id.empty()) {
    return;
  }
  if (host_.OpenerElsewhereNoteSeen()) {
    OpenIn(source.thread_id, source.message_id);
    return;
  }
  host_.ShowConfirm(ViewText("document.open_elsewhere_title"), ViewText("document.open_elsewhere_body"),
                    [this, source](const bool ok) {
                      if (!ok) {
                        return; // said again next time: nothing was opened
                      }
                      host_.OpenerMarkElsewhereNoteSeen();
                      OpenIn(source.thread_id, source.message_id);
                    });
}

void AttachmentOpener::Open(const std::string& message_id) {
  OpenIn(host_.ActiveThreadId(), message_id);
}

void AttachmentOpener::OpenIn(const std::string& thread_id, const std::string& message_id) {
  if (!host_.MessagingIsReady() || !host_.Facade() || message_id.empty()) {
    return;
  }
  // Once: a second tap while the first is still making the file does nothing.
  if (!opening_message_ids_.insert(message_id).second) {
    return;
  }
  const auto tapped = std::chrono::steady_clock::now();
  // The lookup, the decrypt of a stored copy and the checks are blocking work: off the UI thread.
  AppRuntime::PostWorkerNormal([this, thread_id, message_id, tapped]() {
    const auto ms_since = [](const std::chrono::steady_clock::time_point from) {
      return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count();
    };
    const auto info = host_.Parts().files->AttachmentInfoForMessage(thread_id, message_id);
    const int64_t lookup_ms = ms_since(tapped);
    const bool is_video = info && IsAttachmentVideoMime(info->mime);
    if (info && OpenShowsOpeningToast(/*picture_preview=*/false, info->byte_length)) {
      AppRuntime::PostUI([this, message_id]() {
        if (opening_message_ids_.count(message_id) != 0 && !photo_preview_.Up()) {
          UserFeedback::Ok(ViewText("chat.attachment.opening")); // decrypting a large file takes a moment
        }
      });
    }
    bool made_view = false;
    auto path = host_.Parts().files->AttachmentOpenPathForMessage(thread_id, message_id, &made_view);
    const bool needs_confirm = path && host_.Parts().files->AttachmentOpenNeedsConfirmForMessage(thread_id, message_id);
    // The open path carries the sender's name, so its extension types a sound file sent as octet-stream too.
    const bool is_sound = info && path && IsAudioFileAttachment(info->mime, *path);
    const int64_t worker_ms = ms_since(tapped);
    AppRuntime::PostUI([this, thread_id, message_id, is_video, is_sound, made_view, tapped, lookup_ms, worker_ms,
                        path = std::move(path), needs_confirm]() {
      opening_message_ids_.erase(message_id);
      // Result in (ready or not): the preview goes, on the next frame so the viewer is already presenting.
      const bool clear_preview = photo_preview_.Finish(message_id);
      const auto dismiss_preview = [this, clear_preview]() {
        if (clear_preview && feedback_.mount_photo_preview) {
          AppRuntime::PostUI([this]() { feedback_.mount_photo_preview(std::string()); });
        }
      };
      if (!path) {
        dismiss_preview();
        UserFeedback::Fail(ViewText("chat.attachment.not_ready"));
        return;
      }
      if (made_view && thread_id == host_.ActiveThreadId()) {
        host_.SyncDisplayFromThread(); // the card now has its view (a large video, its poster)
      }
      const auto open_file = [path = *path, is_video, dismiss_preview, needs_confirm]() {
        const bool opened = PlatformOpenFile(path);
        if (!needs_confirm) {
          dismiss_preview(); // a confirmed open already dismissed it before the question
        }
        if (!opened) {
          // A video this device has no player for (an iPhone's HEVC .mov on an Android phone or a Windows PC,
          // a codec the system lacks): say so plainly instead of a generic failure.
          UserFeedback::Fail(ViewText(is_video ? "chat.attachment.video_unplayable" : "chat.attachment.open_failed"));
        }
      };
      log().info
          << "Attachment tap: lookup " << lookup_ms << " ms, worker " << worker_ms << " ms, to open call "
          << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tapped).count()
          << " ms" << (made_view ? " (made view)" : "");
      if (is_sound) {
        // A sound file reaches the system preview only when its card was not drawn as the in-app player (#111).
        log().info << "sound attachment tap: route=system-preview reason="
                   << (host_.OpenerPlaysSoundFiles() ? "card drawn as a file (not ready when drawn)"
                                                     : "no in-app player on this platform");
      }
      if (needs_confirm) {
        dismiss_preview();
        host_.ShowConfirm(ViewText("chat.attachment.open_confirm_title"), ViewText("chat.attachment.open_confirm_body"),
                          [open_file](const bool ok) {
                            if (ok) {
                              open_file();
                            }
                          });
        return;
      }
      open_file();
    });
  });
}

} // namespace pp::dude::present
