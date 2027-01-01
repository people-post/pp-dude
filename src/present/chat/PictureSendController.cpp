#include "present/chat/PictureSendController.h"

#include "common/runtime/AppRuntime.h"
#include "core/base/PathUtf8.h"
#include "present/chat/TranscriptRml.h"
#include "messaging/AttachmentCache.h"
#include "platform/RemoveEachFile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include "present/types/Names.h"

namespace pp::dude::present {

std::string FormatPickedSize(const uint64_t bytes) {
  const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
  char text[32];
  std::snprintf(text, sizeof(text), mb < 10.0 ? "%.1f MB" : "%.0f MB", mb);
  return text;
}

namespace {

/** The first letter of a name for the chip's round avatar: its first character (a whole UTF-8 sequence), capitalised if ASCII. */
std::string FirstLetterOf(const std::string& name) {
  size_t at = 0;
  while (at < name.size() && (name[at] == ' ' || name[at] == '\t')) {
    ++at;
  }
  if (at >= name.size()) {
    return {};
  }
  const unsigned char lead = static_cast<unsigned char>(name[at]);
  const size_t length = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
  std::string letter = name.substr(at, length);
  if (letter.size() == 1) {
    letter[0] = static_cast<char>(std::toupper(lead));
  }
  return letter;
}

/** A sideways move of a finger / pointer this long (dp) turns the page. */
constexpr int kSwipeDp = 48;
/** The thumbnail cell's side; the stylesheet's .ps-cell is this size. */
constexpr int kCellDp = 64;

void RemoveWhole(const std::string& path) {
  platform::RemoveEachFileOrLog(PathFromUtf8(path), "picture previews");
}

} // namespace

PictureSendController::PictureSendController() = default;

PictureSendController::~PictureSendController() {
  if (stop_) {
    stop_->store(true); // a worker still running writes nothing more (its answer finds no controller)
  }
}

void PictureSendController::BindShellNavigation(ShellNavigationPorts ports) {
  navigation_ = std::move(ports);
}

void PictureSendController::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_ = std::move(ports);
}

void PictureSendController::SetHost(PictureSendHost host) {
  host_ = std::move(host);
}

bool PictureSendController::RegisterModel(ui::Context* context) {
  return page_.Register(context, state_,
                        {.back = [this] { OnBack(); },
                         .send = [this] { OnSend(); },
                         .remove = [this] { OnRemove(); },
                         .select = [this](const int index) { OnSelect(index); },
                         .toggle_original = [this] { OnToggleOriginal(); },
                         .play = [this] { OnPlay(); },
                         .press = [this](const int x) { OnPress(x); },
                         .release = [this](const int x) { OnRelease(x); }});
}

PictureSendQueue* PictureSendController::Queue() const {
  return host_.queue ? host_.queue() : nullptr;
}

void PictureSendController::Dirty() {
  ++dirty_count_;
  page_.Dirty();
}

void PictureSendController::RemovePath(const std::string& path) {
  if (host_.remove_path) {
    host_.remove_path(path);
  } else {
    RemoveWhole(path);
  }
}

void PictureSendController::RemoveDir(const std::string& dir) {
  if (dir.empty()) {
    return;
  }
  RemovePath(dir);
  // The folder that held the page folders goes too once nothing is in it (a plain remove: never a folder with files).
  std::error_code ec;
  std::filesystem::remove(PathFromUtf8(dir).parent_path(), ec);
}

void PictureSendController::NoteTexture(const std::string& path) {
  if (!path.empty() && std::find(textures_.begin(), textures_.end(), path) == textures_.end()) {
    textures_.push_back(path);
  }
}

void PictureSendController::ReleaseTextures(std::vector<std::string> srcs) {
  // The one way a texture is given back: what is released leaves the held list, so no file is released twice.
  std::vector<std::string> out;
  for (std::string& src : srcs) {
    const auto it = std::find(textures_.begin(), textures_.end(), src);
    if (it != textures_.end()) {
      textures_.erase(it);
      out.push_back(std::move(src));
    }
  }
  if (!out.empty() && host_.release_textures) {
    host_.release_textures(std::move(out));
  }
}

