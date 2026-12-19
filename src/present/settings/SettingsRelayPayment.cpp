#include "present/settings/SettingsRelayPayment.h"

#include "common/runtime/AppRuntime.h"
#include "common/Utilities.h"
#include "i18n/LocalizationService.h"
#include "view/Clipboard.h"
#include "view/UserFeedback.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

namespace {

/** A quote buys one month: the friend pays again when it runs out (the plain screen asks for no count). */
constexpr uint64_t kQuotePeriods = 1;

/** What Check again brings back: the payment, and what the relay says of itself (none when it could not be read). */
struct PayAnswer {
  Roe<NodeRelayPayment> payment;
  std::optional<RelayOffersAnswer> offers;
};

} // namespace

SettingsRelayPayment::SettingsRelayPayment(const SettingsCommands& commands, std::function<int64_t()> now_ms)
    : commands_(commands),
      now_ms_(std::move(now_ms)),
      model_(view::RelayPaymentActions{
          .review_offer = [this]() { Review(); },
          .back_offer = [this]() { Back(); },
          .set_offer = [this]() { Set(); },
          .cancel_offer = [this]() { Close(); },
          .copy_request = [this]() { CopyRequest(); },
          .check_again = [this]() { CheckPay(); },
          .close_pay = [this]() { Close(); },
      }) {}

SettingsRelayPayment::~SettingsRelayPayment() {
  *alive_ = false;
}

int64_t SettingsRelayPayment::Now() const {
  return now_ms_ ? now_ms_() : util::NowUnixMs();
}

bool SettingsRelayPayment::IsOpenFor(const std::string& relay_id) const {
  return !relay_id_.empty() && relay_id_ == relay_id;
}

template <typename T>
void SettingsRelayPayment::Run(std::function<T()> call, std::function<void(T)> done) {
  if (busy_) {
    return;
  }
  busy_ = true;
  model_.state().busy = true;
  model_.Changed();
  std::weak_ptr<bool> alive = alive_;
  AppRuntime::PostWorkerNormal([this, alive, call = std::move(call), done = std::move(done), opened = opened_]() {
    T answer = call();
    AppRuntime::PostUI([this, alive, answer = std::move(answer), done, opened]() mutable {
      if (auto live = alive.lock(); !live || !*live) {
        return;
      }
      busy_ = false;
      model_.state().busy = false;
      if (opened == opened_) {
        done(std::move(answer));
      }
      model_.Changed();
    });
  });
}

void SettingsRelayPayment::Close() {
  ++opened_;
  relay_id_.clear();
  held_.reset();
  answer_ = {};
  terms_.reset();
  request_.clear();
  model_.state() = view::RelayPaymentModel::State{.busy = busy_};
  model_.Changed();
}

void SettingsRelayPayment::ShowOfferTerms() {
  auto& state = model_.state();
  const RelayTermsView terms = RelayTermsViewFor(answer_, std::nullopt, Now()); // the relay's own: what it enforces
  state.offer_networks = RelayOfferNetworksText(ReadableNetworksOf(answer_)).c_str();
  state.offer_mailbox = terms.mailbox.c_str();
  state.offer_store = terms.store.c_str();
  state.offer_grace = terms.grace.c_str();
  state.offer_end = terms.end.c_str();
}

void SettingsRelayPayment::OpenPrice(const std::string& relay_id, const std::string& title) {
  auto read = commands_.node_relay_offers;
  if (relay_id.empty() || busy_ || !read || !commands_.set_node_relay_offer) {
    return;
  }
  Close();
  relay_id_ = relay_id;
  auto& state = model_.state();
  state.offer_open = true;
  state.offer_title = title.c_str();
  model_.Changed();
  Run<Roe<RelayOffersAnswer>>([read, relay_id]() { return read(relay_id); },
                              [this](Roe<RelayOffersAnswer> answer) {
                                auto& state = model_.state();
                                if (!answer) {
                                  state.offer_error = RelayPaymentFailureText(answer.error()).c_str();
                                  return;
                                }
                                answer_ = std::move(*answer);
                                held_ = FriendsOffer(answer_.offers);
                                ShowOfferTerms();
                                const RelayOfferDraft draft = RelayOfferDraftOf(held_, ReadableNetworksOf(answer_));
                                state.offer_now =
                                    Tr("settings.relay_offer.now", {{"price", RelayOfferPriceText(held_)}}).c_str();
                                state.offer_price = draft.price.c_str();
                                state.offer_network = draft.network.c_str();
                                state.offer_account = draft.account.c_str();
                              });
}

