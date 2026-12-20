#include "view/QrFullController.h"

#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Context.h>

#include <algorithm>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {
/** The side when there is no window to read (a test): a 360dp phone. */
constexpr int kFallbackSideDp = 360;
/** The digits under the code (their margin, line and a little air): never covered by a tall code. */
constexpr int kDigitsBlockDp = 72;
} // namespace

void QrFullController::BindShellNavigation(ShellNavigationPorts ports) {
  navigation_ = std::move(ports);
}

void QrFullController::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_ = std::move(ports);
}

int QrFullController::SideFor(const float width_dp, const float height_dp) {
  return std::max(1, static_cast<int>(std::min(width_dp, height_dp - kDigitsBlockDp)));
}

bool QrFullController::RegisterModel(ui::Context* context) {
  context_ = context;
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "qr_full", [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("qr_full_svg_rml", &svg_);
    ctor.Bind("qr_full_code", &code_);
    ctor.Bind("qr_full_side", &side_);
    ctor.BindEventCallback("qr_full_close",
                           [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) { CloseByPerson(); });
  });
}

bool QrFullController::FitsHere() const {
  if (navigation_.snapshot) {
    const ShellChromeSnapshot chrome = navigation_.snapshot();
    if (chrome.column_layout != ColumnLayout::Stacked || chrome.call_shown) {
      return false;
    }
  }
  if (context_ != nullptr && context_->GetDimensions().x > context_->GetDimensions().y) {
    return false;
  }
  return true;
}

bool QrFullController::Open(const std::string& qr_svg, const std::string& digits, std::function<void()> on_closed,
                            const Owner owner) {
  if (qr_svg.empty() || IsOpen() || !navigation_.push_layer || !FitsHere()) {
    return false;
  }
  int side = kFallbackSideDp;
  if (context_ != nullptr) {
    const float ratio = context_->GetDensityIndependentPixelRatio();
    const float scale = ratio > 0.f ? ratio : 1.f;
    side = SideFor(static_cast<float>(context_->GetDimensions().x) / scale,
                   static_cast<float>(context_->GetDimensions().y) / scale);
  }
  svg_ = qr_svg.c_str();
  code_ = digits.c_str();
  side_ = (std::to_string(side) + "dp").c_str();
  on_closed_ = std::move(on_closed);
  DataModelHost& model = DataModelHost::Instance();
  model.Dirty("qr_full", "qr_full_svg_rml");
  model.Dirty("qr_full", "qr_full_code");
  model.Dirty("qr_full", "qr_full_side");
  PaneSpec spec;
  spec.key = "qr_full";
  spec.rml_path = "qr_full";
  spec.role = PaneRole::Transient;
  spec.full_screen = true;
  layer_id_ = navigation_.push_layer(spec);
  if (!IsOpen()) {
    on_closed_ = nullptr;
    return false;
  }
  owner_ = owner;
  if (flow_.begin_modal) {
    // The back key and a swipe cancel through the flow coordinator: that is "Back", and it ends here.
    flow_.begin_modal(
        layer_id_, []() { return false; },
        [this]() {
          layer_id_ = -1;
          CloseByPersonDone();
        });
  }
  return true;
}

void QrFullController::CloseByPersonDone() {
  owner_ = Owner::None;
  svg_ = "";
  code_ = "";
  std::function<void()> done = std::move(on_closed_);
  on_closed_ = nullptr;
  if (done) {
    done();
  }
}

void QrFullController::CloseByPerson() {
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
  CloseByPersonDone();
}

void QrFullController::Close(const Owner owner) {
  if (IsOpen() && owner_ == owner) {
    Close();
  }
}

void QrFullController::CloseAndNotify() {
  if (!IsOpen()) {
    return;
  }
  std::function<void()> done = std::move(on_closed_);
  Close();
  if (done) {
    done();
  }
}

void QrFullController::OnShellLayoutSynced() {
  if (IsOpen() && !FitsHere()) {
    CloseAndNotify();
  }
}

void QrFullController::Close() {
  const int layer = layer_id_;
  layer_id_ = -1;
  owner_ = Owner::None;
  on_closed_ = nullptr;
  if (layer < 0) {
    return;
  }
  if (flow_.end_modal) {
    flow_.end_modal();
  }
  if (navigation_.close_layer) {
    navigation_.close_layer(layer);
  }
  svg_ = "";
  code_ = "";
}

} // namespace pp::dude::view
