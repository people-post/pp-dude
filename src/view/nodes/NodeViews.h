#pragma once

#include "view/types/StatusTone.h"

#include <ui/base/Types.h>

#include <string>
#include <vector>

namespace pp::dude::view {

/**
 * The node screens' shared types (pp-dude projects/node-screens DESIGN § 5): present fills them with words already
 * final; "" is not shown. Actions give back keys (a relay key, an account id), never row indexes.
 */

/** Whose face a row shows: a contact's avatar (with the node mark), or the node glyph for one of ours. */
struct NodeFace {
  ui::String letter;
  ui::String photo;
  int tone = 0;
  /** Our own node: the glyph instead of a person. */
  bool node_glyph = false;
  /** The avatar node mark (as on chats and contacts). */
  bool mark = false;
};

/** One node as a row: the Nodes list and the head of both node pages. */
struct NodeRow {
  /** The relay key; actions give it back; not shown. */
  std::string key;
  /** "Home node", "Ann's node". */
  ui::String title;
  /** "Answering · 3 people", "Paid until 2027-01-18", "Not answering". */
  ui::String line;
  StatusTone tone = StatusTone::Ok;
  /** "Answer", "Payment due", or "". */
  ui::String chip;
  NodeFace face;
};

/** What a node keeps and asks for. One partial (views/node_terms.rml) on the price page, a friend's node and Pay. */
struct NodeTerms {
  /** "300 Credits a month", "Free for friends". */
  ui::String price;
  /** "The node says it keeps messages for 7 days: up to 1000 messages, 16 MB." */
  ui::String mailbox;
  ui::String store;
  ui::String grace;
  /** "This node stops on 2027-01-31"; "" when no end date is set. */
  ui::String end;
};

/** A person on a node page: an invitee or member on ours, the owner on a friend's. */
struct NodePerson {
  /** Actions give it back. */
  std::string account;
  ui::String name;
  /** "Joined · invite until 2027-03-20", "Invited · waiting for them to join", "Owner". */
  ui::String line;
  StatusTone tone = StatusTone::Ok;
  /** "Paid" with ND003; else "". */
  ui::String chip;
  NodeFace face;
  bool can_message = false;
  bool can_remove = false;
};

/** What the Pay page shows (ND005): one request. The wallet in the app (FL003) later replaces this page alone. */
struct PayRequestView {
  /** "500 Credits". */
  ui::String amount;
  /** "Tom's node · 1 month · plus the network fee". */
  ui::String for_line;
  /** "To account 1204553". */
  ui::String account;
  /** "Network pp-test-3". */
  ui::String network;
  /** "Pay before 2027-01-03". */
  ui::String before;
  /** The `pp-pay-v1:` text; "" when nothing is owed. */
  ui::String request;
  /** "Waiting for payment", "Payment seen · yours until 2027-01-21". */
  ui::String state;
  StatusTone tone = StatusTone::Pending;
  /** Computers with a wallet that opens payment links (ND006). */
  bool can_open_wallet = false;
};

/** The Nodes list (a Settings section): ours, the friends' we use or are invited to, and whether one may be added. */
struct NodesShown {
  /** The list was read (messaging is up). */
  bool shown = false;
  std::vector<NodeRow> mine;
  std::vector<NodeRow> used;
  /** The main device, with room for another. */
  bool can_add = false;
  /** Me's badge on the Nodes row: invites to answer and payments due. */
  int badge = 0;
  /** The account's node keys have no backup (no recovery phrase, own-node-screens ON008): said under the list. */
  ui::String note;
};

/** One line of a node's Status block (ND003), in its tone: drawn like a row's state line (dot, then words). */
struct NodeStatusLine {
  ui::String line;
  StatusTone tone = StatusTone::Quiet;
};

/** Whose node page this is. */
enum class NodeRole { Owner, Friend };

/** A node page (`node_page`): the head and the terms shared; the sections by role. */
struct NodePageShown {
  NodeRole role = NodeRole::Owner;
  NodeRow head;
  NodeTerms terms;
  /** A linked device: it shows and changes nothing. */
  bool read_only = false;