void PictureSendController::ReleaseAllTextures() {
  ReleaseTextures(std::vector<std::string>(textures_));
}

std::shared_ptr<std::atomic<bool>> PictureSendController::CancelFlag(const uint64_t id) {
  for (auto& entry : item_cancel_) {
    if (entry.first == id) {
      return entry.second;
    }
  }
  item_cancel_.emplace_back(id, std::make_shared<std::atomic<bool>>(false));
  return item_cancel_.back().second;
}

void PictureSendController::Open() {
  if (IsOpen() || !navigation_.push_layer) {
    return;
  }
  ++session_;
  stop_ = std::make_shared<std::atomic<bool>>(false);
  const std::string root = host_.preview_root ? host_.preview_root() : std::string();
  dir_ = root.empty() ? std::string() : PathToUtf8(PathFromUtf8(root) / std::to_string(session_));
  jobs_.clear();
  item_cancel_.clear();
  failed_.clear();
  dims_.clear();
  textures_.clear();
  arriving_ = false;
  any_preview_ = false;
  first_shown_ = false;
  current_ = 0;
  shown_src_.clear();
  press_pending_ = false;
  state_.original = false;
  state_.text = "";
  PaneSpec spec;
  spec.key = "picture_send";
  spec.rml_path = "picture_send";
  spec.role = PaneRole::Transient;
  spec.full_screen = true;
  layer_id_ = navigation_.push_layer(spec);
  if (!IsOpen()) {
    return;
  }
  if (flow_.begin_modal) {
    // The back key, a swipe and any close of the layer (a tapped notification clears them all) are all "Back".
    flow_.begin_modal(
        layer_id_, []() { return false; },
        [this]() {
          layer_id_ = -1;
          Leave();
        });
  }
}

bool PictureSendController::OnItemAdded(const uint64_t id) {
  Open();
  if (!IsOpen()) {
    return false;
  }
  if (!dir_.empty()) {
    CancelFlag(id);
    jobs_.push_back(id);
    PumpJobs();
  }
  Refresh();
  return true;
}

void PictureSendController::SetArriving(const bool arriving) {
  if (arriving_ == arriving) {
    return;
  }
  arriving_ = arriving;
  if (!IsOpen()) {
    return;
  }
  PictureSendQueue* queue = Queue();
  if (!arriving && queue && queue->Items().empty()) {
    OnBack(); // everything on the page was removed while the rest was still coming, and nothing more came
    return;
  }
  Refresh();
}

void PictureSendController::PumpJobs() {
  if (worker_running_ || stop_->load()) {
    return;
  }
  PictureSendQueue* queue = Queue();
  while (queue && !jobs_.empty()) {
    const uint64_t id = jobs_.front();
    jobs_.pop_front();
    const auto& items = queue->Items();
    const auto it =
        std::find_if(items.begin(), items.end(), [id](const PictureSendItem& item) { return item.id == id; });
    if (it == items.end()) {
      continue; // removed before its turn
    }
    if (it->too_large || it->kind == PictureSendKind::File) {
      continue; // over the limit for how it would go (the cell shows its label), or a file: nothing to make a preview of
    }
    worker_running_ = true;
    running_id_ = id;
    running_session_ = session_;
    const auto stop = stop_;
    const auto cancel = CancelFlag(id);
    const std::string dir = dir_;
    const std::string path = it->path;
    const PictureSendKind kind = it->kind;
    const auto make = host_.make_preview;
    const uint64_t max_image_bytes = queue->Limits().max_original_image_bytes;
    const auto post_ui = host_.post_ui;
    const uint64_t session = session_;
    const std::weak_ptr<int> alive = alive_;
    auto work = [make, post_ui, stop, cancel, dir, path, kind, max_image_bytes, session, id, alive, this]() {
      PictureSendPreviewFiles files;
      if (make && !stop->load() && !cancel->load()) {
        files = make(path, kind, dir, max_image_bytes, [stop, cancel]() { return stop->load() || cancel->load(); });
      }
      auto reply = [alive, this, session, id, files, stop, cancel, dir]() {
        OnPreviewDone(alive, this, session, id, files, stop, cancel, dir);
      };
      if (post_ui) {
        post_ui(std::move(reply));
      } else {
        pp::AppRuntime::PostUI(std::move(reply));
      }
    };
    if (host_.post_worker) {
      host_.post_worker(std::move(work));
    } else {
      pp::AppRuntime::PostWorkerNormal(std::move(work));
    }
    return;
  }
}

