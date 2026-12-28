#include "present/chat/AttachDropPaste.h"

#include "common/runtime/AppRuntime.h"
#include "core/base/PathUtf8.h"
#include "core/product/AppPaths.h"
#include "messaging/hub/ConversationsFacade.h"
#include "platform/ClipboardAttachments.h"
#include "platform/PastedFiles.h"
#include "view/ContextMenuHost.h"
#include "view/InputCoordinator.h"
#include "view/ViewSystem.h"
#include "view/chat/PasteTrigger.h"

#include <utility>

namespace pp::dude::present {

AttachDropPaste::AttachDropPaste(AttachDropPasteHost& host, const ChatScreenState& chat) : host_(host), chat_(chat) {
  redirectLogger("ChatController"); // its lines stay where they were before the intake was its own part
}

void AttachDropPaste::Update() {
  if (drop_hint_shown_) {
    // Locked, or the preview page opened under it: the hint goes.
    const AttachState attach = host_.IntakeState();
    if (!attach.ready || (attach.preview_open && !drop_hint_preview_open_)) {
      HideDropHint();
    }
  }
}

bool AttachDropPaste::PasteInFlight() const {
  return paste_attach_ && paste_attach_->InFlight();
}

AttachIntakePorts AttachDropPaste::MakeAttachIntakePorts() {
  AttachIntakePorts ports;
  ports.state = [this]() { return host_.IntakeState(); };
  ports.chat_id = [this]() { return host_.IntakeChatId(); };
  ports.session = [this]() { return host_.MessagingSession(); };
  ports.post_worker = [](std::function<void()> work) { AppRuntime::PostWorkerNormal(std::move(work)); };
  ports.post_ui = [](std::function<void()> work) { AppRuntime::PostUI(std::move(work)); };
  ports.say = [this](const char* key, const int n) { host_.IntakeToast(ViewText(key, {{"n", std::to_string(n)}})); };
  // A pasted picture is the one file we write for an attachment: it is deleted when it is not used.
  ports.release_owned = [dir = PastedDir()](const std::string& path) { ReleasePastedFile(path, dir); };
  ports.open_page = [this](const std::string& thread_id, std::vector<AttachPlannedItem> items) {
    return host_.IntakeOpenItems(thread_id, std::move(items));
  };
  return ports;
}

void AttachDropPaste::HideDropHint() {
  drop_hint_shown_ = false;
  if (set_drop_hint_) {
    set_drop_hint_({}, std::nullopt);
  }
}

void AttachDropPaste::OnDropHover(const std::optional<DropUiPoint> point) {
  if (!point) {
    HideDropHint();
    return;
  }
  const AttachState attach = host_.IntakeState();
  const char* key = DropHintKey(host_.IntakeChatPaneContains(*point), RefusalFor(attach));
  if (!key) {
    HideDropHint();
    return;
  }
  const std::string name(chat_.thread_title.c_str());
  const std::string text = ViewText(key, {{"name", name}});
  // Dropping would send: the same sentence cut at the name, so the hint sets the name in bold wherever it falls.
  std::optional<NameWords> words;
  if (RefusalFor(attach) == AttachRefusal::None) {
    words = SplitAtNameMarker(ViewText(key, {{"name", std::string(1, kNameMarker)}}), name);
  }
  drop_hint_shown_ = !text.empty();
  drop_hint_preview_open_ = attach.preview_open;
  if (set_drop_hint_) {
    set_drop_hint_(text, words);
  }
}

void AttachDropPaste::OnFilesDropped(std::vector<std::string> paths, const std::optional<DropUiPoint> position) {
  HideDropHint();
  const AttachState attach = host_.IntakeState();
  const AttachRefusal refusal = RefusalFor(attach);
  if (refusal == AttachRefusal::NotReady) {
    return; // locked: the files are not taken and nothing is said
  }
  const bool inside = position && host_.IntakeChatPaneContains(*position);
  switch (DecideDrop(position.has_value(), inside, refusal)) {
    case DropVerdict::NoPosition:
      host_.IntakeToast(ViewText("chat.drop.no_position"));
      return;
    case DropVerdict::Outside:
      host_.IntakeToast(ViewText("chat.drop.outside"));
      return;
    case DropVerdict::Take:
    case DropVerdict::Refuse: // OpenAttachPreview refuses with the same pill the hint showed
      break;
  }
  std::vector<AttachCandidate> candidates;
  candidates.reserve(paths.size());
  for (std::string& path : paths) {
    candidates.push_back(AttachCandidate{std::move(path), false});
  }
  OpenPreview(std::move(candidates), AttachSource::Drop);
}

void AttachDropPaste::OpenPreview(std::vector<AttachCandidate> candidates, const AttachSource source) {
  if (!attach_intake_) {
    attach_intake_ = std::make_unique<AttachIntake>(MakeAttachIntakePorts());
  }
  attach_intake_->Open(std::move(candidates), source);
}

std::filesystem::path AttachDropPaste::PastedRoot() {
  return PathFromUtf8(AppPaths::CacheDir()) / "pasted";
}

std::filesystem::path AttachDropPaste::PastedDir() {
  // The cache folder is shared by every running instance and profile on this machine: each process writes (and deletes)
  // only inside its own random folder under the shared root.
  static const std::string run_id = NewPastedRunId();
  return PastedRoot() / run_id;
}

void AttachDropPaste::SweepPastedFilesOnce() {
  if (pasted_swept_) {
    return;
  }
  pasted_swept_ = true;
  // Only other runs' stale folders under <cache>/pasted: a second instance's live files are not ours to delete.
  SweepStalePastedRuns(PastedRoot(), PastedDir());
}

bool AttachDropPaste::TryPasteAttachment() {
  if (ViewOnMobile() || !host_.Facade()) {
    return false;
  }
  if (!paste_attach_) {
    PastePorts ports;
    ports.state = [this]() { return host_.IntakeState(); };
    ports.peek = []() { return PeekClipboard(); };
    ports.read_files = []() { return ReadClipboardFileList(); };
    ports.has_text = []() { return ClipboardHasText(); };
    ports.read_image = [this]() {
      return ReadClipboardImage(static_cast<size_t>(host_.Parts().files->CurrentAttachmentLimits().max_file_bytes));
    };
    ports.chat_id = [this]() { return host_.ActiveThreadId(); };
    ports.session = [this]() { return host_.MessagingSession(); };
    ports.post_worker = [](std::function<void()> work) { AppRuntime::PostWorkerNormal(std::move(work)); };
    ports.post_ui = [](std::function<void()> work) { AppRuntime::PostUI(std::move(work)); };
    ports.write = [dir = PastedDir()](const std::string& bytes, const std::string& extension) {
      return WritePastedFile(dir, bytes, extension);
    };
    ports.say = [this](const char* key, const int n) { host_.IntakeToast(ViewText(key, {{"n", std::to_string(n)}})); };
    ports.release_owned = [dir = PastedDir()](const std::string& path) { ReleasePastedFile(path, dir); };
    ports.open_preview = [this](std::vector<AttachCandidate> candidates) {
      OpenPreview(std::move(candidates), AttachSource::Paste);
    };
    paste_attach_ = std::make_unique<PasteAttach>(std::move(ports));
  }
  return paste_attach_->TryPaste();
}

void AttachDropPaste::InstallPasteTriggers(InputCoordinator* input) {
  if (ViewOnMobile()) {
    return; // no keyboard paste, no desktop menu
  }
  PasteTriggerPorts ports;
  ports.in_chat_composer_context = [this]() {
    return !host_.InAiComposerContext() && !chat_.editing_message && !host_.ActiveThreadId().empty();
  };
  ports.paste = [this]() { return TryPasteAttachment(); };
  if (input) {
    input->Register(PasteKeyBinding(ports, PasteKeyModifier()));
  }
  ContextMenuHost::Instance().SetPasteInterceptor(PasteMenuInterceptor(ports));
}

} // namespace pp::dude::present
