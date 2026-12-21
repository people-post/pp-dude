#include "present/nodes/NodePayPage.h"

#include "common/Utilities.h"
#include "i18n/LocalizationService.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** A quote buys one month: the friend pays again when it runs out. */
constexpr uint64_t kQuotePeriods = 1;

} // namespace

NodePayPage::NodePayPage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view,
                         std::function<void(const std::string&, const NodeRelayPayment&)> on_status)
    : commands_(commands), app_(app), view_(view), on_status_(std::move(on_status)), work_([this](const bool busy) {
        if (view_.busy) {
          view_.busy(busy);
        }
      }) {}

int64_t NodePayPage::Now() const {
  return app_.now_ms ? app_.now_ms() : util::NowUnixMs();
}

bool NodePayPage::Shown() const {
  return page_id_ != 0 && (!app_.page_open || app_.page_open(page_id_));
}

void NodePayPage::Open(const std::string& key, const std::string& title) {
  if (key.empty() || !commands_.pay) {
    return;
  }
  if (!Shown() || key != key_) {
    work_.Forget();
    key_ = key;
    title_ = title;
    request_.clear();
    if (view_.pay) {
      view_.pay(view::PayRequestView{.state = Tr("settings.relay_pay.asking").c_str()});
    }
    if (!Shown()) {
      page_id_ = app_.push_page ? app_.push_page(view::kNodePayKey) : 0;
    }
  }
  CheckAgain();
}

void NodePayPage::CheckAgain() {
  if (key_.empty() || !commands_.pay) {
    return;
  }
  work_.Run<Roe<NodeRelayPayment>>(
      [pay = commands_.pay, key = key_, now = Now()]() {
        // The status first: a pending quote keeps its reference, so a payment already sent to it is not lost.
        Roe<NodeRelayPayment> status = pay(key, 0);
        return (!status || RelayPayStatusSuffices(*status, now)) ? status : pay(key, kQuotePeriods);
      },
      [this, key = key_](Roe<NodeRelayPayment> payment) {
        if (!payment) {
          request_.clear();
          if (view_.pay) {
            view_.pay(PayRequestRefused(payment.error()));
          }
          return;
        }
        if (on_status_) {
          on_status_(key, *payment);
        }
        const view::PayRequestView shown = PayRequestFor(*payment, title_, Now(), static_cast<bool>(app_.open_link));
        request_ = shown.request.c_str();
        if (view_.pay) {
          view_.pay(shown);
        }
      });
}

void NodePayPage::Copy() {
  if (!request_.empty() && app_.copy && app_.copy(request_) && app_.ok) {
    app_.ok(Tr("settings.relay_pay.copied"));
  }
}

void NodePayPage::OpenWallet() {
  if (request_.empty() || !app_.open_link) {
    return;
  }
  // Copied first, every time (ND006): a system may hand the link on without knowing whether a wallet took it (Linux's
  // xdg-open), so the person can always paste it.
  const bool copied = app_.copy && app_.copy(request_);
  const bool opened = app_.open_link(request_);
  if (app_.ok && (opened || copied)) {
    app_.ok(Tr(!opened ? "nodes.pay.no_wallet" : copied ? "nodes.pay.opening" : "nodes.pay.opening_only"));
  }
}

void NodePayPage::Returned() {
  if (Shown()) {
    CheckAgain();
  }
}

void NodePayPage::NodeGone(const std::string& key) {
  if (key != key_) {
    return;
  }
  work_.Forget();
  if (Shown() && app_.close_page) {
    app_.close_page(page_id_);
  }
  page_id_ = 0;
  key_.clear();
  request_.clear();
}

} // namespace pp::dude::present
