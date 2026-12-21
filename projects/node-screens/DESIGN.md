# Node screens — design

**Status:** Proposed (2026-12-21); the place, the status call, the Pay page and the wallet link agreed by Hongwei the
same day. Decisions: [DECISIONS.md](DECISIONS.md). Built: [CURRENT_STATE.md](CURRENT_STATE.md).
**Builds on:** [own-node-screens](../own-node-screens/) (the calls, the claim, the operator key, the message sign).

## 1. What a person can do

- **The owner** adds their node (a claim code or its link), sets a price for friends, invites contacts, sees who uses
  it and how it is, shares its link, sets an end date, removes it.
- **A friend** answers an invite (in the chat or on Nodes), sees the terms and how long they have paid for, pays,
  leaves.
- **Both** see the invite and the payments where they talk: the 1:1 chat.

Calls stay as today (first-loop FL009).

## 2. The screens

### Me → Nodes

A row on Me for everyone (ND001), its badge counting invites to answer and payments due. The badge reads what the app
holds (the pending invites; each friend's node's last pay status); opening Nodes reads again. Nothing polls in the
background for it.

### Nodes

| Section | A row says | Opens |
|---------|-----------|-------|
| **My node** (one row per node of ours) | its state; how many people | My node |
| **Nodes I use** | the owner's name; paid until, or what is wrong; **Answer** while its invite waits; **Payment due** when one is | the friend's node page (or the invite) |
| **Add a node…** | | the add page (ND002) |

What is owed shows on its node's row, not in a section of its own: a friend owes per node, and the owner's view of what
was paid comes with the status call (ND003).

### My node (the owner)