void SettingsRelayPayment::Review() {
  auto& state = model_.state();
  if (!state.offer_open || busy_) {
    return;
  }
  auto terms = ReadRelayOfferDraft(RelayOfferDraft{.price = state.offer_price.c_str(),
                                                   .network = state.offer_network.c_str(),
                                                   .account = state.offer_account.c_str()},
                                   ReadableNetworksOf(answer_));
  if (!terms) {
    state.offer_error = terms.error().message.c_str();
    model_.Changed();
    return;
  }
  terms_ = *terms;
  state.offer_error = "";
  state.offer_review = RelayOfferReviewText(*terms).c_str();
  state.offer_reviewing = true;
  model_.Changed();
}

void SettingsRelayPayment::Back() {
  if (!model_.state().offer_reviewing || busy_) {
    return;
  }
  terms_.reset();
  model_.state().offer_reviewing = false;
  model_.Changed();
}

void SettingsRelayPayment::Set() {
  auto set = commands_.set_node_relay_offer;
  if (!model_.state().offer_reviewing || !terms_ || busy_ || !set) {
    return;
  }
  // Each Set signs anew as of now (the hub's issued_at): a newer offer the relay takes (pp-specs #89).
  const std::optional<RelayMailboxLimits> relay =
      answer_.limits ? std::optional<RelayMailboxLimits>(answer_.limits->mailbox) : std::nullopt;
  const RelayOffer offer = RelayOfferFor(*terms_, held_, relay);
  Run<Roe<RelayOfferSetResult>>(
      [set, relay_id = relay_id_, offer, pay_to = terms_->pay_to]() { return set(relay_id, offer, pay_to); },
      [this](Roe<RelayOfferSetResult> result) {
        auto& state = model_.state();
        state.offer_reviewing = false;
        if (!result) {
          state.offer_error = RelayPaymentFailureText(result.error()).c_str();
          return;
        }
        if (result->limits) {
          // Promised more than the relay keeps now: the next Sign keeps to its limits (NODE_RELAY_RECORDS.md).
          answer_.limits = result->limits;
          ShowOfferTerms();
        }
        if (const std::string refused = RelayOfferRefusalText(*result); !refused.empty()) {
          state.offer_error = refused.c_str();
          return;
        }
        UserFeedback::Ok(Tr("settings.relay_offer.set"));
        Close();
      });
}

void SettingsRelayPayment::OpenPay(const std::string& relay_id, const std::string& title) {
  if (relay_id.empty() || busy_ || !commands_.node_relay_pay) {
    return;
  }
  Close();
  relay_id_ = relay_id;
  auto& state = model_.state();
  state.pay_open = true;
  state.pay_title = title.c_str();
  model_.Changed();
  CheckPay();
}

void SettingsRelayPayment::CheckPay() {
  auto pay = commands_.node_relay_pay;
  if (!model_.state().pay_open || busy_ || !pay) {
    return;
  }
  Run<PayAnswer>(
      [pay, offers = commands_.node_relay_offers, relay_id = relay_id_, now = Now()]() -> PayAnswer {
        // The status first: a pending quote keeps its reference, so a payment already sent to it is not lost.
        auto status = pay(relay_id, 0);
        PayAnswer answer{.payment = (!status || RelayPayStatusSuffices(*status, now)) ? std::move(status)
                                                                                      : pay(relay_id, kQuotePeriods)};
        if (offers) {
          if (auto read = offers(relay_id)) {
            answer.offers = std::move(*read);
          }
        }
        return answer;
      },
      [this](PayAnswer answer) {
        auto& state = model_.state();
        // What the relay keeps for us: the owner's offer as the payment checked it, else as the offers say.
        RelayTermsView terms;
        if (answer.offers) {
          const std::optional<RelayOffer> offer =
              answer.payment && answer.payment->offer ? answer.payment->offer : FriendsOffer(answer.offers->offers);
          terms = RelayTermsViewFor(*answer.offers, offer, Now());
        }
        state.pay_mailbox = terms.mailbox.c_str();
        state.pay_store = terms.store.c_str();
        state.pay_grace = terms.grace.c_str();
        state.pay_end = terms.end.c_str();
        const Roe<NodeRelayPayment>& payment = answer.payment;
        if (!payment) {
          request_.clear();
          state.pay_price = "";
          state.pay_state = RelayPaymentFailureText(payment.error()).c_str();
          state.pay_request = "";
          state.pay_before = "";
          return;
        }
        const RelayPayView view = RelayPayViewFor(*payment, Now());
        request_ = view.request_text;
        state.pay_price = view.price.c_str();
        state.pay_state = view.state.c_str();
        state.pay_request = view.request_text.c_str();
        state.pay_before = view.pay_before.c_str();
      });
}

void SettingsRelayPayment::CopyRequest() {
  if (request_.empty()) {
    return;
  }
  if (CopyToClipboard(request_)) {
    UserFeedback::Ok(Tr("settings.relay_pay.copied"));
  }
}

} // namespace pp::dude::present
