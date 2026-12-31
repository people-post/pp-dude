#pragma once

#include "view/QrDisplay.h"
#include "view/nodes/NodeViews.h"

#include <functional>
#include <string>

namespace ui {
class Context;
class DataModelConstructor;
} // namespace ui

namespace pp::dude::view {

/*
 * The node screens' models (pp-dude projects/node-screens DESIGN § 5): one per page, each showing one of NodeViews.h's
 * structs as it comes and giving back what the person did, by key. They bind into the settings model, where the Nodes
 * section lives and the node pages are pushed. Their owner fills them; UI thread.
 */

/** What the Nodes section lets the person do. */
struct NodesActions {
  /** A row tapped: its node page (a relay key). */
  std::function<void(const std::string& key)> open;
  /** Add a node… */
  std::function<void()> add;
};

/** Me → Nodes: `nodes` (NodesShown); events `open_node(key)`, `add_node()`. */
class NodesModel {
public:
  explicit NodesModel(NodesActions actions);

  void Bind(ui::DataModelConstructor& ctor);
  void Show(NodesShown shown);
  const NodesShown& shown() const { return shown_; }

private:
  NodesActions actions_;
  NodesShown shown_;
};

/** What a node page lets the person do; the page knows its node, so most actions take nothing. */
struct NodePageActions {
  /** A person on the page: open the chat with them, or end their invites to our nodes. */
  std::function<void(const std::string& account)> message;
  std::function<void(const std::string& account)> remove_person;
  // Ours.
  std::function<void()> invite;
  std::function<void()> change_price;
  std::function<void()> share;
  std::function<void()> set_end;
  std::function<void()> remove;
  /** `ask_owner`: the node is the person's own (true), or it is not (false: removed, after a confirm). */
  std::function<void(bool mine)> owner_answer;
  // A friend's.
  /** The waiting invite: Join (true) or Not now (false). */
  std::function<void(bool join)> answer;
  std::function<void()> pay;
  std::function<void()> leave;
};

/**
 * A node page (`node_page`): `node_page` (NodePageShown), `node_page_busy`; events `node_message(account)`,
 * `node_remove_person(account)`, `node_invite()`, `node_change_price()`, `node_share()`, `node_set_end()`,
 * `node_remove()`, `node_owner_yes()`, `node_owner_no()`, `node_join()`, `node_not_now()`, `node_pay()`,
 * `node_leave()`. Nothing runs while busy. What a linked device may do is in the `can_*` flags (Pay and Message stay;
 * ND005); `read_only` only adds its note.
 */
class NodePageModel {
public:
  explicit NodePageModel(NodePageActions actions);

  void Bind(ui::DataModelConstructor& ctor);
  void Show(NodePageShown shown);
  /** A change is under way: the buttons wait. */
  void SetBusy(bool busy);
  const NodePageShown& shown() const { return shown_; }

private:
  /** Runs `action` unless the page waits. */
  template <typename F>
  void Run(F&& action);

  NodePageActions actions_;
  NodePageShown shown_;
  bool busy_ = false;
};

/** What Add a node… lets the person do. */
struct NodeAddActions {
  /** Add with what the field holds (a node link or a claim code). */
  std::function<void(const std::string& draft)> submit;
  std::function<void()> scan;
  /** AskOwner: "Yes, it's mine" (true) or "No, don't add it" (false). */
  std::function<void(bool mine)> mine;
  /** Done on a node of ours: on to its price, or to the first invite. */
  std::function<void()> price;
  std::function<void()> invite;
};

/**
 * Add a node… (`node_add`): `node_add` (NodeAddShown; `node_add.draft` is the field's text, two way); events
 * `node_add_submit()`, `node_add_scan()`, `node_add_mine()`, `node_add_not_mine()`, `node_add_price()`,
 * `node_add_invite()`.
 */
class NodeAddModel {
public:
  explicit NodeAddModel(NodeAddActions actions);

