#include "present/nodes/NodeEndPage.h"

#include "common/Utilities.h"
#include "i18n/LocalizationService.h"
#include "present/settings/NodeRelays.h"
#include "present/settings/RelayPayment.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;

} // namespace

NodeEndPage::NodeEndPage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view)
    : commands_(commands), app_(app), view_(view), work_([this](const bool busy) {
        shown_.busy = busy;
        Show();
      }) {}

int64_t NodeEndPage::Now() const {
  return app_.now_ms ? app_.now_ms() : util::NowUnixMs();
}

bool NodeEndPage::Shown() const {
  return page_id_ != 0 && (!app_.page_open || app_.page_open(page_id_));
}

void NodeEndPage::Show() {
  if (view_.end) {
    view_.end(shown_);
  }
}

void NodeEndPage::Open(const std::string& key, const std::string& title) {
  auto read = commands_.offers;
  if (key.empty() || !read || !commands_.set_end || !view_.end) {
    return;
  }
  work_.Forget();
  key_ = key;
  title_ = title;
  ends_at_.reset();
  const int64_t now = Now();
  shown_ = view::NodeEndShown{
      .title = Tr("nodes.end.title").c_str(), .note = Tr("nodes.end.note").c_str(), .busy = work_.Busy()};
  for (size_t i = 0; i < kChoiceDays.size(); ++i) {
    choices_[i] = now + kChoiceDays[i] * kDayMs;
    shown_.choices.push_back(
        Tr("nodes.end.choice", {{"days", std::to_string(kChoiceDays[i])}, {"date", NodeRelayDay(choices_[i])}})
            .c_str());
  }
  Show();
  if (!Shown()) {
    page_id_ = app_.push_page ? app_.push_page(view::kNodeEndKey) : 0;
  }
  work_.Run<Roe<RelayOffersAnswer>>(
      [read, key]() { return read(key); },
      [this](Roe<RelayOffersAnswer> answer) {
        if (!answer) {
          shown_.error = RelayPaymentFailureText(answer.error()).c_str();
          Show();
          return;
        }
        if (answer->end && answer->end->ends_at > 0) {
          ends_at_ = answer->end->ends_at;
        }
        shown_.now =
            (ends_at_ ? Tr("nodes.end.now", {{"date", NodeRelayDay(*ends_at_)}}) : Tr("nodes.end.none")).c_str();
        shown_.can_withdraw = ends_at_.has_value();
        Show();
      });
}

void NodeEndPage::Choose(const size_t index) {
  if (key_.empty() || index >= choices_.size() || work_.Busy() || !app_.confirm) {
    return;
  }
  const int64_t ends_at = choices_[index];
  const std::string date = NodeRelayDay(ends_at);
  app_.confirm(Tr("nodes.end.confirm_title", {{"date", date}}),
               Tr("nodes.end.confirm_body", {{"node", title_}, {"date", date}}), Tr("nodes.end.confirm_ok"),
               [this, key = key_, ends_at, date](const bool ok) {
                 if (ok && key == key_) {
                   Set(ends_at, Tr("nodes.end.set", {{"date", date}}));
                 }
               });
}

void NodeEndPage::Withdraw() {
  if (key_.empty() || !ends_at_ || work_.Busy() || !app_.confirm) {
    return;
  }
  app_.confirm(Tr("nodes.end.withdraw_title"), Tr("nodes.end.withdraw_body", {{"node", title_}}),
               Tr("nodes.end.withdraw_ok"), [this, key = key_](const bool ok) {
                 if (ok && key == key_) {
                   Set(0, Tr("nodes.end.withdrawn"));
                 }
               });
}

void NodeEndPage::Set(const int64_t ends_at_ms, const std::string& done) {
  auto set = commands_.set_end;
  if (!set) {
    return;
  }
  shown_.error = "";
  work_.Run<Roe<RelayEndSetOutcome>>([set, key = key_, ends_at_ms]() { return set(key, ends_at_ms); },
                                     [this, done](Roe<RelayEndSetOutcome> outcome) {
                                       if (!outcome) {
                                         shown_.error = RelayPaymentFailureText(outcome.error()).c_str();
                                         Show();
                                         return;
                                       }
                                       if (*outcome != RelayEndSetOutcome::kTaken) {
                                         shown_.error = Tr("nodes.end.refused").c_str();
                                         Show();
                                         return;
                                       }
                                       if (app_.ok) {
                                         app_.ok(done);
                                       }
                                       NodeGone(key_);
                                     });
}

void NodeEndPage::NodeGone(const std::string& key) {
  if (key != key_) {
    return;
  }
  work_.Forget();
  if (Shown() && app_.close_page) {
    app_.close_page(page_id_);
  }
  page_id_ = 0;
  key_.clear();
  ends_at_.reset();
}

} // namespace pp::dude::present