void PictureSendController::OnPreviewDone(const std::weak_ptr<int>& alive, PictureSendController* self,
                                          const uint64_t /*session*/, const uint64_t id, PictureSendPreviewFiles files,
                                          const std::shared_ptr<std::atomic<bool>>& stop,
                                          const std::shared_ptr<std::atomic<bool>>& cancel, const std::string& dir) {
  if (!alive.lock()) {
    return;
  }
  self->worker_running_ = false;
  self->running_id_ = 0;
  if (stop->load()) {
    // The page this was for is over: whatever was written goes, and the page folder with it now that nobody writes.
    self->RemoveDir(dir);
    self->PumpJobs();
    return;
  }
  PictureSendQueue* queue = self->Queue();
  if (files.preview_path.empty()) {
    if (!cancel->load()) {
      self->failed_.push_back(id); // no picture to show for this one: it can still be sent
    }
  } else if (queue && queue->SetPreview(id, files.preview_path, files.thumb_path)) {
    self->NoteTexture(files.thumb_path); // the large picture is noted when it is shown (Refresh)
    self->dims_.push_back({id, {files.width, files.height}});
    self->any_preview_ = true;
  } else {
    // Removed meanwhile (or sending began): the files are nobody's.
    for (const std::string& file : {files.preview_path, files.thumb_path}) {
      if (!file.empty()) {
        self->RemovePath(file);
      }
    }
  }
  self->Refresh();
  self->PumpJobs();
}

