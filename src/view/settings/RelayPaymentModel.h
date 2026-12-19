#pragma once

#include <ui/base/Types.h>

#include <functional>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** What the price and payment panels under Your nodes let the user do; its owner implements it. */
struct RelayPaymentActions {
  /** The owner's price form: check the fields and show them back; back to the fields; sign and send; close. */
  std::function<void()> review_offer;
  std::function<void()> back_offer;
  std::function<void()> set_offer;
  std::function<void()> cancel_offer;
  /** A friend's What to pay: copy the payment request; ask the relay again; close. */
  std::function<void()> copy_request;
  std::function<void()> check_again;
  std::function<void()> close_pay;
};

/**
 * The price and payment panels as the settings model shows them (first-loop FL003, FL011): on a node of ours the price
 * friends pay (three typed fields, shown back before it is signed); on a friend's relay, or an invite to one, what to
 * pay (the payment request as text, with Copy) and where it stands. One panel at a time. Its owner fills it. UI thread.
 */
class RelayPaymentModel {
public:
  struct State {
    /** The owner's price form. */
    bool offer_open = false;
    ui::String offer_title;
    /** "Now: Free for friends". */
    ui::String offer_now;
    ui::String offer_price;
    ui::String offer_network;
    ui::String offer_account;
    /** Under the network field: the networks the relay takes payments on ("" when it didn't say). */
    ui::String offer_networks;
    /** What the relay keeps (RelayTermsView): messages, storage, the grace period, its end. "" is not shown. */
    ui::String offer_mailbox;
    ui::String offer_store;
    ui::String offer_grace;
    ui::String offer_end;
    /** The fields read, shown back: Sign and set, or Back. */
    bool offer_reviewing = false;
    ui::String offer_review;
    ui::String offer_error;

    /** A friend's What to pay. */
    bool pay_open = false;
    ui::String pay_title;
    ui::String pay_price;
    ui::String pay_state;
    ui::String pay_request;
    ui::String pay_before;
    /** What the relay keeps for the friend, as the price panel's lines (the relay's own where lower). */
    ui::String pay_mailbox;
    ui::String pay_store;
    ui::String pay_grace;
    ui::String pay_end;

    /** A call to the relay is under way (the buttons wait). */
    bool busy = false;
  };

  explicit RelayPaymentModel(RelayPaymentActions actions);

  /** Its fields and events in the settings model. */
  void Bind(ui::DataModelConstructor& ctor);
  State& state() { return state_; }
  /** After `state()` changed. */
  void Changed();

private:
  RelayPaymentActions actions_;
  State state_;
};

} // namespace pp::dude::view
