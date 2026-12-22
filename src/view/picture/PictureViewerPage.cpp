#include "view/picture/PictureViewerPage.h"

#include "view/picture/ElementPictureViewer.h"
#include "view/shell/DataModelHost.h"
#include "view/shell/ShellSwipeBackGesture.h"
#include "view/touch/WheelZoom.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {
constexpr const char* kModel = "picture_viewer";
constexpr const char* kSurfaceId = "picture-viewer-surface";
} // namespace

PictureViewerPage::PictureViewerPage() {
  touch_.SetDoubleTaps(true);
}

PictureViewerPage::~PictureViewerPage() {
  EndMouseDrag();
}

void PictureViewerPage::BindShellNavigation(ShellNavigationPorts ports) {
  navigation_ = std::move(ports);
}
void PictureViewerPage::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_ = std::move(ports);
}

bool PictureViewerPage::RegisterModel(ui::Context* context) {
  context_ = context;
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, kModel, [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("pv_title", &title_);
    ctor.Bind("pv_note", &note_);
    ctor.Bind("pv_has_picture", &has_picture_);
    ctor.Bind("pv_can_open", &can_open_);
    ctor.Bind("pv_can_share", &can_share_);
    ctor.BindEventCallback("pv_close", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (IsOpen()) {
        UserClosed();
      }
    });
    ctor.BindEventCallback("pv_open_elsewhere", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (IsOpen() && actions_.open_elsewhere) {
        actions_.open_elsewhere();
      }
    });
    ctor.BindEventCallback("pv_share",
                           [this](ui::DataModelHandle, ui::Event& event, const ui::VariantList&) { Share(event); });
  });
}

void PictureViewerPage::Dirty() {
  if (!context_) {
    return;
  }
  for (const char* name : {"pv_title", "pv_note", "pv_has_picture", "pv_can_open", "pv_can_share"}) {
    DataModelHost::Instance().Dirty(kModel, name);
  }
}

bool PictureViewerPage::Open(PictureViewerPicture picture, PictureViewerActions actions) {
  if (IsOpen()) {
    // A second picture replaces the first in place: same layer, same modal slot, the old owner is not told.
    actions_ = std::move(actions);
    TakePicture(std::move(picture));
    return true;
  }
  if (!navigation_.push_layer) {
    return false;
  }
  PaneSpec spec;
  spec.key = kModel;
  spec.rml_path = kModel;
  spec.role = PaneRole::Transient;
  spec.full_screen = true;
  layer_id_ = navigation_.push_layer(spec);
  if (!IsOpen()) {
    return false;
  }
  actions_ = std::move(actions);
  if (flow_.begin_modal) {
    // The back key and a swipe close the page through the flow coordinator; nothing is in flight.
    flow_.begin_modal(layer_id_, []() { return false; }, [this]() { OnDismissed(); });
  }
  TakePicture(std::move(picture));
  return true;
}

void PictureViewerPage::TakePicture(PictureViewerPicture picture) {
  EndMouseDrag();
  touch_.Clear();
  title_ = picture.title;
  const bool drawable = picture.width > 0 && picture.height > 0 && picture.rgba &&
                        picture.rgba->size() == static_cast<size_t>(picture.width) * picture.height * 4;
  if (drawable) {
    width_ = picture.width;
    height_ = picture.height;
    rgba_ = std::move(picture.rgba);
    frame_.emplace(width_, height_);
    note_ = "";
  } else {
    width_ = 0;
    height_ = 0;
    rgba_.reset();
    frame_.reset();
    note_ = picture.note;
  }
  has_picture_ = drawable;
  can_open_ = static_cast<bool>(actions_.open_elsewhere);
  can_share_ = static_cast<bool>(actions_.share);
  pending_ = drawable;
  view_dirty_ = drawable;
  DeliverPicture();
  SyncPaused();
  Dirty();
}

void PictureViewerPage::DeliverPicture() {
  if (!pending_) {
    return;
  }
  auto* viewer = dynamic_cast<ElementPictureViewer*>(FindSurface());
  if (!viewer) {
    return; // the layer's document is not there yet: Tick tries again
  }
  viewer->SetImage(width_, height_, rgba_);
  pending_ = false;
  view_dirty_ = true;
}

ui::Element* PictureViewerPage::FindSurface() {
  if (surface_ && dynamic_cast<ElementPictureViewer*>(surface_.get())) {
    return surface_.get();
  }
  if (!context_) {
    return nullptr;
  }
  for (int i = 0; i < context_->GetNumDocuments(); ++i) {
    auto* document = context_->GetDocument(i);
    auto* element = document ? document->GetElementById(kSurfaceId) : nullptr;
    if (dynamic_cast<ElementPictureViewer*>(element)) {
      surface_ = element->GetObserverPtr();
      element->AddEventListener(ui::EventId::Mousedown, this);
      element->AddEventListener(ui::EventId::Mousescroll, this);
      element->AddEventListener(ui::EventId::Dblclick, this);
      listening_ = true;
      return element;
    }
  }
  return nullptr;
}