  void Bind(ui::DataModelConstructor& ctor);
  void Show(NodeAddShown shown);
  const NodeAddShown& shown() const { return shown_; }

private:
  NodeAddActions actions_;
  NodeAddShown shown_;
};

/** The three price fields as the person left them. */
struct NodePriceDraft {
  std::string price;
  std::string network;
  std::string account;
};

/** What the price page lets the person do. */
struct NodePriceActions {
  /** Show the fields back before they are signed. */
  std::function<void(const NodePriceDraft& draft)> review;
  /** Sign what was reviewed and send it to the node. */
  std::function<void()> sign;
  /** Back to the fields from the review. */
  std::function<void()> edit;
};

/**
 * The owner's price page (`node_price`): `node_price` (NodePriceShown; price, network and account two way); events
 * `node_price_review()`, `node_price_sign()`, `node_price_edit()`. Nothing runs while busy.
 */
class NodePriceModel {
public:
  explicit NodePriceModel(NodePriceActions actions);

  void Bind(ui::DataModelConstructor& ctor);
  void Show(NodePriceShown shown);
  const NodePriceShown& shown() const { return shown_; }

private:
  NodePriceActions actions_;
  NodePriceShown shown_;
};

/** What the end date page lets the owner do; both ask once more before the node is told. */
struct NodeEndActions {
  /** The `index`-th date offered. */
  std::function<void(int index)> choose;
  /** Withdraws the date set ("Keep it running"). */
  std::function<void()> withdraw;
};

/**
 * Stop the service on a date… (`node_end`, ND007): `node_end` (NodeEndShown); events `node_end_choose(i)`,
 * `node_end_withdraw()`. Nothing runs while busy.
 */
class NodeEndModel {
public:
  explicit NodeEndModel(NodeEndActions actions);

  void Bind(ui::DataModelConstructor& ctor);
  void Show(NodeEndShown shown);
  const NodeEndShown& shown() const { return shown_; }

private:
  NodeEndActions actions_;
  NodeEndShown shown_;
};

/** What the Share page lets the owner do. */
struct NodeShareActions {
  /** Puts the link on the clipboard. */
  std::function<void()> copy;
};

/**
 * Share node link (`node_share`): `node_share` (NodeShareShown); event `node_share_copy()`, only with a link. The code's
 * size comes from the window it binds in (QrSide).
 */
class NodeShareModel {
public:
  explicit NodeShareModel(NodeShareActions actions);

  void Bind(ui::DataModelConstructor& ctor, ui::Context* context);
  void Show(NodeShareShown shown);
  const NodeShareShown& shown() const { return shown_; }
  /** The code's size on the window it binds in (`compact`: the phone layout); QrDisplayFor's default before it binds. */
  QrDisplay QrSide(bool compact) const;

private:
  NodeShareActions actions_;
  ui::Context* context_ = nullptr;
  NodeShareShown shown_;
};

/** What the Pay page lets the person do. */
struct PayPageActions {
  /** Copy the request text, to paste into a wallet. */
  std::function<void()> copy;
  /** Hand the payment link to the wallet (ND006), which only prefills. */
  std::function<void()> open_wallet;
};

/** Pay (`node_pay`): `node_pay` (PayRequestView); events `node_pay_copy()`, `node_pay_open_wallet()`. */
class PayPageModel {
public:
  explicit PayPageModel(PayPageActions actions);

  void Bind(ui::DataModelConstructor& ctor);
  void Show(PayRequestView shown);
  const PayRequestView& shown() const { return shown_; }

private:
  PayPageActions actions_;
  PayRequestView shown_;
};

/** The node screens' models together: Bind registers their shared types once, then each model's fields. */
struct NodeModels {
  NodesModel nodes;
  NodePageModel page;
  NodeAddModel add;
  NodePriceModel price;
  PayPageModel pay;
  NodeEndModel end;
  NodeShareModel share;

  /** Binds them in the model `ctor` builds, on `context`'s window. */
  void Bind(ui::DataModelConstructor& ctor, ui::Context* context);
};

} // namespace pp::dude::view