In order: its state (today: when the app last reached it); **Status** (ND003: health, version, update due, reach and
why, uptime, storage); **People** (each one's state, **Message**, **Remove access**; paid until with ND003;
**Invite a contact…**); **Price for friends** (the terms and **Change**, a page holding today's review and sign);
**Share node link** (text and QR); **Stop the service on a date…** (ND007); **Remove**. Status is pull-only: read when
the page opens. On a linked device it shows and changes nothing (the main device claims, invites and prices; ON005).

### A friend's node

The owner with **Message**; **You**: registered, paid until, state, **Pay for more…**; the terms (price, mailbox,
store, grace); a warning when an end date is set; **Leave this node**. All of it reads today.

### Add a node…

Paste or scan, then checked, claimed (ours) or added, then for ours an optional price and **Invite a contact…**. Every
refusal in words (`MyRelaysFailureText`, the claim's). A scan anywhere that reads a node's text lands here.

### Pay

One page (ND005): amount and fee note, account, network, pay before, the request text, **Copy**, **Open wallet**
(computers, after ND006). Status read again on return.

### The chat cards (ND004)

On the group invite card's pattern: a title, a body, a status line, actions. Owner: "You invited Ann · sent /
received". Friend: "Tom invited you to his node", the price, **Not now** / **Join**, a line once answered; a payment
card (amount, **Pay…**, state); lines the friend's app makes from what it read: "Payment seen · yours until …",
"Paid time ends in 3 days" + **Pay…**, "Tom's node stops on …". Placed by their time among the thread's messages.

## 3. Under each screen

| Screen part | Exists | Still needed |
|-------------|--------|--------------|
| Nodes list, rows, badge | `NodeRelays()`, `NodeRelayFactsFor`, `PendingRelayInvites`, `NodeRelayPayStatus`, `RelayPayViewFor` | the last pay status kept per node for the badge (app) |
| Add a node… | `RelayAddKindOf`, `NodeClaimFlow`, `AddNodeRelay`, the offers and invite calls | the page (app) |
| My node: state, people, price, share, remove | `RelayInvitesIssued`, `RevokeRelayInvites`, `SetNodeRelayOfferResult`, the link, `RemoveNodeRelay` | — (**Remove access** ends a person's invites to every node of ours: `RevokeRelayInvites` takes an account, not a node; its confirm says so: "Remove Ann from your nodes?" with the delete-mail choice) |
| My node: Status, paid until per person | — | ND003: pp-node, core, comms, then the app |
| Stop the service on a date… | core `RelayPaymentClient::SetEnd` | ND007: the comms facade, then the app |
| A friend's node | `NodeRelayOffersAnswer`, `NodeRelayPayStatus`, `RemoveNodeRelay` | — |
| Pay | `NodeRelayPayQuote` / `NodeRelayPayStatus` (the request text) | Open wallet: ND006 |
| Chat cards | the records in the table of ND004 | the transcript taking rows that are not messages; a kept answer per invite (app); `keep` on `relay_invite` (comms, optional) |

## 4. Found in review (2026-12-21)

Fixed in nd1:

- With no https relay listed, Your nodes was hidden: `my_relays_shown` counts https rows only
  (`SettingsMyRelays.cpp`) and the section sits under it. Gone with ND001; nodes no longer depend on it.
- `SettingsCommands.h` says the invitee gets the invite "as a notice in our chat"; nothing shows it there (until ND004).
- `settings.node_relays.add` and `.add.placeholder` are unused.
- docs/ui/SCANNING.md and own-node-screens speak of a Scan beside Me; the Scan buttons are the Chats bar (phones) and
  the Contacts header (wide).

Answered: a friend's **Pay** has no main-device check (`NodeRelays.cpp`), and needs none (ND005).

Carried over: a restored device lists none of the owner's nodes (own-node-screens CURRENT_STATE, Open). "Payment
seen" has no push; the friend's app reads it when a page or the chat opens.

## 5. The seam (ND008)

The view types the screens are written against. They live in the view module, `src/view/nodes/`, except the chat
card, which is in `src/view/chat/`. Present fills them with words that are already final. The view never builds a
sentence, never reads a relay record, and never picks a state from a string.

### 5.1 Rules for every node view

- **Keys, not indexes.** Every action gets back the key of what was tapped: the relay key, the account id, or the
  card's row id. Today's `NodeRelaysActions` passes row indexes, and these go wrong when a list re-reads under a page
  that is busy.
- **Tone is an enum.** `StatusTone` (`src/view/types/StatusTone.h`) picks the dot, chip and status-line colour; it
  replaces the `state_kind` strings of the relay rows:
  `enum class StatusTone { Ok, Pending, Attention, Problem, Quiet };`. Ok is green, Pending muted (accent), Attention
  orange (a payment due, an invite to answer), Problem red, Quiet grey (off, left). One RCSS family,
  `tone-ok|pending|attention|problem|quiet`, serves rows, chips and card status lines.
- **Words come finished.** Every visible field is a `ui::String` worded by present, as in today's models. A field
  that is `""` is not shown, and no flag is needed for that.
- **One partial per shared block.** The terms block and the node header are RML partials, used with
  `{{include:…}}`, each bound to one struct registered with `RegisterStruct`. The same markup then serves every page
  that shows them.

### 5.2 Shared types (`src/view/nodes/NodeViews.h`)

```cpp
/** Whose face a row shows: a contact's avatar (with the node mark), or the node glyph for one of ours. */
struct NodeFace {
  ui::String letter;
  ui::String photo;
  int tone = 0;
  bool node_glyph = false; // our own node: the glyph instead of a person
  bool mark = false;       // the avatar node mark (as on chats and contacts)
};

/** One node as a row: the Nodes list and the head of both node pages. */
struct NodeRow {
  std::string key;  // relay key; actions get it back; not shown
  ui::String title; // "Home node", "Ann's node"
  ui::String line;  // "Answering · 3 people", "Paid until 18 Jan", "Not answering"
  StatusTone tone = StatusTone::Ok;
  ui::String chip;  // "Answer", "Payment due", or ""
  NodeFace face;
};

/** What a node keeps and asks for. One partial (views/node_terms.rml) on the price page, a friend's node and Pay. */
struct NodeTerms {
  ui::String price;   // "300 Credits a month", "Free for friends"
  ui::String mailbox; // "Keeps your mail 7 days · up to 1000 messages"
  ui::String store;
  ui::String grace;
  ui::String end;     // "Stops on 31 Jan"; "" when no end date is set
  ui::String summary; // one line for a chat card: price · mailbox
};

/** A person on a node page: an invitee or member on ours, the owner on a friend's. */
struct NodePerson {
  std::string account; // actions get it back
  ui::String name;
  ui::String line;     // "Joined · invite until 20 Mar", "Waiting for their app to accept", "Owner"
  StatusTone tone = StatusTone::Ok;
  ui::String chip;     // "Paid" with ND003; else ""
  NodeFace face;
  bool can_message = false;
  bool can_remove = false;
};
```

`NodeTerms` replaces the four `relay_offer_*` and four `relay_pay_*` lines, which today are copied field by field
into `RelayPaymentModel::State` twice.

### 5.3 The pages

| Page | How it opens | Model | Present gives it |
|------|-----------|-------|------------------|
| Nodes | a Settings section (`nodes`), shown on Me | `NodesModel` | `std::vector<NodeRow> mine, used`; `can_add` |
| A node | a page pushed over what shows (`push_page`, key `node_page`), from Nodes or a chat | `NodePageModel` | see below |
| Add a node… | pushed, key `node_add` | `NodeAddModel` | the draft, the stage (`Enter`, `Checking`, `Claiming`, `Done`), the error, `can_scan`; on Done for ours, the price and invite steps |
| Price for friends | pushed, key `node_price` | `NodePriceModel` | today's offer fields, the review and the error (moved from `RelayPaymentModel`), plus `NodeTerms` |
| Pay | pushed, key `node_pay`, from anywhere: Nodes, a node page, a chat card | `PayPageModel` | `PayRequestView` (below) |

The pages are pushed rather than Settings subpages because Pay and a node page also open from a chat: a pushed page
sits over any tab, and Back returns to where the person was (NV rules). Only the Nodes list belongs to Settings.

**`NodePageModel`.** One view, `node_page.rml`. The head (`NodeRow`) and the terms (`NodeTerms`) are shared; the
sections are gated by `role` (`Owner` or `Friend`).
- **Owner:**
  - `std::vector<ui::String> status`: the Status block, empty until ND003, so it isn't drawn;
  - `std::vector<NodePerson> people`;
  - `can_invite`, `can_price`, `can_share`, `can_end`, `can_remove`;
  - `read_only` on a linked device, where it shows and changes nothing.
- **Friend:**
  - `NodePerson owner`;
  - `you_line` and `you_tone`;
  - `can_pay`, `can_leave`.
- **Actions:** `message(account)`, `remove_person(account)`, `invite()`, `change_price()`, `share()`, `set_end()`,
  `remove()`, `pay()`, `leave()`. The page knows its node, so no key is passed.

**`PayPageModel`.** The wallet seam. The in-app wallet (FL003) later replaces this one model and view.

```cpp
struct PayRequestView {
  ui::String amount;   // "500 Credits"
  ui::String for_line; // "Tom's node · 1 month · plus the network fee"
  ui::String account;  // "To account 1 204 553"
  ui::String network;  // "Network pp-test-3"
  ui::String before;   // "Pay before 23 Dec 10:30"
  ui::String request;  // the pp-pay-v1: text; "" when nothing is owed
  ui::String state;    // "Waiting for payment", "Payment seen · yours until 21 Jan"
  StatusTone tone = StatusTone::Pending;
  bool can_open_wallet = false; // computers with ND006
};
```

Actions are `copy()`, `open_wallet()` and `check_again()`. Present has one way in, `OpenPay(relay key)`. Every Pay
button calls it, so the request is built in one place.

### 5.4 The chat card (ND004, either way it is decided)

The group invite card becomes the general card. There is no new card type per kind.

```cpp
enum class CardGlyph { Group, Node, Pay };

struct TranscriptActionCard {
  std::string row_id; // a message id, or an app row's: "node:<relay key>:invite",
                      // "node:<relay key>:pay:<quote id or period start>"
  CardGlyph glyph = CardGlyph::Group;
  bool ours = false;  // which side it sits on
  std::string title;
  std::string body;
  std::optional<std::string> status_line; // replaces count_line; "Waiting for payment", "3 members"
  StatusTone tone = StatusTone::Ok;       // the status line's colour (src/view/types; not src/view/nodes)
  std::vector<std::string> action_labels;
};
```

- **One event for every card:** `card_action('<row_id>', <i>)`. Present resolves it. A message-backed card (the
  group invite) maps `i` to its stored `chat_actions`, as `send_chat_action` does today. An app row maps it to that
  row's own verbs (Join, Not now, Pay…). Group invites move to the new event, and `send_chat_action` stays for AI
  turns only.
- **App rows** (ND004 as proposed: cards made from what each side keeps):
  - The transcript takes a body plus a `TranscriptRowDress` that marks the row as `app_row`. An app row gets no
    message menu, no reactions, no send mark and no "Via" line.
  - The answered line ("You joined Tom's node") is a plain `TranscriptSystemLine` under the same row id; a
    `card_action` on that id after the answer does nothing.
  - Present places the rows by time. The view needs no ordering of its own.
- **If Hongwei keeps the stored message**, these view types don't change; only present fills them from a message.

### 5.5 Me's badge

`SettingsSectionRow` gets `int badge = 0`, drawn as the red count, the same as Chats' unread count. Present sets it
on the `nodes` row from what the app holds (ND001's note).

### 5.6 What goes

- **`NodeRelaysModel`:** its rows, invites and pay hooks move to `NodesModel` and `NodePageModel`. The delivery
  choice moves into `MyRelaysModel`, since it stays in Advanced.
- **`RelayPaymentModel`:** it splits into `NodePriceModel` and `PayPageModel`, and the panel-at-a-time state goes.
- **The node blocks of `settings_section_advanced_relays.rml`:** Your nodes, Relay invites, and the two panels.
- **`TranscriptGroupCard`:** replaced by `TranscriptActionCard`. Its markup class `chat-group-invite` becomes
  `chat-action-card`, with a glyph modifier.

### 5.7 Tests the seam brings

- **Partials:** the terms partial is the same markup on its three pages. A layout test includes each page and finds
  the same block.
- **Keys:** a node action routes by key after the list re-reads in a new order.
- **Pay from everywhere:** Nodes, a node page and a chat card each reach `OpenPay` with the same key, and the page
  shows one request.
- **Cards:** the action card draws title, body, status line and actions for both sides. A group invite still accepts
  through it. An app row has no message menu.
- **Gating:** a linked device's node page shows no change buttons (`read_only`), and a friend's page never shows
  owner sections.

## 6. Other repos

| Need | Repo | Order |
|------|------|-------|
| The `status` call (ND003) | pp-node, then pp-cpp-core's client, then the pp-cpp-comms facade | each tags; the app pins after the comms release |
| The end notice on the facade (ND007) | pp-cpp-comms | a comms release; the app pins |
| `relay_invite` sent with the relay's full window (ND004) | pp-cpp-comms | optional; any comms release |
| The wallet as `pp-pay-v1:` handler; one line in PAYMENT.md (ND006) | pp-ledger-apps; pp-specs | any time |
| CLAIM.md and STORE.md headers say "not built"; first-loop CURRENT_STATE lists hn3 and RP009–RP011 as missing | pp-specs | doc fixes; pp-node main has them |