void PictureSendController::Refresh() {
  PictureSendQueue* queue = Queue();
  if (!queue || !IsOpen()) {
    return;
  }
  const auto& items = queue->Items();
  const int count = static_cast<int>(items.size());
  current_ = count == 0 ? 0 : std::clamp(current_, 0, count - 1);
  state_.cells.clear();
  for (int i = 0; i < count; ++i) {
    const PictureSendItem& item = items[static_cast<size_t>(i)];
    PictureSendCell cell;
    cell.index = i;
    cell.ready = !item.thumb_path.empty();
    cell.thumb_src = item.thumb_path.c_str();
    cell.current = i == current_;
    cell.too_large = item.too_large;
    if (item.kind == PictureSendKind::File) {
      cell.is_file = true;
      cell.name = item.display_name.c_str();
      cell.size_label = FormatAttachmentByteSize(item.bytes).c_str();
      cell.ext = FileTypeTileLabel(item.display_name).c_str();
      cell.kind = FileTypeTileKind(FileTypeTileLabel(item.display_name)).c_str();
    }
    for (const auto& entry : dims_) {
      if (entry.first == item.id && entry.second.first > 0 && entry.second.second > 0) {
        // Covers the square cell, centred: the longer side is cut, nothing is stretched.
        const float w = static_cast<float>(entry.second.first);
        const float h = static_cast<float>(entry.second.second);
        const float scale = static_cast<float>(kCellDp) / std::min(w, h);
        const int iw = static_cast<int>(w * scale);
        const int ih = static_cast<int>(h * scale);
        const auto dp = [](const int value) { return std::to_string(value) + "dp"; };
        cell.iw = dp(iw).c_str();
        cell.ih = dp(ih).c_str();
        cell.ml = dp(-(iw - kCellDp) / 2).c_str();
        cell.mt = dp(-(ih - kCellDp) / 2).c_str();
      }
    }
    state_.cells.push_back(std::move(cell));
  }
  state_.has_items = count > 0;
  state_.show_strip = count > 1;
  state_.title = count == 0 ? "" : (std::to_string(current_ + 1) + " / " + std::to_string(count)).c_str();
  const bool any_file = std::any_of(items.begin(), items.end(),
                                    [](const PictureSendItem& item) { return item.kind == PictureSendKind::File; });
  if (any_file && host_.items_title) {
    state_.title = host_.items_title(static_cast<size_t>(count)).c_str();
  }
  state_.show_original = std::any_of(items.begin(), items.end(),
                                     [](const PictureSendItem& item) { return item.kind == PictureSendKind::Picture; });
  state_.allow_original = !host_.allow_original || host_.allow_original();
  state_.desktop = host_.is_desktop && host_.is_desktop();
  state_.recipient = host_.recipient ? host_.recipient().c_str() : "";
  NameWords words;
  if (host_.recipient_words) {
    words = host_.recipient_words();
  } else {
    words.prefix = std::string(state_.recipient.c_str());
  }
  state_.recipient_prefix = words.prefix.c_str();
  state_.recipient_name = words.name.c_str();
  state_.recipient_suffix = words.suffix.c_str();
  state_.recipient_initial = FirstLetterOf(words.name).c_str();

  std::string src;
  state_.current_video = false;
  state_.current_too_large = false;
  state_.current_preparing = false;
  state_.current_is_file = false;
  state_.current_name = "";
  state_.current_size = "";
  state_.current_ext = "";
  state_.current_kind = "other";
  if (count > 0) {
    const PictureSendItem& item = items[static_cast<size_t>(current_)];
    src = item.preview_path;
    current_id_ = item.id;
    state_.current_video = item.kind == PictureSendKind::Video;
    state_.current_too_large = item.too_large;
    if (item.kind == PictureSendKind::File) {
      state_.current_is_file = true;
      state_.current_name = item.display_name.c_str();
      state_.current_size = FormatAttachmentByteSize(item.bytes).c_str();
      state_.current_ext = FileTypeTileLabel(item.display_name).c_str();
      state_.current_kind = FileTypeTileKind(FileTypeTileLabel(item.display_name)).c_str();
    }
    const bool failed = std::find(failed_.begin(), failed_.end(), item.id) != failed_.end();
    state_.current_preparing = src.empty() && !failed && !item.too_large && !state_.current_is_file;
  } else {
    state_.current_preparing = arriving_;
  }
  if (src != shown_src_) {
    // The picture swiped away gives its texture back (two frames later); only the current one is held large.
    if (!shown_src_.empty()) {
      ReleaseTextures({shown_src_});
    }
    shown_src_ = src;
    NoteTexture(src); // held large from now (a swipe back loads it again, so it is held again)
  }
  state_.current_ready = !src.empty();
  state_.current_src = src.c_str(); // bound only now that the file exists
  FitCurrent();
  if (state_.current_ready && !first_shown_) {
    first_shown_ = true;
    if (host_.first_preview_shown) {
      host_.first_preview_shown();
    }
  }
  const size_t sendable = queue->SendableCount();
  state_.can_send = sendable > 0;
  state_.send_label = host_.send_label ? host_.send_label(sendable).c_str() : "";
  state_.size_label = state_.original && host_.size_label ? host_.size_label(queue->SelectedBytes()).c_str() : "";
  Dirty();
}