bool PictureViewerPage::YieldsFingers() {
  if (!covered_ || !covered_()) {
    return false;
  }
  touch_.Clear(); // a drag or pinch under the dialog ends here; the next finger after it starts afresh
  return true;
}

void PictureViewerPage::SyncPaused() {
  // No picture (a note instead): every finger passes through untouched, to the buttons.
  touch_.SetPaused(!IsOpen() || !frame_);
}

TouchSpace PictureViewerPage::CurrentTouchSpace(ui::Context* context) {
  TouchSpace space;
  const ui::Vector2i dims = context->GetDimensions();
  space.window_w_px = static_cast<float>(dims.x);
  space.window_h_px = static_cast<float>(dims.y);
  space.px_per_dp = context->GetDensityIndependentPixelRatio();
  if (ui::Element* surface = FindSurface()) {
    const float ratio = space.px_per_dp > 0.0f ? space.px_per_dp : 1.0f;
    const ui::Vector2f at = surface->GetAbsoluteOffset(ui::BoxArea::Content);
    const ui::Vector2f size = surface->GetBox().GetSize(ui::BoxArea::Content);
    space.box_x = at.x / ratio;
    space.box_y = at.y / ratio;
    space.box_w = size.x / ratio;
    space.box_h = size.y / ratio;
  }
  // The page's left edge strip is the shell's swipe back (the picture starts at the screen's left).
  space.edge_pass_dp = ShellSwipeBackGesture::kEdgeSwipeWidthDp;
  return space;
}

bool PictureViewerPage::SyncViewport() {
  ui::Element* surface = FindSurface();
  if (!surface || !frame_ || !context_) {
    return false;
  }
  const ui::Vector2f box = surface->GetBox().GetSize(ui::BoxArea::Content);
  const float ratio = context_->GetDensityIndependentPixelRatio();
  if (box.x <= 0 || box.y <= 0 || ratio <= 0.0f) {
    return false;
  }
  const PictureViewFrame::Rect before = frame_->Shown();
  frame_->SetViewport(box.x / ratio, box.y / ratio, ratio);
  const PictureViewFrame::Rect after = frame_->Shown();
  if (before.x != after.x || before.y != after.y || before.width != after.width || before.height != after.height) {
    view_dirty_ = true;
  }
  return true;
}

void PictureViewerPage::Tick() {
  if (!IsOpen()) {
    return;
  }
  DeliverPicture();
  if (!SyncViewport()) {
    return;
  }
  const bool held = touch_.Tracking() || dragging_;
  if (const std::optional<FingerGestureDelta> moved = touch_.Take()) {
    // As the gesture header says: the pan, then the zoom about the fingers' midpoint (two fingers do not turn it).
    frame_->Pan(moved->pan_dx, moved->pan_dy, true);
    pinched_ = pinched_ || moved->HasPinch();
    if (moved->scale != 1.0) {
      frame_->ZoomAt(moved->focus_x, moved->focus_y, moved->scale, true);
    }
    view_dirty_ = true;
  }
  if (held_ && !held && !pinched_ && frame_->PullCloses()) {
    UserClosed(); // pulled far enough by one finger: let go, the page closes
    return;
  }
  if (!held) {
    pinched_ = false; // a pinch's drift never closes; the next hold starts clean
  }
  held_ = held;
  const auto now = std::chrono::steady_clock::now();
  if (!held && frame_->Loose()) {
    // Below the fit or pulled, let go: it springs back. At least a 240th of a second a frame, so it always ends.
    const double seconds = std::chrono::duration<double>(now - last_tick_).count();
    frame_->Settle(std::max(1.0 / 240.0, seconds));
    view_dirty_ = true;
  }
  last_tick_ = now;
  if (const std::optional<DoubleTap::Point> tapped = touch_.TakeDoubleTap()) {
    frame_->DoubleTap(tapped->x, tapped->y);
    view_dirty_ = true;
  }
  if (view_dirty_) {
    PushView();
  }
}

void PictureViewerPage::PushView() {
  view_dirty_ = false;
  auto* viewer = dynamic_cast<ElementPictureViewer*>(surface_.get());
  if (viewer && frame_) {
    viewer->SetView(frame_->Shown());
  }
}

void PictureViewerPage::NotifyFrameEnd() {
  if (IsOpen() && context_ && (touch_.Tracking() || dragging_ || pending_ || (frame_ && frame_->Loose()))) {
    context_->RequestNextUpdate(1.0 / 60.0);
  }
}

bool PictureViewerPage::FromSurface(const float x, const float y, double& x_dp, double& y_dp) {
  ui::Element* surface = surface_.get();
  const float ratio = context_ ? context_->GetDensityIndependentPixelRatio() : 0.0f;
  if (!surface || ratio <= 0.0f) {
    return false;
  }
  const ui::Vector2f at = surface->GetAbsoluteOffset(ui::BoxArea::Content);
  const ui::Vector2f size = surface->GetBox().GetSize(ui::BoxArea::Content);
  x_dp = (x - (at.x + size.x * 0.5f)) / ratio;
  y_dp = (y - (at.y + size.y * 0.5f)) / ratio;
  return true;
}

