#pragma once

#include "present/nodes/NodeWork.h"
#include "present/nodes/NodesPorts.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Stop the service on a date… (node-screens ND007), a pushed page on a node of ours, on the main device: the date set
 * now (the node's end notice, from what it says of itself), a few dates to pick from, asked once more, then signed and
 * given to the node (pp-cpp-core RelayPaymentClient::SetEnd); or the date set withdrawn. The people who use it read the
 * date from the node. A refusal in words. UI thread.
 */
class NodeEndPage {
public:
  /** The dates offered: this many days from now. */
  static constexpr std::array<int64_t, 3> kChoiceDays = {30, 60, 90};

  NodeEndPage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view);

  /** The page for our node `key`, which the pages call `title`. */
  void Open(const std::string& key, const std::string& title);
  /** The `index`-th date (kChoiceDays), asked once more. */
  void Choose(size_t index);
  /** Withdraws the date set (asked first). */
  void Withdraw();
  void NodeGone(const std::string& key);

private:
  bool Shown() const;
  int64_t Now() const;
  void Show();
  /** Gives the node `ends_at_ms` (0: none); `done` said when it took it, and the page closes. */
  void Set(int64_t ends_at_ms, const std::string& done);

  const NodesCommands& commands_;
  const NodesAppPorts& app_;
  const NodesViewPorts& view_;
  std::string key_;
  std::string title_;
  int page_id_ = 0;
  view::NodeEndShown shown_;
  /** The dates the page offers (Unix ms), as of its opening. */
  std::array<int64_t, kChoiceDays.size()> choices_{};
  /** The date the node says it stops on; none: no end set. */
  std::optional<int64_t> ends_at_;
  NodeWork work_;
};

} // namespace pp::dude::present
