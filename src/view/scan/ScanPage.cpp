#include "view/scan/ScanPage.h"

#include "view/scan/ElementScanPreview.h"
#include "view/shell/DataModelHost.h"

#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>

#include <utility>

namespace pp::dude::view {

ScanPage::ScanPage(ScanActions actions) : actions_(std::move(actions)) {}

void ScanPage::BindShellNavigation(ShellNavigationPorts ports) {
  navigation_ = std::move(ports);
}

void ScanPage::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_ = std::move(ports);
}

bool ScanPage::RegisterModel(ui::Context* context) {
  context_ = context;
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "qr_scan", [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("status", &status_);
    ctor.Bind("failed", &failed_);
    ctor.Bind("can_show_my_qr", &can_show_my_qr_);
    ctor.Bind("late_hint", &late_hint_);
    ctor.Bind("digits_line", &digits_line_);
    ctor.Bind("late_action", &late_action_);
    ctor.BindEventCallback("scan_late_action", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (on_late_action_) {
        auto action = on_late_action_; // it closes this page, which drops the member
        action();
      }
    });
    ctor.BindEventCallback("cancel_scan", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (actions_.cancel) {
        actions_.cancel();
      }
    });
    ctor.BindEventCallback("retry_scan", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (IsOpen() && actions_.retry) {
        actions_.retry();
      }
    });
    // Like WeChat: "My QR code" under the frame leaves the scan (no result) and shows my code instead.
    ctor.BindEventCallback("scan_show_my_qr", [this](ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
      if (actions_.show_my_qr) {
        actions_.show_my_qr();
      }
    });
  });
}

bool ScanPage::Open() {
  if (!navigation_.push_layer) {
    return false;
  }
  PaneSpec spec;
  spec.key = "qr_scan";
  spec.rml_path = "qr_scan";
  spec.role = PaneRole::Transient;
  spec.full_screen = true; // phones: the camera fills the screen, WeChat style (Kenneth 2026-11-04)
  layer_id_ = navigation_.push_layer(spec);
  if (!IsOpen()) {
    return false;
  }
  if (flow_.begin_modal) {
    flow_.begin_modal(layer_id_, []() { return false; }, [this]() { OnDismissed(); });
  }
  return true;
}

void ScanPage::OnDismissed() {
  preview_ = nullptr;
  layer_id_ = -1;
  if (actions_.dismissed) {
    actions_.dismissed();
  }
}

void ScanPage::Close() {
  preview_ = nullptr;
  ClearLateHint();
  const int layer = std::exchange(layer_id_, -1);
  if (layer >= 0) {
    if (flow_.end_modal) {
      flow_.end_modal();
    }
    if (navigation_.close_layer) {
      navigation_.close_layer(layer);
    }
  }
}

void ScanPage::ClearLateHint() {
  if (late_hint_.empty() && !on_late_action_) {
    return;
  }
  late_hint_ = "";
  late_action_ = "";
  on_late_action_ = nullptr;
  if (context_) {
    DataModelHost::Instance().Dirty("qr_scan", "late_hint");
    DataModelHost::Instance().Dirty("qr_scan", "late_action");
  }
}

void ScanPage::ShowStatus(const std::string& text, const bool failed) {
  status_ = text.c_str();
  failed_ = failed;
  DirtyStatus();
}

void ScanPage::ShowStatusText(const std::string& text) {
  status_ = text.c_str();
  DirtyStatus();
}

void ScanPage::SetCanShowMyQr(const bool can) {
  can_show_my_qr_ = can;
}

void ScanPage::ShowLateHint(const std::string& text, const std::string& action_label, std::function<void()> on_action) {
  if (!IsOpen()) {
    return;
  }
  late_hint_ = text.c_str();
  late_action_ = action_label.c_str();
  on_late_action_ = std::move(on_action);
  if (context_) {
    DataModelHost::Instance().Dirty("qr_scan", "late_hint");
    DataModelHost::Instance().Dirty("qr_scan", "late_action");
  }
}

void ScanPage::SetDigitsLine(const std::string& text) {
  digits_line_ = text.c_str();
  if (context_) {
    DataModelHost::Instance().Dirty("qr_scan", "digits_line");
  }
}

void ScanPage::ShowFrame(const int width, const int height, std::vector<uint8_t> rgba, const bool mirrored) {
  if (!context_) {
    return;
  }
  if (!preview_) {
    FindPreview();
  }
  auto* preview = dynamic_cast<ElementScanPreview*>(preview_.get());
  if (!preview && preview_) {
    preview_ = nullptr; // the id now names something else: look again
    FindPreview();
    preview = dynamic_cast<ElementScanPreview*>(preview_.get());
  }
  if (preview) {
    preview->SetMirrored(mirrored);
    preview->SetFrame(width, height, std::move(rgba));
  }
}

// Looked up once per scan surface; the observer pointer empties itself when the element goes away.
void ScanPage::FindPreview() {
  for (int i = 0; i < context_->GetNumDocuments(); ++i) {
    auto* document = context_->GetDocument(i);
    auto* element = document ? document->GetElementById("qr-scan-preview") : nullptr;
    if (dynamic_cast<ElementScanPreview*>(element)) {
      preview_ = element->GetObserverPtr();
      return;
    }
  }
}

void ScanPage::RequestNextFrame() {
  if (IsOpen() && context_) {
    context_->RequestNextUpdate(1.0 / 60.0);
  }
}

void ScanPage::DirtyStatus() {
  if (context_) {
    DataModelHost::Instance().Dirty("qr_scan", "status");
    DataModelHost::Instance().Dirty("qr_scan", "failed");
  }
}

} // namespace pp::dude::view
