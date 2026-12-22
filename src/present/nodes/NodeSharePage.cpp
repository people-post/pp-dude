#include "present/nodes/NodeSharePage.h"

#include "i18n/LocalizationService.h"
#include "present/QrShownMetrics.h"
#include "present/settings/NodeRelays.h"
#include "view/QrDisplay.h"
#include "view/QrSvg.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

NodeSharePage::NodeSharePage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view)
    : commands_(commands), app_(app), view_(view), work_([this](const bool busy) {
        shown_.busy = busy;
        Show();
      }) {}

bool NodeSharePage::Shown() const {
  return page_id_ != 0 && (!app_.page_open || app_.page_open(page_id_));
}

void NodeSharePage::Show() {
  if (view_.share) {
    view_.share(shown_);
  }
}

void NodeSharePage::Open(const std::string& key) {
  auto read = commands_.link_text;
  if (key.empty() || !read || !view_.share) {
    return;
  }
  work_.Forget();
  key_ = key;
  link_.clear();
  shown_ = view::NodeShareShown{.busy = work_.Busy()};
  if (!Shown()) {
    page_id_ = app_.push_page ? app_.push_page(view::kNodeShareKey) : 0;
  }
  Show();
  work_.Run<Roe<std::string>>([read, key]() { return read(key); },
                              [this](Roe<std::string> text) {
                                if (!text) {
                                  shown_.error = NodeRelayFailureText(text.error()).c_str();
                                  Show();
                                  return;
                                }
                                link_ = std::move(*text);
                                shown_.link = link_.c_str();
                                QrShape shape;
                                const auto qr = QrSvgContent(link_, &shape);
                                shown_.qr_svg_rml = qr ? qr->c_str() : "";
                                if (view_.qr_display) {
                                  const view::QrDisplay display = view_.qr_display(app_.compact && app_.compact());
                                  shown_.qr_size = display.css.c_str();
                                  if (qr) {
                                    ReportQrShown(shape, display);
                                  }
                                }
                                Show();
                              });
}

void NodeSharePage::Copy() {
  if (link_.empty() || !Shown() || !app_.copy) {
    return;
  }
  if (app_.copy(link_) && app_.ok) {
    app_.ok(Tr("nodes.share.copied"));
  }
}

void NodeSharePage::NodeGone(const std::string& key) {
  if (key != key_) {
    return;
  }
  work_.Forget();
  if (Shown() && app_.close_page) {
    app_.close_page(page_id_);
  }
  page_id_ = 0;
  key_.clear();
  link_.clear();
}

} // namespace pp::dude::present
