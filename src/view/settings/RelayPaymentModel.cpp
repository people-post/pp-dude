#include "view/settings/RelayPaymentModel.h"

#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

RelayPaymentModel::RelayPaymentModel(RelayPaymentActions actions) : actions_(std::move(actions)) {}

void RelayPaymentModel::Bind(ui::DataModelConstructor& ctor) {
  ctor.Bind("relay_offer_open", &state_.offer_open);
  ctor.Bind("relay_offer_title", &state_.offer_title);
  ctor.Bind("relay_offer_now", &state_.offer_now);
  ctor.Bind("relay_offer_price", &state_.offer_price);
  ctor.Bind("relay_offer_network", &state_.offer_network);
  ctor.Bind("relay_offer_account", &state_.offer_account);
  ctor.Bind("relay_offer_networks", &state_.offer_networks);
  ctor.Bind("relay_offer_mailbox", &state_.offer_mailbox);
  ctor.Bind("relay_offer_store", &state_.offer_store);
  ctor.Bind("relay_offer_grace", &state_.offer_grace);
  ctor.Bind("relay_offer_end", &state_.offer_end);
  ctor.Bind("relay_offer_reviewing", &state_.offer_reviewing);
  ctor.Bind("relay_offer_review", &state_.offer_review);
  ctor.Bind("relay_offer_error", &state_.offer_error);
  ctor.Bind("relay_pay_open", &state_.pay_open);
  ctor.Bind("relay_pay_title", &state_.pay_title);
  ctor.Bind("relay_pay_price", &state_.pay_price);
  ctor.Bind("relay_pay_state", &state_.pay_state);
  ctor.Bind("relay_pay_request", &state_.pay_request);
  ctor.Bind("relay_pay_before", &state_.pay_before);
  ctor.Bind("relay_pay_mailbox", &state_.pay_mailbox);
  ctor.Bind("relay_pay_store", &state_.pay_store);
  ctor.Bind("relay_pay_grace", &state_.pay_grace);
  ctor.Bind("relay_pay_end", &state_.pay_end);
  ctor.Bind("relay_payment_busy", &state_.busy);
  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  ctor.BindEventCallback("review_relay_offer", call(actions_.review_offer));
  ctor.BindEventCallback("back_relay_offer", call(actions_.back_offer));
  ctor.BindEventCallback("set_relay_offer", call(actions_.set_offer));
  ctor.BindEventCallback("cancel_relay_offer", call(actions_.cancel_offer));
  ctor.BindEventCallback("copy_relay_pay_request", call(actions_.copy_request));
  ctor.BindEventCallback("check_relay_pay", call(actions_.check_again));
  ctor.BindEventCallback("close_relay_pay", call(actions_.close_pay));
}

void RelayPaymentModel::Changed() {
  DataModelHost& host = DataModelHost::Instance();
  for (const char* field :
       {"relay_offer_open",    "relay_offer_title",   "relay_offer_now",       "relay_offer_price",
        "relay_offer_network", "relay_offer_account", "relay_offer_reviewing", "relay_offer_review",
        "relay_offer_error",   "relay_pay_open",      "relay_pay_title",       "relay_pay_price",
        "relay_pay_state",     "relay_pay_request",   "relay_pay_before",      "relay_offer_networks",
        "relay_offer_mailbox", "relay_offer_store",   "relay_offer_grace",     "relay_offer_end",
        "relay_pay_mailbox",   "relay_pay_store",     "relay_pay_grace",       "relay_pay_end",
        "relay_payment_busy"}) {
    host.Dirty("settings", field);
  }
}

} // namespace pp::dude::view
