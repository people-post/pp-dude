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
| My node: state, people, price, share, remove | `RelayInvitesIssued`, `RevokeRelayInvites`, `SetNodeRelayOfferResult`, the link, `RemoveNodeRelay` | — |
| My node: Status, paid until per person | — | ND003: pp-node, core, comms, then the app |
| Stop the service on a date… | core `RelayPaymentClient::SetEnd` | ND007: the comms facade, then the app |
| A friend's node | `NodeRelayOffersAnswer`, `NodeRelayPayStatus`, `RemoveNodeRelay` | — |
| Pay | `NodeRelayPayQuote` / `NodeRelayPayStatus` (the request text) | Open wallet: ND006 |
| Chat cards | the records in the table of ND004 | the transcript taking rows that are not messages (app); `keep` on `relay_invite` (comms, optional) |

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

## 5. The seam

To be filled with the view types agreed under ND008 before nd1 is written: the node row, the terms view, the action
card, the Pay page's entry, and which present struct each takes.

## 6. Other repos

| Need | Repo | Order |
|------|------|-------|
| The `status` call (ND003) | pp-node, then pp-cpp-core's client, then the pp-cpp-comms facade | each tags; the app pins after the comms release |
| The end notice on the facade (ND007) | pp-cpp-comms | a comms release; the app pins |
| `relay_invite` sent with the relay's full window (ND004) | pp-cpp-comms | optional; any comms release |
| The wallet as `pp-pay-v1:` handler; one line in PAYMENT.md (ND006) | pp-ledger-apps; pp-specs | any time |
| CLAIM.md and STORE.md headers say "not built"; first-loop CURRENT_STATE lists hn3 and RP009–RP011 as missing | pp-specs | doc fixes; pp-node main has them |
