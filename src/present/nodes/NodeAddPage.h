#pragma once

#include "present/nodes/NodeWork.h"
#include "present/nodes/NodesPorts.h"

#include <functional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * Add a node… (node-screens ND002), a pushed page on the main device: a claim code, our node's link or a friend's link,
 * pasted or scanned, picked by its kind (RelayAddKindOf). A claim code is claimed and the node added as ours
 * (NodeClaimFlow); a link is checked and added. Every refusal in words. Done on a node of ours, the page offers its
 * price and the first invite. UI thread.
 */
class NodeAddPage {
public:
  /**
   * `added`: the node `key` is in the list now (the list is read again; `ours` says whose); `next_price` /
   * `next_invite`: the Done page's two buttons on a node of ours.
   */
  struct Hooks {
    std::function<void(const std::string& key)> added;
    std::function<void(const std::string& key)> price;
    std::function<void(const std::string& key)> invite;
  };

  NodeAddPage(const NodesCommands& commands, const NodesAppPorts& app, const NodesViewPorts& view, Hooks hooks);

  /** The page, with `text` in its field (a node's text scanned or pasted elsewhere); empty: an empty field. */
  void Open(const std::string& text = {});
  /** Adds what the field holds (`text`: as typed). */
  void Submit(const std::string& text);
  /** The person's answer to "Is this your own node?": yes adds it as theirs; no adds nothing. */
  void Mine(bool yes);
  /** Scan: a QR code's text goes into the field and is added as a pasted one. */
  void Scan();
  /** Done on a node of ours: its price, or the first invite. */
  void Price();
  void Invite();
  /** The list was read again: Done's row shows the node as listed (`row`), and whether it is ours. */
  void Listed(const std::string& key, const view::NodeRow& row, bool ours);

private:
  /** What an add answers: the key of the node added, or why not. */
  using Added = Roe<std::string>;

  bool Shown() const;
  void Show();
  /** Runs an add (`claim`: a claim code's) of `text` on the worker, and shows how it went. */
  void Run(std::function<Added()> call, bool claim, const std::string& text);

  const NodesCommands& commands_;
  const NodesAppPorts& app_;
  const NodesViewPorts& view_;
  Hooks hooks_;
  int page_id_ = 0;
  view::NodeAddShown shown_;
  /** The node added (Done). */
  std::string added_key_;
  /** AskOwner: what the person is asked about, and whether it is a claim code. */
  std::string asked_text_;
  bool asked_claim_ = false;
  NodeWork work_;
};

} // namespace pp::dude::present
