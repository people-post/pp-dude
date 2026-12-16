#include "present/chat/GroupLinkSheet.h"

#include "present/GroupLinkText.h"
#include "view/QrSvg.h"
#include "present/QrBrightness.h"
#include "view/QrDisplay.h"
#include "present/QrShownMetrics.h"

#include "common/Utilities.h"
#include "present/types/Names.h"

namespace pp::dude::present {

void GroupLinkSheet::Open(const std::string& group_id) {
  if (group_id.empty() || !ports_.push_sheet || !ports_.load) {
    return;
  }
  group_id_ = group_id;
  link_id_.clear();
  text_.clear();
  model_.state() = GroupLinkView{.loading = true};
  model_.Dirty();
  if (!IsOpen()) {
    PaneSpec spec;
    spec.key = "group_link";
    spec.page_sheet = true;
    layer_id_ = ports_.push_sheet(spec);
    if (ports_.watch_closed) {
      const int layer_id = layer_id_;
      ports_.watch_closed(layer_id, [this, layer_id]() {
        if (layer_id_ == layer_id) {
          layer_id_ = -1;
          ++opening_;
          SyncBrightness();
        }
      });
    }
  }
  const uint64_t opening = ++opening_;
  ports_.load(group_id, [this, opening](Roe<GroupLinkRow> link) {
    if (opening == opening_ && IsOpen()) {
      const bool shown = static_cast<bool>(link);
      Show(std::move(link));
      if (shown && ports_.changed) {
        ports_.changed(); // a new link is in the group's list
      }
    }
  });
}

void GroupLinkSheet::Show(Roe<GroupLinkRow> link) {
  model_.state().loading = false;
  if (!link) {
    model_.state().error = link.error().message.c_str();
    model_.Dirty();
    return;
  }
  link_id_ = link->link_id;
  text_ = link->text;
  model_.state().text = text_.c_str();
  QrShape shape;
  auto qr = QrSvgContent(text_, &shape);
  model_.state().qr_svg_rml = qr ? qr->c_str() : "";
  const QrDisplay display = model_.QrSide(ports_.compact && ports_.compact());
  model_.state().qr_size = display.css.c_str();
  if (qr) {
    ReportQrShown(shape, display);
  }
  model_.state().expiry = GroupLinkExpiryText(link->expires_at, util::NowUnixMs()).c_str();
  model_.state().can_revoke = link->can_revoke;
  model_.Dirty();
  SyncBrightness();
}

void GroupLinkSheet::Close() {
  const int layer_id = layer_id_;
  layer_id_ = -1;
  ++opening_;
  if (layer_id >= 0 && ports_.close_sheet) {
    ports_.close_sheet(layer_id);
  }
  SyncBrightness();
}

void GroupLinkSheet::OnViewportResized() {
  if (!IsOpen() || text_.empty()) {
    return;
  }
  const QrDisplay display = model_.QrSide(ports_.compact && ports_.compact());
  if (model_.state().qr_size != display.css.c_str()) {
    model_.state().qr_size = display.css.c_str();
    model_.Dirty();
  }
}

void GroupLinkSheet::SyncBrightness() {
  QrBrightness().Want(QrBrightnessHold::kGroupLink, IsOpen() && !text_.empty());
}

void GroupLinkSheet::Copy() {
  if (IsOpen() && !text_.empty() && ports_.copied) {
    ports_.copied(text_);
  }
}

void GroupLinkSheet::Revoke() {
  if (!IsOpen() || link_id_.empty() || !model_.state().can_revoke || !ports_.revoke) {
    return;
  }
  ports_.revoke(group_id_, link_id_, [this](const bool revoked) {
    if (!revoked) {
      return;
    }
    Close();
    if (ports_.changed) {
      ports_.changed();
    }
  });
}

} // namespace pp::dude::present