void PictureViewerPage::ProcessEvent(ui::Event& event) {
  if (!IsOpen() || !frame_ || !context_ || !SyncViewport()) {
    return;
  }
  const float ratio = context_->GetDensityIndependentPixelRatio();
  const float x = event.GetParameter<float>("mouse_x", 0.0f);
  const float y = event.GetParameter<float>("mouse_y", 0.0f);
  switch (event.GetId()) {
    case ui::EventId::Mousedown: {
      // A finger's press here is one the touch side passed (the edge strip): the shell's swipe back takes it.
      if (event.GetParameter<int>("button", 0) != 0 || dragging_ || context_->HasActiveTouch()) {
        return;
      }
      ui::Element* target = event.GetTargetElement();
      ui::ElementDocument* doc = target ? target->GetOwnerDocument() : nullptr;
      if (!doc) {
        return;
      }
      dragging_ = true;
      drag_x_ = x;
      drag_y_ = y;
      drag_doc_ = doc->GetObserverPtr();
      doc->AddEventListener(ui::EventId::Mousemove, this, true);
      doc->AddEventListener(ui::EventId::Mouseup, this, true);
      break;
    }
    case ui::EventId::Mousemove:
      if (dragging_) {
        frame_->Pan((x - drag_x_) / ratio, (y - drag_y_) / ratio, true);
        drag_x_ = x;
        drag_y_ = y;
        PushView();
      }
      break;
    case ui::EventId::Mouseup:
      EndMouseDrag();
      break;
    case ui::EventId::Mousescroll: {
      double fx = 0.0;
      double fy = 0.0;
      if (FromSurface(x, y, fx, fy)) {
        frame_->ZoomAt(fx, fy, WheelZoomFactor(event.GetParameter<float>("wheel_delta_y", 0.0f)));
        PushView();
      }
      event.StopPropagation(); // the page must not scroll under the wheel
      break;
    }
    case ui::EventId::Dblclick: {
      double fx = 0.0;
      double fy = 0.0;
      if (FromSurface(x, y, fx, fy)) {
        frame_->DoubleTap(fx, fy);
        PushView();
      }
      break;
    }
    default:
      break;
  }
}

void PictureViewerPage::Share(ui::Event& event) {
  if (!IsOpen() || !actions_.share) {
    return;
  }
  ui::Element* button = event.GetCurrentElement();
  ui::Vector2i anchor(0, 0);
  if (button) {
    const ui::Vector2f at = button->GetAbsoluteOffset(ui::BoxArea::Border);
    const ui::Vector2f size = button->GetBox().GetSize(ui::BoxArea::Border);
    anchor = ui::Vector2i(static_cast<int>(std::lround(at.x + size.x * 0.5f)),
                          static_cast<int>(std::lround(at.y + size.y * 0.5f)));
  }
  actions_.share(anchor);
}

void PictureViewerPage::EndMouseDrag() {
  dragging_ = false;
  if (drag_doc_) {
    drag_doc_->RemoveEventListener(ui::EventId::Mousemove, this, true);
    drag_doc_->RemoveEventListener(ui::EventId::Mouseup, this, true);
  }
  drag_doc_ = nullptr;
}

void PictureViewerPage::Reset() {
  EndMouseDrag();
  if (surface_ && listening_) {
    surface_->RemoveEventListener(ui::EventId::Mousedown, this);
    surface_->RemoveEventListener(ui::EventId::Mousescroll, this);
    surface_->RemoveEventListener(ui::EventId::Dblclick, this);
  }
  listening_ = false;
  surface_ = nullptr;
  touch_.Clear();
  frame_.reset();
  width_ = 0;
  height_ = 0;
  rgba_.reset();
  pending_ = false;
  view_dirty_ = false;
  held_ = false;
  pinched_ = false;
  layer_id_ = -1;
  actions_ = {};
  title_ = "";
  note_ = "";
  has_picture_ = false;
  can_open_ = false;
  can_share_ = false;
  SyncPaused();
  Dirty();
}

void PictureViewerPage::UserClosed() {
  // Taken first and called last: the owner's callback may open another picture, which must not be reset with this one.
  const std::function<void()> dismissed = std::move(actions_.dismissed);
  Close();
  if (dismissed) {
    dismissed();
  }
}

void PictureViewerPage::OnDismissed() {
  // The shell closed the layer itself (back key, swipe, a layer sweep) and ended the modal: only forget the page.
  const std::function<void()> dismissed = std::move(actions_.dismissed);
  Reset();
  if (dismissed) {
    dismissed();
  }
}

void PictureViewerPage::Close() {
  const int layer = layer_id_;
  Reset();
  if (layer >= 0) {
    if (flow_.end_modal) {
      flow_.end_modal();
    }
    if (navigation_.close_layer) {
      navigation_.close_layer(layer);
    }
  }
}

} // namespace pp::dude::view
