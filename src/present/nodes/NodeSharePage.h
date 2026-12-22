#pragma once

#include "present/nodes/NodeWork.h"
#include "present/nodes/NodesPorts.h"

#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Share node link (node-screens DESIGN § 2), a pushed page on a node of ours: its `pp-relay-v1:` link as text and as
 * a QR code to scan, with Copy. The link is read from the node's list (it names the node's address hints), on a
 * worker. UI thread.
 */
class NodeSharePage {
public:
  NodeSharePage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view);
  NodeSharePage(const NodeSharePage&) = delete;
  NodeSharePage& operator=(const NodeSharePage&) = delete;

  /** The page for our node `key`. */
  void Open(const std::string& key);
  /** The link onto the clipboard, and said so. */
  void Copy();
  void NodeGone(const std::string& key);

private:
  bool Shown() const;
  void Show();

  const NodesCommands& commands_;
  const NodesAppPorts& app_;
  const NodesViewPorts& view_;
  std::string key_;
  int page_id_ = 0;
  view::NodeShareShown shown_;
  std::string link_;
  NodeWork work_;
};

} // namespace pp::dude::present
