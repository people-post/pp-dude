#pragma once

#include "present/nodes/NodeAddPage.h"
#include "present/nodes/NodeEndPage.h"
#include "present/nodes/NodePayPage.h"
#include "present/nodes/NodePricePage.h"
#include "present/nodes/NodeSharePage.h"
#include "present/nodes/NodeWork.h"
#include "present/nodes/NodesPorts.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The node screens (pp-dude projects/node-screens): Me → Nodes and its badge, a node's page (ours or a friend's, or an
 * invite to one), and the add, price and Pay pages it opens. It reads the node relays on a worker when Nodes or a page
 * opens and when the engine says they changed; each action names its node or person by key, so a list read again under
 * an open dialog changes nothing. On a linked device the pages show and change nothing but Pay (ND005). UI thread.
 */
class NodesController {
public:
  NodesController(NodesCommands commands, NodesAppPorts app, NodesViewPorts view);
  ~NodesController();
  NodesController(const NodesController&) = delete;
  NodesController& operator=(const NodesController&) = delete;

  /**
   * The views, when they come after this (the app makes the controller before the Me models exist). The pages keep
   * referring to the ports this holds, so they see the new ones; what was read shows at once.
   */
  void BindView(NodesViewPorts view);

  /** Reads the list again (Nodes opened, a change, the app in front again). */
  void Refresh();

  // Nodes.
  /** A node's page: ours, a friend's, or an invite to one. */
  void Open(const std::string& key);
  /** Add a node… (`text`: a node's text scanned or pasted elsewhere, in its field). */
  void OpenAdd(const std::string& text = {});
  /** Pay… from anywhere (Nodes, a node page, a chat card): the one way into Pay. */
  void OpenPay(const std::string& key);
  /**
   * A chat card's button on a node (pp-cpp-comms' node invite and pay lines): Join, Not now, or Pay… for the node
   * `key` names (the action's `relay_id`). False for an action of another kind. A linked device joins nothing (ND005).
   */
  bool OnChatAction(const std::string& type, const std::string& key);

  // The open node page (it knows its node).
  void Message(const std::string& account_id);
  /** Remove access…: asks first (and whether their waiting mail goes too); ends their invites to all our nodes. */
  void RemovePerson(const std::string& account_id);
  void Invite();
  void ChangePrice();
  void Share();
  /** Stop the service on a date… (ND007). */
  void SetEnd();
  /** Remove… (asks first). */
  void Remove();
  /**
   * The answer to "Is this your own node?" on a node of ours kept before it was asked: yes, it is theirs; no, it is
   * removed (asks first).
   */
  void OwnerAnswer(bool mine);
  /** A waiting invite: Join, or Not now (asks first). */
  void Answer(bool join);
  void Pay();
  /** Leave this node… (asks first). */
  void Leave();

  NodeAddPage& add() { return add_; }
  NodePricePage& price() { return price_; }
  NodeEndPage& end() { return end_; }
  NodeSharePage& share() { return share_; }
  NodePayPage& pay() { return pay_; }

private:
  int64_t Now() const;
  /** Asks the engine to say when the relays change (again: each read). */
  void Watch();
  bool PageShown() const;
  void ShowList();
  void ShowPage();
  /** Reads what the open page needs beyond the list: what the node says of itself, and a friend's pay status. */
  void ReadPage();
  /** Runs `change` on a worker (none while one runs); then the list again and `done`, or why not. */
  void Change(std::function<Roe<void>()> change, const std::string& done);
  /** Joins, or declines, the invite to the node `key` names. */
  void AnswerNow(const std::string& key, bool join);
  void Invite(const std::string& key);
  std::string TitleOf(const std::string& key) const;

  NodesCommands commands_;
  NodesAppPorts app_;
  NodesViewPorts view_;

  NodesFacts facts_;
  bool listed_ = false;
  bool watching_ = false;
  LastPayByNode last_pay_;
  /** The open node page's node, and what it read of it. */
  std::string page_key_;
  int page_id_ = 0;
  std::optional<RelayOffersAnswer> page_offers_;
  /** Our node's status and members (ND003), as last read for the page. */
  std::optional<NodeOwnerFacts> page_owner_;

  NodeWork list_work_;
  NodeWork page_work_;
  NodeWork change_work_;
  NodeAddPage add_;
  NodePricePage price_;
  NodeEndPage end_;
  NodeSharePage share_;
  NodePayPage pay_;
  /** Cleared when this goes: an engine change after it does nothing. */
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

} // namespace pp::dude::present
