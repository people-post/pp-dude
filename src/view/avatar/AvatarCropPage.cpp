#include "view/avatar/AvatarCropPage.h"

#include "view/avatar/ElementAvatarCrop.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pp::dude::view {

namespace {
constexpr double kMargin = 48.0;
constexpr double kMaxDiameter = 320.0;
// One wheel unit scrolls 80 dp in the UI library (Context.cpp UNIT_SCROLL_LENGTH); the zoom reads it as that many px.
constexpr double kWheelUnitPx = 80.0;
} // namespace

double AvatarCropViewportDiameter(const double element_w_dp, const double element_h_dp) {
  return std::max(1.0, std::min({element_w_dp - kMargin, element_h_dp - kMargin, kMaxDiameter}));
}

double AvatarCropWheelFactor(const double wheel_delta_y) {
  if (!std::isfinite(wheel_delta_y)) {
    return 1.0;
  }
  return std::clamp(std::pow(1.0015, -wheel_delta_y * kWheelUnitPx), 0.9, 1.1);
}

AvatarCropPage::AvatarCropPage(AvatarCropActions actions) : actions_(std::move(actions)) {}

AvatarCropPage::~AvatarCropPage() = default;

void AvatarCropPage::BindShellNavigation(ShellNavigationPorts ports) {
  navigation_ = std::move(ports);
}
void AvatarCropPage::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_ = std::move(ports);
}

bool AvatarCropPage::RegisterModel(ui::Context* context) {
  context_ = context;
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "avatar_crop", [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("crop_loading", &loading_);
    ctor.Bind("crop_locked", &locked_);
    ctor.Bind("crop_uploading", &uploading_);
    ctor.BindEventCallback("crop_cancel", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (AvatarCropButtons::CanCancel(locked_) && actions_.cancel) {
        actions_.cancel();
      }
    });
    ctor.BindEventCallback("crop_rotate",
                           [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) { Rotate(); });
    ctor.BindEventCallback("crop_done", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) { Done(); });
  });
}

void AvatarCropPage::Dirty() {
  if (context_) {
    DataModelHost::Instance().Dirty("avatar_crop", "crop_loading");
    DataModelHost::Instance().Dirty("avatar_crop", "crop_locked");
    DataModelHost::Instance().Dirty("avatar_crop", "crop_uploading");
  }
}

bool AvatarCropPage::Open() {
  if (!navigation_.push_layer) {
    return false;
  }
  PaneSpec spec;
  spec.key = "avatar_crop";
  spec.rml_path = "avatar_crop";
  spec.role = PaneRole::Transient;
  spec.full_screen = true;
  layer_id_ = navigation_.push_layer(spec);
  if (!IsOpen()) {
    return false;
  }
  loading_ = true;
  locked_ = false;
  if (flow_.begin_modal) {
    // Back while "Done" is in flight is swallowed; otherwise it cancels the page (OnDismissed).
    flow_.begin_modal(layer_id_, [this]() { return locked_; }, [this]() { OnDismissed(); });
  }
  SyncPaused();
  Dirty();
  return true;
}

void AvatarCropPage::ShowPicture(const int full_width, const int full_height, const int width, const int height,
                                 std::vector<uint8_t> rgba) {
  if (!IsOpen()) {
    return;
  }
  frame_.emplace(full_width, full_height, 1.0);
  pending_picture_ = Picture{width, height, std::move(rgba)};
  // The page stays "loading" until the element has the picture: Tick delivers it as soon as the element exists.
  DeliverPicture();
}

void AvatarCropPage::DeliverPicture() {
  if (!pending_picture_ || !frame_) {
    return;
  }
  auto* crop = dynamic_cast<ElementAvatarCrop*>(FindSurface());
  if (!crop) {
    return;
  }
  const ui::Vector2f box = crop->GetBox().GetSize(ui::BoxArea::Content);
  const float ratio = context_ ? context_->GetDensityIndependentPixelRatio() : 1.0f;
  frame_->SetViewportDiameter(AvatarCropViewportDiameter(box.x / ratio, box.y / ratio));
  crop->SetImage(pending_picture_->width, pending_picture_->height, std::move(pending_picture_->rgba));
  pending_picture_.reset();
  loading_ = false;
  view_dirty_ = true;
  SyncPaused();
  Dirty();
}

ui::Element* AvatarCropPage::FindSurface() {
  if (surface_ && dynamic_cast<ElementAvatarCrop*>(surface_.get())) {
    return surface_.get();
  }
  if (!context_) {
    return nullptr;
  }
  for (int i = 0; i < context_->GetNumDocuments(); ++i) {
    auto* document = context_->GetDocument(i);
    auto* element = document ? document->GetElementById("avatar-crop-surface") : nullptr;
    if (dynamic_cast<ElementAvatarCrop*>(element)) {
      surface_ = element->GetObserverPtr();
      element->AddEventListener(ui::EventId::Mousedown, this);
      element->AddEventListener(ui::EventId::Mousescroll, this);
      listening_ = true;
      return element;
    }
  }
  return nullptr;
}

void AvatarCropPage::SyncPaused() {
  // Loading, or "Done" in flight (a PIN pad may be over the page): every finger passes through untouched.
  touch_.SetPaused(loading_ || locked_ || !IsOpen());
}

