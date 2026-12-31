#pragma once

#include "present/nodes/NodeFill.h"
#include "view/QrDisplay.h"
#include "view/nodes/NodeViews.h"
#include "common/Error.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * What the node screens ask of the engine (the messaging facade's node relay calls, wired by the app). Each blocks (the
 * list file, Amp): the controllers call them on a worker. Relay keys are RelayId::ToString(). A null call: not in this
 * build (its button is hidden).
 */
struct NodesCommands {
  /** The node relays, the invites waiting for the person and this device's part (an error: messaging is not up). */
  std::function<Roe<NodesFacts>()> facts;
  /**
   * Adds the node a `pp-relay-v1:` link in `text` names (ours, or one we hold its owner's invite to). `mine`: the person
   * said it is theirs; without it a node whose certificate names this account is refused with
   * `relay_owner_word_needed` and nothing is written (ask, then add again with it).
   */
  std::function<Roe<void>(const std::string& text, bool mine)> add_link;
  /**
   * The very node a link in `text` names (its relay id and PeerId) is listed as ours: whether the person said it is
   * theirs. None: not listed as ours (or no link). Reads the list file.
   */
  std::function<std::optional<bool>(const std::string& text)> own_listed;
  /** The person said our node `key`, kept before this was asked, is theirs. */
  std::function<Roe<void>(const std::string& key)> confirm_owner;
  /**
   * Claims the new node whose claim code is in `text` and adds it as ours (NodeClaimFlow); the link it added. Called
   * only after the person said the node is theirs: the claim itself makes it ours on the node.
   */
  std::function<Roe<std::string>(const std::string& text)> claim;
  std::function<Roe<void>(const std::string& key)> remove;
  /** Ends every invite of ours to `account_id`, on all our nodes (`delete_mail`: their waiting mail goes too). */
  std::function<Roe<void>(const std::string& account_id, bool delete_mail)> revoke;
  std::function<Roe<void>(const std::string& account_id, const std::string& key)> invite;
  std::function<Roe<void>(const std::string& key)> accept;
  std::function<Roe<void>(const std::string& key)> decline;
  /** What the node says of itself: its offers, networks, limits, end. */
  std::function<Roe<RelayOffersAnswer>(const std::string& key)> offers;
  std::function<Roe<RelayOfferSetResult>(const std::string& key, const RelayOffer& terms,
                                         const std::optional<RelayPayTo>& pay_to)>
      set_offer;
  /** `periods` 0: the status of our newest quote; else a quote for that many months. */
  std::function<Roe<NodeRelayPayment>(const std::string& key, uint64_t periods)> pay;
  /** Our node's `pp-relay-v1:` link as text (Share node link). */
  std::function<Roe<std::string>(const std::string& key)> link_text;
  /** Our node stops serving at `ends_at_ms` (Unix ms; 0 withdraws the date): its end notice, signed and given to it. */
  std::function<Roe<RelayEndSetOutcome>(const std::string& key, int64_t ends_at_ms)> set_end;
  /**
   * What our node says to its owner (ND003): its status and who it holds, with their names. Blocks (a worker); a node
   * that cannot be asked gives the error in `NodeOwnerFacts::error`.
   */
  std::function<NodeOwnerFacts(const std::string& key)> owner_read;
  /**
   * Calls `changed` (any thread) when the list, an invite or a registration changes, in place of the one given before;
   * null: no more calls.
   */
  std::function<void(std::function<void()> changed)> watch;
};

/** What the node screens ask of the app around them. UI thread. */
struct NodesAppPorts {
  /** Pushes the page the view names `key` (view::kNode…Key) over what shows; its id. */
  std::function<int(const char* key)> push_page;
  /** Page `page_id` is still on a stack (not popped by Back, a swipe or code). */
  std::function<bool(int page_id)> page_open;
  std::function<void(int page_id)> close_page;
  /** Opens the 1:1 chat with `account_id`. */
  std::function<void(const std::string& account_id)> message;
  /**
   * The people picker in choose mode: `max` at a time, the ticked contacts back as Account IDs (nothing when
   * cancelled); false when there is no one to pick.
   */
  std::function<bool(const std::string& title, const std::string& button, const std::string& limit, size_t max,
                     std::function<void(std::vector<std::string> account_ids)> done)>
      choose_people;
  /** Scans a QR code; its text back on the UI thread (nothing when cancelled). Null: no camera here. */
  std::function<void(std::function<void(std::string text)> done)> scan;
  /** The phone layout is on (one column): the QR code is drawn page-wide there. */
  std::function<bool()> compact;
  /**
   * Hands a `pp-pay-v1:` link to the wallet that registered for it (node-screens ND006); false when the system knows
   * none took it (some cannot tell). Null: not here (phones: no wallet takes the link).
   */
  std::function<bool(const std::string& link)> open_link;
  std::function<bool(const std::string& text)> copy;
  /** A done change, in a toast. */
  std::function<void(const std::string& message)> ok;
  /** A refused change, in words. */
  std::function<void(const std::string& message)> failed;
  /** Asks first: `on_result(true)` when the person agrees. */
  std::function<void(const std::string& title, const std::string& message, const std::string& ok_label,
                     std::function<void(bool)> on_result)>
      confirm;
  /** Asks first, with a checkbox. */
  std::function<void(const std::string& title, const std::string& message, const std::string& checkbox_label,
                     const std::string& ok_label, std::function<void(bool ok, bool checked)> on_result)>
      confirm_with_checkbox;
  /** Unix ms (null: the wall clock). */
  std::function<int64_t()> now_ms;
};

/** Where the node screens show what they made (the view's models bind these). UI thread. */
struct NodesViewPorts {
  std::function<void(const view::NodesShown&)> nodes;
  /** Me's badge on the Nodes row. */
  std::function<void(int count)> badge;
  std::function<void(const view::NodePageShown&)> page;
  std::function<void(const view::NodeAddShown&)> add;
  std::function<void(const view::NodePriceShown&)> price;
  std::function<void(const view::NodeEndShown&)> end;
  std::function<void(const view::NodeShareShown&)> share;
  /** The QR code's size on this window (`compact`: the phone layout). */
  std::function<view::QrDisplay(bool compact)> qr_display;
  std::function<void(const view::PayRequestView&)> pay;
  /** A call to a node is under way: the pages' buttons wait. */
  std::function<void(bool busy)> busy;
};

} // namespace pp::dude::present