void PictureSendController::FitCurrent() {
  // The picture's own proportions inside the space the stage has (the engine has no "contain" fit for an <img>).
  float box_w = stage_w_;
  float box_h = stage_h_;
  if (page_.Registered()) {
    if (const std::optional<SizeDp> size = page_.StageSize()) {
      stage_w_ = size->width; // the observed size is kept even when collapsed, so Update() settles on it
      stage_h_ = size->height;
      if (size->width > 1.f && size->height > 1.f) {
        box_w = size->width;
        box_h = size->height;
      }
    }
    if (box_w <= 1.f || box_h <= 1.f) {
      box_w = box_h = std::min(page_.WindowWidthDp(), 600.f); // before the first layout
    }
  }
  int w = 0;
  int h = 0;
  for (const auto& entry : dims_) {
    if (entry.first == current_id_) {
      w = entry.second.first;
      h = entry.second.second;
    }
  }
  if (w <= 0 || h <= 0 || box_w <= 1.f || box_h <= 1.f) {
    state_.image_w = "0dp";
    state_.image_h = "0dp";
    return;
  }
  const float scale = std::min(box_w / static_cast<float>(w), box_h / static_cast<float>(h));
  state_.image_w = (std::to_string(static_cast<int>(static_cast<float>(w) * scale)) + "dp").c_str();
  state_.image_h = (std::to_string(static_cast<int>(static_cast<float>(h) * scale)) + "dp").c_str();
}

void PictureSendController::Update() {
  if (!IsOpen() || !page_.Registered()) {
    return;
  }
  const std::optional<SizeDp> size = page_.StageSize();
  if (!size) {
    return;
  }
  if (std::abs(size->width - stage_w_) > 0.5f || std::abs(size->height - stage_h_) > 0.5f) {
    FitCurrent();
    Dirty();
  }
}

void PictureSendController::OnSelect(const int index) {
  PictureSendQueue* queue = Queue();
  if (!queue || !IsOpen() || index < 0 || index >= static_cast<int>(queue->Items().size()) || index == current_) {
    return;
  }
  current_ = index;
  Refresh();
}

void PictureSendController::OnPress(const int x) {
  press_x_ = x;
  press_pending_ = true;
}

void PictureSendController::OnRelease(const int x) {
  if (!press_pending_) {
    return; // a release whose press was not on the stage (a drag that began elsewhere) is not a swipe
  }
  press_pending_ = false;
  const int moved = x - press_x_;
  if (moved <= -kSwipeDp) {
    OnSelect(current_ + 1);
  } else if (moved >= kSwipeDp) {
    OnSelect(current_ - 1);
  }
}

void PictureSendController::OnToggleOriginal() {
  PictureSendQueue* queue = Queue();
  if (!queue || !IsOpen() || queue->Started()) {
    return;
  }
  state_.original = !state_.original;
  queue->SetOriginal(state_.original); // the over-limit marks are decided again for the way they would go now
  // An item that is no longer over the limit and has no preview (none was made while it was) gets its turn now.
  for (const PictureSendItem& item : queue->Items()) {
    const bool queued = std::find(jobs_.begin(), jobs_.end(), item.id) != jobs_.end();
    const bool failed = std::find(failed_.begin(), failed_.end(), item.id) != failed_.end();
    if (!item.too_large && item.kind != PictureSendKind::File && item.preview_path.empty() && !queued && !failed &&
        item.id != running_id_ && !dir_.empty()) {
      jobs_.push_back(item.id);
    }
  }
  PumpJobs();
  Refresh();
}

void PictureSendController::OnPlay() {
  PictureSendQueue* queue = Queue();
  if (!queue || !IsOpen() || queue->Started() || !host_.play_video) {
    return;
  }
  const auto& items = queue->Items();
  if (current_ < 0 || current_ >= static_cast<int>(items.size())) {
    return;
  }
  const PictureSendItem& item = items[static_cast<size_t>(current_)];
  if (item.kind == PictureSendKind::Video && !item.path.empty()) {
    host_.play_video(item.path); // the picked copy itself: the player is the system's, nothing here decodes it
  }
}

