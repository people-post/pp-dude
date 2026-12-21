#include "present/nodes/NodePricePage.h"

#include "common/Utilities.h"
#include "i18n/LocalizationService.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

NodePricePage::NodePricePage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view)
    : commands_(commands), app_(app), view_(view), work_([this](const bool busy) {
        shown_.busy = busy;
        Show();
      }) {}

int64_t NodePricePage::Now() const {
  return app_.now_ms ? app_.now_ms() : util::NowUnixMs();
}

bool NodePricePage::Shown() const {
  return page_id_ != 0 && (!app_.page_open || app_.page_open(page_id_));
}

void NodePricePage::Show() {
  if (view_.price) {
    view_.price(shown_);
  }
}

void NodePricePage::ShowTerms() {
  // What the node enforces: its own limits, beside the price friends pay.
  shown_.terms = NodeTermsFor(answer_, std::nullopt, Now());
  shown_.terms.price = RelayOfferPriceText(held_).c_str();
  shown_.networks = RelayOfferNetworksText(ReadableNetworksOf(answer_)).c_str();
}

void NodePricePage::Open(const std::string& key, const std::string& title) {
  auto read = commands_.offers;
  if (key.empty() || !read || !commands_.set_offer) {
    return;
  }
  work_.Forget();
  key_ = key;
  held_.reset();
  answer_ = {};
  terms_.reset();
  shown_ = view::NodePriceShown{.title = title.c_str(), .busy = work_.Busy()};
  Show();
  if (!Shown()) {
    page_id_ = app_.push_page ? app_.push_page(view::kNodePriceKey) : 0;
  }
  work_.Run<Roe<RelayOffersAnswer>>([read, key]() { return read(key); },
                                    [this](Roe<RelayOffersAnswer> answer) {
                                      if (!answer) {
                                        shown_.error = RelayPaymentFailureText(answer.error()).c_str();
                                        Show();
                                        return;
                                      }
                                      answer_ = std::move(*answer);
                                      held_ = FriendsOffer(answer_.offers);
                                      ShowTerms();
                                      const RelayOfferDraft draft =
                                          RelayOfferDraftOf(held_, ReadableNetworksOf(answer_));
                                      shown_.now =
                                          Tr("settings.relay_offer.now", {{"price", RelayOfferPriceText(held_)}})
                                              .c_str();
                                      shown_.price = draft.price.c_str();
                                      shown_.network = draft.network.c_str();
                                      shown_.account = draft.account.c_str();
                                      Show();
                                    });
}

void NodePricePage::Review(const RelayOfferDraft& draft) {
  if (key_.empty() || work_.Busy()) {
    return;
  }
  shown_.price = draft.price.c_str();
  shown_.network = draft.network.c_str();
  shown_.account = draft.account.c_str();
  auto terms = ReadRelayOfferDraft(draft, ReadableNetworksOf(answer_));
  if (!terms) {
    shown_.error = terms.error().message.c_str();
    Show();
    return;
  }
  terms_ = *terms;
  shown_.error = "";
  shown_.review = RelayOfferReviewText(*terms).c_str();
  shown_.reviewing = true;
  Show();
}

void NodePricePage::Back() {
  if (!shown_.reviewing || work_.Busy()) {
    return;
  }
  terms_.reset();
  shown_.reviewing = false;
  Show();
}

void NodePricePage::Sign() {
  auto set = commands_.set_offer;
  if (!shown_.reviewing || !terms_ || !set) {
    return;
  }
  // Each Sign signs anew as of now (the hub's issued_at): a newer offer the node takes.
  const std::optional<RelayMailboxLimits> limits =
      answer_.limits ? std::optional<RelayMailboxLimits>(answer_.limits->mailbox) : std::nullopt;
  const RelayOffer offer = RelayOfferFor(*terms_, held_, limits);
  work_.Run<Roe<RelayOfferSetResult>>(
      [set, key = key_, offer, pay_to = terms_->pay_to]() { return set(key, offer, pay_to); },
      [this](Roe<RelayOfferSetResult> result) {
        shown_.reviewing = false;
        if (!result) {
          shown_.error = RelayPaymentFailureText(result.error()).c_str();
          Show();
          return;
        }
        if (result->limits) {
          // Promised more than the node keeps now: the next Sign keeps to its limits.
          answer_.limits = result->limits;
          ShowTerms();
        }
        if (const std::string refused = RelayOfferRefusalText(*result); !refused.empty()) {
          shown_.error = refused.c_str();
          Show();
          return;
        }
        if (app_.ok) {
          app_.ok(Tr("settings.relay_offer.set"));
        }
        NodeGone(key_);
      });
}

void NodePricePage::NodeGone(const std::string& key) {
  if (key != key_) {
    return;
  }
  work_.Forget();
  if (Shown() && app_.close_page) {
    app_.close_page(page_id_);
  }
  page_id_ = 0;
  key_.clear();
  terms_.reset();
}

} // namespace pp::dude::present
