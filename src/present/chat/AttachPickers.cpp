#include "present/chat/AttachPickers.h"

#include "common/runtime/AppRuntime.h"
#include "messaging/AttachmentCache.h"
#include "platform/NativeFileDialog.h"
#include "platform/ui/RmlUi_Backend.h"
#include "present/chat/AgentTurnController.h"
#include "view/UserFeedback.h"
#include "view/ViewSystem.h"
#include "view/chat/AttachCardMenu.h"

#include <utility>

namespace pp::dude::present {

namespace {

/** The desktop menu's Cancel row; the phone sheet leaves it out (its close disc, the scrim or a drag down cancel). */
ContextMenuAction AttachCancelAction() {
  ContextMenuAction cancel{"attach_cancel", ViewText("common.cancel"), nullptr, []() {}};
  cancel.cancel = true;
  return cancel;
}

} // namespace

AttachPickers::AttachPickers(AttachPickersHost& host, const ChatScreenState& chat, AttachmentSends& sends,
                             PictureSends& pictures, AttachDropPaste& intake)
    : host_(host), chat_(chat), sends_(sends), pictures_(pictures), intake_(intake) {
  redirectLogger("ChatController"); // its lines stay where they were before the pickers were their own part
}

void AttachPickers::OnAttachFile(const MenuButton* button) {
  if (!host_.MessagingIsReady() || !host_.Facade()) {
    return;
  }
  // One attachment at a time; beside a failed bubble a new one may start (the bubble gives way, its staged copy stays
  // for the chip; the bubble kept its own record id, so no Retry sends the wrong file).
  if (chat_.composer_input_disabled || host_.SendSlotBusy() || !chat_.show_attach_button || chat_.editing_message) {
    return;
  }
  // B90: the menu opens at the attach button, not at a fixed corner (which was behind the keyboard on a phone).
  if (button) {
    attach_menu_x_ = button->above.x;
    attach_menu_y_ = button->above.y;
  }
  if (host_.InAiComposerContext()) {
    // A phone's or a tablet's AI conversation (Kenneth 2026-11-07): the bold plus opens the Home composer's floating
    // card above it.
    if (button && host_.PickersTouchPlatform()) {
      ShowCardOn(*button, host_.PickersAiAttachMenu(), /*above=*/true);
      return;
    }
    host_.PickersAttachAiImage();
    return;
  }
  const std::string thread_id = host_.ActiveThreadId();
  if (thread_id.empty() || host_.SendRefusedWhileHeld(thread_id)) {
    return; // B236: a held chat opens no picker (the wide layout's +, the phone's attach); the pill says why
  }

  // Where the file came from decides what is done to a picture (see OutgoingPickSource). Each picker opening is a pick
  // with its own serial (AttachmentPicks): a result of a pick cancelled or replaced meanwhile is dropped, its copy freed.
  const auto picked = [this](const OutgoingPickSource source, const uint64_t serial) {
    return [this, source, serial](std::vector<std::string> paths) {
      AppRuntime::PostUI([this, source, serial, paths = std::move(paths)]() mutable {
        const std::optional<std::string> thread = sends_.TakePickResult(serial, paths);
        if (!thread) {
          return;
        }
        sends_.EndAttachmentPreparing();
        if (paths.empty()) {
          sends_.EndPick(serial); // the picker was cancelled
          return;
        }
        sends_.StartAttachmentUpload(
            std::move(paths.front()), source, /*voice_file=*/false, *thread,
            source == OutgoingPickSource::File ? std::optional(PendingUploadKind::File) : std::nullopt, serial);
      });
    };
  };
  // A computer's pickers (several at once) hand their files to the one intake. Each opening is a pick with its own
  // serial: a result of a pick cancelled or replaced meanwhile, or of another chat, is dropped.
  const auto picked_for_preview = [this](const uint64_t serial) {
    return [this, serial](std::vector<std::string> paths) {
      AppRuntime::PostUI([this, serial, paths = std::move(paths)]() mutable {
        const std::optional<std::string> thread = sends_.TakePickResult(serial, paths);
        if (!thread) {
          return;
        }
        sends_.EndPick(serial); // the intake takes over from the pick's wait
        if (paths.empty()) {
          return; // cancelled
        }
        std::vector<AttachCandidate> candidates;
        candidates.reserve(paths.size());
        for (std::string& path : paths) {
          candidates.push_back({std::move(path), /*owned=*/false});
        }
        intake_.OpenPreview(std::move(candidates), AttachSource::Picker);
      });
    };
  };
  // A picture is asked about before it goes: sent smaller (the default) or as it is. A video from the phone's
  // library has no such choice and goes straight on.
  const auto picked_picture = [this](const uint64_t serial) {
    return [this, serial](std::vector<std::string> paths) {
      AppRuntime::PostUI([this, serial, paths = std::move(paths)]() mutable {
        const std::optional<std::string> thread = sends_.TakePickResult(serial, paths);
        if (!thread) {
          return;
        }
        sends_.EndAttachmentPreparing();
        if (paths.empty()) {
          sends_.EndPick(serial);
          return;
        }
        std::string path = std::move(paths.front());
        if (AttachmentMimeFromFilename(path).rfind("video/", 0) == 0) {
          sends_.StartAttachmentUpload(std::move(path), OutgoingPickSource::Photo, /*voice_file=*/false, *thread,
                                       PendingUploadKind::Video, serial);
          return;
        }
        ShowPictureSendChoice(std::move(path), *thread);
      });
    };
  };
  // "Photo" on a phone: the library with pictures and videos.
  const auto pick_photo_or_video = [this, picked_picture, thread_id]() {
    return [this, picked_picture, thread_id]() {
      const uint64_t serial = sends_.ArmPick();
      if (CurrentViewPlatform() == ViewPlatform::IOS) {
        // iPhone / iPad: up to nine, in the order tapped, one at a time into the preview page (the picture and the
        // text go out as separate messages). The pictures arrive through on_item; the plain callback only says "done".
        pictures_.BeginPhotoBatch(serial, thread_id, host_.MessagingSession());
        ShowOpenPhotoLibraryDialog(
            Backend::GetWindow(),
            [this, serial](std::vector<std::string> /*never any: the items came through on_item*/) {
              AppRuntime::PostUI([this, serial]() { pictures_.OnPhotoBatchDone(serial); });
            },
            [this, serial](const std::string& /*name*/) {
              AppRuntime::PostUI([this, serial]() {
                if (!sends_.PickCurrent(serial)) {
                  return;
                }
                pictures_.StartPickerClock();
                sends_.BeginAttachmentPreparing({});
                sends_.ShowPick(serial); // the copy out of the library runs: "Preparing…" until the first picture is up
              });
            },
            static_cast<int>(PictureSendQueue::kMaxItems),
            [this, serial](const size_t index, const size_t total, const std::string& path) {
              AppRuntime::PostUI(
                  [this, serial, index, total, path]() { pictures_.OnPhotoBatchItem(serial, index, total, path); });
            });
        return;
      }
      ShowOpenPhotoLibraryDialog(Backend::GetWindow(), picked_picture(serial), [this, serial](const std::string& name) {
        AppRuntime::PostUI([this, serial, name]() {
          if (!sends_.PickCurrent(serial)) {
            return; // cancelled or replaced meanwhile: nothing is waited for
          }
          sends_.BeginAttachmentPreparing(name);
          sends_.ShowPick(serial); // the copy out of the library runs: the overlay until the choice or the bubble
        });
      });
    };
  };
  // "File": a computer picks up to nine at once into the send-preview page; a phone sends the one it picks.
  const auto pick_file = [this, picked, picked_for_preview]() {
    return [this, picked, picked_for_preview]() {
      if (!ViewOnMobile()) {
        ShowOpenFileDialog(Backend::GetWindow(), picked_for_preview(sends_.ArmPick()),
                           static_cast<int>(PictureSendQueue::kMaxItems));
        return;
      }
      ShowOpenFileDialog(Backend::GetWindow(), picked(OutgoingPickSource::File, sends_.ArmPick()));
    };
  };

  // "Contact card": the picker of saved contacts; what is picked goes into this chat.
  const auto open_card = [this, thread_id]() { host_.OpenContactCardPicker(thread_id); };

  // A phone's or a tablet's chat (Kenneth 2026-11-07): the bold plus opens the Home composer's floating card over it,
  // Camera / Photos / File, each the chat's own path (the camera capture, the library with the send-smaller choice, the
  // file picker). One flow per platform, whatever the layout (adaptive-layout DESIGN § 5).
  if (button && host_.PickersTouchPlatform()) {
    std::vector<ContextMenuAction> phone_actions =
        AgentTurnController::HomeAttachActions([this]() { OnAttachCapture(); }, pick_photo_or_video(), pick_file());
    phone_actions.push_back(ContactCardAttachAction(open_card));
    ShowCardOn(*button, std::move(phone_actions), /*above=*/true);
    return;
  }
  // A computer (Kenneth 2026-11-27 / 2026-11-29): the system dialog already picks pictures and files together, so
  // "File" opens it: several files, up to nine, into the send-preview page. No menu asking "picture or file"; "+" is
  // a small menu of File and Contact card.
  if (!ViewOnMobile()) {
    if (!button) {
      pick_file()();
      return;
    }
    ShowCardOn(*button, ComputerAttachActions(pick_file(), open_card), /*above=*/true);
    return;
  }
  std::vector<ContextMenuAction> actions;
  actions.push_back(
      {"attach_photo", ViewText("chat.attach.photo"), nullptr, pick_photo_or_video(), "../icons/v2/photo.svg"});
  actions.push_back({"attach_file", ViewText("chat.attach.file"), nullptr, pick_file(), "../icons/v2/file.svg"});
  actions.push_back(ContactCardAttachAction(open_card));
  actions.push_back(AttachCancelAction());
  ContextMenuHost::Instance().ShowActionsAbove(ui::Vector2i(attach_menu_x_, attach_menu_y_), std::move(actions), {},
                                               ViewText("chat.attach.title"));
}

void AttachPickers::ShowPictureSendChoice(std::string path, const std::string& thread_id) {
  sends_.EndCurrentPick(); // the choice is up: the wait is over
  sends_.RefreshPickOverlay();
  // Only one of the three runs; Cancel releases the file (the two sends hand it to StartAttachmentUpload). A sheet
  // closed without choosing (tap beside it, Escape) releases it too, so no private copy outlives the choice.
  auto release = [this](const std::string& picture) { sends_.ReleasePick(picture); };
  auto actions = PictureChoiceActions(
      path,
      [this, thread_id](const std::string& picture, const bool original) {
        if (thread_id.empty() || thread_id != host_.ActiveThreadId()) {
          sends_.ReleasePick(picture); // its chat is no longer the open one: nothing is sent
          UserFeedback::Fail(ViewText("chat.attach.not_sent_left_chat"));
          return;
        }
        sends_.StartAttachmentUpload(picture, original ? OutgoingPickSource::Original : OutgoingPickSource::Photo,
                                     /*voice_file=*/false, thread_id, PendingUploadKind::Picture);
      },
      release, ViewText("chat.attach.send_compressed"), ViewText("chat.attach.send_original"),
      ViewText("common.cancel"));
  ContextMenuHost::Instance().ShowActionsAbove(
      ui::Vector2i(attach_menu_x_, attach_menu_y_), std::move(actions),
      [release, picture = std::move(path)]() { release(picture); }, ViewText("chat.attach.send_photo_title"));
}

void AttachPickers::OnAttachCapture(const MenuButton* button) {
  if (!host_.MessagingIsReady() || !host_.Facade() || !chat_.show_capture || chat_.composer_input_disabled ||
      host_.SendSlotBusy() || host_.InAiComposerContext() || host_.ActiveThreadId().empty() || chat_.editing_message) {
    return;
  }
  if (host_.SendRefusedWhileHeld(host_.ActiveThreadId())) {
    return; // B236: a held chat opens no camera; the pill says why
  }
  if (button) {
    attach_menu_x_ = button->above.x;
    attach_menu_y_ = button->above.y;
  }
  if (CurrentViewPlatform() != ViewPlatform::Android) {
    OpenCameraCapture(CameraCaptureKind::PhotoOrVideo); // the iPhone camera switches photo / video itself
    return;
  }
  // Android has one system camera intent per kind: ask which.
  std::vector<ContextMenuAction> actions;
  actions.push_back({"capture_photo", ViewText("chat.attach.capture_photo"), nullptr,
                     [this]() { OpenCameraCapture(CameraCaptureKind::Photo); }, "../icons/v2/camera.svg"});
  actions.push_back({"capture_video", ViewText("chat.attach.capture_video"), nullptr,
                     [this]() { OpenCameraCapture(CameraCaptureKind::Video); }, "../icons/v2/video.svg"});
  actions.push_back(AttachCancelAction());
  ContextMenuHost::Instance().ShowActionsAbove(ui::Vector2i(attach_menu_x_, attach_menu_y_), std::move(actions), {},
                                               ViewText("chat.attach.capture"));
}

void AttachPickers::OpenCameraCapture(const CameraCaptureKind kind) {
  if (!host_.Facade()) {
    return;
  }
  const AttachmentLimits limits = host_.Parts().files->CurrentAttachmentLimits();
  const uint64_t serial = sends_.ArmPick();
  ShowCameraCapture(
      Backend::GetWindow(), kind, limits.video_max_seconds, limits.max_video_bytes,
      [this, serial](const CameraCaptureOutcome outcome, std::vector<std::string> paths) {
        AppRuntime::PostUI([this, serial, outcome, paths = std::move(paths)]() mutable {
          const std::optional<std::string> thread = sends_.TakePickResult(serial, paths);
          if (!thread) {
            return;
          }
          sends_.EndAttachmentPreparing();
          HandleCaptureResult(MakeCaptureFlowPorts(serial, *thread), outcome, std::move(paths));
          if (!sends_.VideoWaitsForPoster()) {
            sends_.EndPick(serial); // no video waiting for its poster: the choice showed, or it failed / was cancelled
          }
        });
      },
      [this, serial](const std::string& name) {
        AppRuntime::PostUI([this, serial, name]() {
          if (!sends_.PickCurrent(serial)) {
            return;
          }
          sends_.BeginAttachmentPreparing(name);
          sends_.ShowPick(serial);
        });
      });
}

CaptureFlowPorts AttachPickers::MakeCaptureFlowPorts(const uint64_t pick_serial, const std::string& thread_id) {
  CaptureFlowPorts ports;
  ports.release = [this](const std::string& path) { sends_.ReleasePick(path); };
  // The system camera's "Use Photo" is the confirmation (Kenneth 2026-11-19): the picture goes straight on, sent smaller.
  ports.ask_picture = [this, pick_serial, thread_id](std::string path) {
    if (thread_id.empty() || thread_id != host_.ActiveThreadId()) {
      sends_.ReleasePick(path); // its chat is no longer the open one: nothing is sent
      UserFeedback::Fail(ViewText("chat.attach.not_sent_left_chat"));
      return;
    }
    sends_.StartAttachmentUpload(path, OutgoingPickSource::Photo, /*voice_file=*/false, thread_id,
                                 PendingUploadKind::Picture, pick_serial);
  };
  ports.send_video = [this, pick_serial, thread_id](std::string path) {
    sends_.StartAttachmentUpload(path, OutgoingPickSource::Photo, /*voice_file=*/false, thread_id,
                                 PendingUploadKind::Video, pick_serial);
  };
  ports.say = [this](const CaptureNotice notice) {
    switch (notice) {
      case CaptureNotice::CameraUnavailable:
        UserFeedback::Fail(ViewText("chat.attach.camera_unavailable"));
        break;
      case CaptureNotice::VideoUnprocessable:
        UserFeedback::Fail(ViewText("chat.attach.video_unprocessable"));
        break;
      case CaptureNotice::VideoTooLarge:
        UserFeedback::Fail(ViewText(
            "chat.attachment.video_too_large",
            {{"limit", FormatAttachmentLimit(host_.Parts().files->CurrentAttachmentLimits().max_video_bytes)}}));
        break;
    }
  };
  ports.file_size = [](const std::string& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    return ec ? uint64_t{0} : static_cast<uint64_t>(size);
  };
  ports.limits = [this]() {
    return host_.Parts().files ? host_.Parts().files->CurrentAttachmentLimits() : AttachmentLimits{};
  };
  return ports;
}

void AttachPickers::ShowAttachChoice(std::function<void()> photo, std::function<void()> file) {
  // A phone keeps photos and files apart: ask which (the desktop dialog shows both at once).
  std::vector<ContextMenuAction> actions;
  actions.push_back(
      {"attach_photo", ViewText("chat.attach.photo"), nullptr, std::move(photo), "../icons/v2/photo.svg"});
  actions.push_back({"attach_file", ViewText("chat.attach.file"), nullptr, std::move(file), "../icons/v2/file.svg"});
  actions.push_back(AttachCancelAction());
  ContextMenuHost::Instance().ShowActionsAbove(ui::Vector2i(attach_menu_x_, attach_menu_y_), std::move(actions), {},
                                               ViewText("chat.attach.title"));
}

} // namespace pp::dude::present
