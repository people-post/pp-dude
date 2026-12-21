#pragma once

#include "present/nodes/NodeWork.h"
#include "present/nodes/NodesPorts.h"

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The Pay page (node-screens ND005): one pushed page every Pay… opens, for one friend's node. It reads our newest
 * quote's status, and asks for a new quote for a month when the status does not answer (none, ended, made under an
 * earlier offer); it shows what is left to pay, to whom, before when, and the request with Copy, and Open wallet where
 * a wallet takes payment links (ND006). Nothing comes back from a wallet: the status is read again when the person
 * returns. The wallet in the app (first-loop FL003) replaces this page alone. UI thread.
 */
class NodePayPage {
public:
  /** `on_status`: each status read, for the node's row and Me's badge. */
  NodePayPage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view,
              std::function<void(const std::string& key, const NodeRelayPayment& payment)> on_status);

  /** The one way in: the page for node `key`, which the pages call `title`. */
  void Open(const std::string& key, const std::string& title);
  void CheckAgain();
  void Copy();
  void OpenWallet();
  /** The app is in front again (back from a wallet): the open page reads the status again. */
  void Returned();
  /** The node went from the list: its page closes. */
  void NodeGone(const std::string& key);

private:
  bool Shown() const;
  int64_t Now() const;

  const NodesCommands& commands_;
  const NodesAppPorts& app_;
  const NodesViewPorts& view_;
  std::function<void(const std::string&, const NodeRelayPayment&)> on_status_;
  std::string key_;
  std::string title_;
  /** The request shown (what Copy copies and Open wallet hands on); empty: nothing to pay. */
  std::string request_;
  int page_id_ = 0;
  NodeWork work_;
};

} // namespace pp::dude::present
