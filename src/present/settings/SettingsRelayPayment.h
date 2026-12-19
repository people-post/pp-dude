#pragma once

#include "present/settings/RelayPayment.h"
#include "present/settings/SettingsCommands.h"
#include "view/settings/RelayPaymentModel.h"
#include "common/Error.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The price and payment panels under Your nodes (first-loop FL003, FL011, FL012; pp-specs PAYMENT.md), plain until
 * they are rearranged (#1047). One panel at a time:
 *
 * - **Price for friends…** on a node of ours, on the main device: its friends offer read with what the relay says of
 *   itself (the networks it takes payments on, its limits, its end), the price a month, the ledger network id (one of
 *   the relay's, filled in when it has one) and the ledger account number typed (never kept anywhere but in the signed
 *   offer), shown back, then signed and sent within the relay's limits. The relay's refusal in words; one for limits
 *   above its own brings its limits, which the next Sign keeps to.
 * - **What to pay…** on a friend's relay, or an invite to one: the status of our newest quote, or a new quote for a
 *   month when the status does not answer (none, ended, made under an earlier offer); where it stands, and the payment
 *   request as text with Copy (no QR: FL003) while something is left to pay; what the relay keeps for us, and its end.
 *   Check again asks the relay again.
 *
 * Each call to the relay runs on a worker, one at a time. UI thread.
 */
class SettingsRelayPayment {
public:
  /** `now_ms`: Unix ms (empty: the wall clock). */
  explicit SettingsRelayPayment(const SettingsCommands& commands, std::function<int64_t()> now_ms = {});
  ~SettingsRelayPayment();

  /** Its fields and events in the settings model. */
  view::RelayPaymentModel& model() { return model_; }

  /** Price for friends… on our relay `relay_id` (`title`: how the page names it). */
  void OpenPrice(const std::string& relay_id, const std::string& title);
  /** What to pay… on a friend's relay `relay_id`, joined or invited to. */
  void OpenPay(const std::string& relay_id, const std::string& title);
  /** Either panel closed (the list read again may have lost its relay). */
  void Close();
  /** The panel open now is for `relay_id`. */
  bool IsOpenFor(const std::string& relay_id) const;

private:
  void Review();
  void Back();
  void Set();
  void CopyRequest();
  void CheckPay();
  /** The price panel's lines from `answer_`. */
  void ShowOfferTerms();
  /** Runs `call` on a worker (none while one runs); `done` on the UI thread unless this went or the panel changed. */
  template <typename T>
  void Run(std::function<T()> call, std::function<void(T)> done);
  int64_t Now() const;

  const SettingsCommands& commands_;
  std::function<int64_t()> now_ms_;
  view::RelayPaymentModel model_;

  /** The relay the open panel is for; empty: none open. */
  std::string relay_id_;
  /** Each panel opened counts up: an answer for an earlier one does nothing. */
  uint64_t opened_ = 0;
  /** The friends offer the price form started from (its limits are kept, within the relay's). */
  std::optional<RelayOffer> held_;
  /** What the relay said of itself when the panel opened (its limits replaced by a refusal's). */
  RelayOffersAnswer answer_;
  /** The fields as read by Review: what Set signs. */
  std::optional<RelayOfferTerms> terms_;
  /** The payment request shown (what Copy copies). */
  std::string request_;
  bool busy_ = false;
  /** Cleared when this goes: an answer after it does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pp::dude::present