void PictureSendController::OnRemove() {
  PictureSendQueue* queue = Queue();
  if (!queue || !IsOpen() || queue->Started()) {
    return;
  }
  const auto& items = queue->Items();
  if (current_ < 0 || current_ >= static_cast<int>(items.size())) {
    return;
  }
  const PictureSendItem& item = items[static_cast<size_t>(current_)];
  const uint64_t id = item.id;
  std::vector<std::string> gone;
  for (const std::string& file : {item.preview_path, item.thumb_path}) {
    if (!file.empty()) {
      gone.push_back(file);
    }
  }
  CancelFlag(id)->store(true); // a preview being made for it stops; what it writes is deleted when it reports
  if (!queue->Remove(id)) {
    return;
  }
  if (!gone.empty()) {
    if (std::find(gone.begin(), gone.end(), shown_src_) != gone.end()) {
      shown_src_.clear(); // released here: Refresh must not release it again
    }
    ReleaseTextures(std::move(gone));
  }
  if (queue->Items().empty() && !arriving_) {
    OnBack(); // nothing left: back to the chat
    return;
  }
  Refresh();
  if (host_.queue_changed) {
    host_.queue_changed();
  }
}

void PictureSendController::OnBack() {
  if (!IsOpen()) {
    return;
  }
  const int layer = layer_id_;
  layer_id_ = -1;
  if (flow_.end_modal) {
    flow_.end_modal();
  }
  if (navigation_.close_layer) {
    navigation_.close_layer(layer);
  }
  Leave();
}

void PictureSendController::Leave() {
  // Nothing is sent. What was typed goes back into the chat the pictures were picked in (the queue does that).
  if (PictureSendQueue* queue = Queue()) {
    queue->SetText(Text());
    queue->Back();
  }
  Stop();
  if (host_.left) {
    host_.left();
  }
  if (host_.queue_changed) {
    host_.queue_changed();
  }
}

void PictureSendController::OnSend() {
  PictureSendQueue* queue = Queue();
  if (!queue || !IsOpen() || queue->Started() || queue->SendableCount() == 0) {
    return;
  }
  if (host_.may_send && !host_.may_send()) {
    return; // the host said why (B236: a held chat); the page stays open with its pictures
  }
  queue->SetText(Text());
  if (!queue->Start()) {
    return;
  }
  // Sending began: the queue deleted the page's files; the layer goes and the chat shows the pictures arriving.
  const int layer = layer_id_;
  layer_id_ = -1;
  if (flow_.end_modal) {
    flow_.end_modal();
  }
  if (navigation_.close_layer) {
    navigation_.close_layer(layer);
  }
  Stop();
  if (host_.queue_changed) {
    host_.queue_changed();
  }
}

void PictureSendController::CloseForExit() {
  // Called every frame while the vault is locked: acts once (an open page or something left to clear), then not at
  // all, so the idle chat is not dirtied each frame.
  if (!IsOpen() && dir_.empty() && textures_.empty() && jobs_.empty() && item_cancel_.empty() && !arriving_ &&
      !state_.has_items) {
    return;
  }
  if (IsOpen()) {
    const int layer = layer_id_;
    layer_id_ = -1;
    if (flow_.end_modal) {
      flow_.end_modal();
    }
    if (navigation_.close_layer) {
      navigation_.close_layer(layer);
    }
  }
  Stop();
}

void PictureSendController::Stop() {
  stop_->store(true);
  jobs_.clear();
  for (auto& entry : item_cancel_) {
    entry.second->store(true);
  }
  item_cancel_.clear();
  ReleaseAllTextures();
  // The folder goes at once when nothing can still write into it; otherwise the worker's report deletes it.
  const bool writer_running = worker_running_ && running_session_ == session_;
  if (!writer_running) {
    RemoveDir(dir_);
  }
  dir_.clear();
  shown_src_.clear();
  arriving_ = false;
  any_preview_ = false;
  state_.cells.clear();
  state_.has_items = false;
  state_.show_strip = false;
  state_.current_ready = false;
  state_.current_preparing = false;
  state_.current_src = "";
  state_.can_send = false;
  state_.title = "";
  state_.current_is_file = false;
  state_.show_original = true;
  Dirty();
}

} // namespace pp::dude::present