TouchSpace AvatarCropPage::CurrentTouchSpace(ui::Context* context) {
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
  return space;
}

void AvatarCropPage::Tick() {
  if (!IsOpen()) {
    return;
  }
  ui::Element* surface = FindSurface();
  if (!surface || !frame_ || !context_) {
    return;
  }
  DeliverPicture();
  const ui::Vector2f box = surface->GetBox().GetSize(ui::BoxArea::Content);
  const float ratio =
      context_->GetDensityIndependentPixelRatio() > 0.0f ? context_->GetDensityIndependentPixelRatio() : 1.0f;
  const double diameter = AvatarCropViewportDiameter(box.x / ratio, box.y / ratio);
  if (diameter != frame_->viewport_diameter()) {
    frame_->SetViewportDiameter(diameter);
    view_dirty_ = true;
  }
  if (const std::optional<FingerGestureDelta> moved = touch_.Take()) {
    frame_->ApplyGesture(*moved);
    view_dirty_ = true;
  }
  if (view_dirty_) {
    PushView();
  }
}

void AvatarCropPage::PushView() {
  view_dirty_ = false;
  auto* crop = dynamic_cast<ElementAvatarCrop*>(surface_.get());
  if (crop && frame_) {
    crop->SetView(frame_->Quad(), frame_->viewport_diameter());
  }
}

void AvatarCropPage::NotifyFrameEnd() {
  if (IsOpen() && context_ && (touch_.Tracking() || dragging_ || loading_)) {
    context_->RequestNextUpdate(1.0 / 60.0);
  }
}

void AvatarCropPage::Rotate() {
  if (!AvatarCropButtons::CanRotate(loading_, locked_, frame_.has_value())) {
    return;
  }
  frame_->RotateQuarter();
  PushView();
}

void AvatarCropPage::Done() {
  if (!AvatarCropButtons::CanDone(loading_, locked_, frame_.has_value()) || !actions_.done) {
    return;
  }
  // Freeze everything: buttons off, fingers and mouse stop, the parameters are read once, now. The movement already
  // summed this frame is applied first (pausing the touch drops it): it is part of what the user sees.
  Tick();
  locked_ = true;
  EndMouseDrag();
  SyncPaused();
  Dirty();
  actions_.done();
}

void AvatarCropPage::Unlock() {
  if (!IsOpen()) {
    return;
  }
  uploading_ = false;
  locked_ = false;
  SyncPaused();
  Dirty();
}

void AvatarCropPage::SetUploading(const bool running) {
  if (!IsOpen()) {
    return;
  }
  uploading_ = running;
  Dirty();
}

void AvatarCropPage::ProcessEvent(ui::Event& event) {
  if (locked_ || loading_ || !frame_ || !context_) {
    return;
  }
  const float ratio =
      context_->GetDensityIndependentPixelRatio() > 0.0f ? context_->GetDensityIndependentPixelRatio() : 1.0f;
  const float x = event.GetParameter<float>("mouse_x", 0.0f);
  const float y = event.GetParameter<float>("mouse_y", 0.0f);
  switch (event.GetId()) {
    case ui::EventId::Mousedown: {
      if (event.GetParameter<int>("button", 0) != 0 || dragging_) {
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
        frame_->Pan((x - drag_x_) / ratio, (y - drag_y_) / ratio);
        drag_x_ = x;
        drag_y_ = y;
        PushView();
      }
      break;
    case ui::EventId::Mouseup:
      EndMouseDrag();
      break;
    case ui::EventId::Mousescroll: {
      ui::Element* surface = surface_.get();
      if (!surface) {
        return;
      }
      const ui::Vector2f at = surface->GetAbsoluteOffset(ui::BoxArea::Content);
      const ui::Vector2f size = surface->GetBox().GetSize(ui::BoxArea::Content);
      const AvatarCropFrame::Point focus{(x - (at.x + size.x * 0.5f)) / ratio, (y - (at.y + size.y * 0.5f)) / ratio};
      frame_->ZoomAt(focus, AvatarCropWheelFactor(event.GetParameter<float>("wheel_delta_y", 0.0f)));
      PushView();
      event.StopPropagation(); // the page must not scroll under the wheel
      break;
    }
    default:
      break;
  }
}

void AvatarCropPage::EndMouseDrag() {
  dragging_ = false;
  if (drag_doc_) {
    drag_doc_->RemoveEventListener(ui::EventId::Mousemove, this, true);
    drag_doc_->RemoveEventListener(ui::EventId::Mouseup, this, true);
  }
  drag_doc_ = nullptr;
}

void AvatarCropPage::Reset() {
  EndMouseDrag();
  if (surface_ && listening_) {
    surface_->RemoveEventListener(ui::EventId::Mousedown, this);
    surface_->RemoveEventListener(ui::EventId::Mousescroll, this);
  }
  listening_ = false;
  surface_ = nullptr;
  touch_.Clear();
  frame_.reset();
  loading_ = false;
  locked_ = false;
  uploading_ = false;
  view_dirty_ = false;
  layer_id_ = -1;
  pending_picture_.reset();
  Dirty();
}

void AvatarCropPage::OnDismissed() {
  if (actions_.dismissed) {
    actions_.dismissed();
  }
  Reset();
}

void AvatarCropPage::Close() {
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
