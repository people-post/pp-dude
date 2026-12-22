#pragma once

#include "present/nodes/NodeWork.h"
#include "present/nodes/NodesPorts.h"

#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Price for friends (first-loop FL003, FL011; pp-specs PAYMENT.md), a pushed page on a node of ours, on the main
 * device: the friends offer read with what the node says of itself (the networks it takes payments on, its limits, its
 * end), the price a month, the ledger network id (one of the node's, filled in when it has one) and the ledger account
 * number typed (kept nowhere but in the signed offer), shown back, then signed and sent within the node's limits. A
 * refusal in words; one for limits above the node's own brings them, and the next Sign keeps to them. UI thread.
 */
class NodePricePage {
public:
  NodePricePage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view);

  /** The page for our node `key`, which the pages call `title`. */
  void Open(const std::string& key, const std::string& title);
  /** The fields as typed: read and shown back, or why not. */
  void Review(const RelayOfferDraft& draft);
  void Back();
  /** Signs and sends what Review showed; closes the page when the node took it. */
  void Sign();
  void NodeGone(const std::string& key);

private:
  bool Shown() const;
  int64_t Now() const;
  void Show();
  /** The page's lines from what the node said of itself. */
  void ShowTerms();

  const NodesCommands& commands_;
  const NodesAppPorts& app_;
  const NodesViewPorts& view_;
  std::string key_;
  int page_id_ = 0;
  view::NodePriceShown shown_;
  /** The friends offer the form started from (its limits are kept, within the node's). */
  std::optional<RelayOffer> held_;
  /** What the node said of itself when the page opened (its limits replaced by a refusal's). */
  RelayOffersAnswer answer_;
  /** The fields as Review read them: what Sign signs. */
  std::optional<RelayOfferTerms> terms_;
  NodeWork work_;
};

} // namespace pp::dude::present