  // Owner.
  /** The Status block's lines (ND003), each in its tone; none (an unread status): not drawn. */
  std::vector<NodeStatusLine> status;
  std::vector<NodePerson> people;
  bool can_invite = false;
  bool can_price = false;
  bool can_share = false;
  /** Stop the service on a date… (ND007): with the end call. */
  bool can_end = false;
  bool can_remove = false;
  /**
   * A node of ours kept before the person was asked whether it is theirs: "Is this your own node?" above the tools,
   * until they answer (yes: it is; no: removed, after a confirm). Calls do not trust it as theirs meanwhile.
   */
  bool ask_owner = false;

  // Friend.
  NodePerson owner;
  /** "Paid until 2027-01-18", "Invited: not joined yet". */
  ui::String you_line;
  StatusTone you_tone = StatusTone::Ok;
  /** While the invite waits: Join and Not now. */
  bool can_answer = false;
  bool can_pay = false;
  bool can_leave = false;
};

/** Add a node… (`node_add`): where the guided add stands. */
enum class NodeAddStage {
  /** The field and Scan. */
  Enter,
  /** A link checked and added. */
  Checking,
  /** A claim code: the node claimed, then added. */
  Claiming,
  /**
   * "Is this your own node?": a claim code before it is claimed, or a link to a node whose certificate names this
   * account. Yes adds it as theirs; no adds nothing.
   */
  AskOwner,
  /** Added: ours goes on to the price and the first invite. */
  Done,
};

struct NodeAddShown {
  NodeAddStage stage = NodeAddStage::Enter;
  ui::String draft;
  /** Why the last try was refused, in words; "" when none. */
  ui::String error;
  bool can_scan = false;
  /** Done: the node added, as a row. */
  NodeRow added;
  /** Done on a node of ours: Price for friends… and Invite a contact… offered. */
  bool can_price = false;
  bool can_invite = false;
};

/** The owner's price page (`node_price`): the three fields, shown back before they are signed. */
struct NodePriceShown {
  ui::String title;
  /** "Now: Free for friends". */
  ui::String now;
  ui::String price;
  ui::String network;
  ui::String account;
  /** Under the network field: the networks the node takes payments on; "" when it didn't say. */
  ui::String networks;
  /** What the node keeps, as the shared partial. */
  NodeTerms terms;
  bool reviewing = false;
  ui::String review;
  ui::String error;
  /** A call to the node is under way (the buttons wait). */
  bool busy = false;
};

/**
 * The owner's end date page (`node_end`, ND007): when the node stops serving, picked from a few dates and asked once
 * more; or the date set before withdrawn.
 */
struct NodeEndShown {
  ui::String title;
  /** "Now: no end date" / "Now: stops on 2027-03-01". */
  ui::String now;
  /** The dates offered ("In 30 days · 2027-01-20"); `choose(i)` picks the i-th. */
  std::vector<ui::String> choices;
  /** What a date means for the people who use the node. */
  ui::String note;
  /** A date is set: "Keep it running" withdraws it. */
  bool can_withdraw = false;
  ui::String error;
  /** A call to the node is under way (the buttons wait). */
  bool busy = false;
};

/** Share node link (`node_share`): our node's link as text and as a QR code, with Copy. */
struct NodeShareShown {
  /** `pp-relay-v1:…`, selectable; "" while it is read. */
  ui::String link;
  /** The code (QrSvgContent(link)), for data-rml. */
  ui::String qr_svg_rml;
  /** Its size (QrDisplay::css). */
  ui::String qr_size = "200dp";
  /** Why there is no link; "" otherwise. */
  ui::String error;
  /** The link is being read. */
  bool busy = false;
};

/** Pushed node pages: present passes these as PaneSpec::key; ViewCatalog maps them to views/<key>.rml. */
inline constexpr const char* kNodePageKey = "node_page";
inline constexpr const char* kNodeAddKey = "node_add";
inline constexpr const char* kNodePriceKey = "node_price";
inline constexpr const char* kNodePayKey = "node_pay";
inline constexpr const char* kNodeEndKey = "node_end";
inline constexpr const char* kNodeShareKey = "node_share";

} // namespace pp::dude::view
