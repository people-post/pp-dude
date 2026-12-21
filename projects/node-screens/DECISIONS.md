# Node screens — decisions

Ids `ND…`. Status per entry; a later entry amends or supersedes an earlier one.

## ND001 — Nodes leave Advanced

**Status:** Accepted (Hongwei, 2026-12-21). Supersedes [ON001](../own-node-screens/DECISIONS.md#on001--nodes-live-on-my-relays).

Me gets a **Nodes** row, shown to everyone, with a badge counting the invites to answer and the payments due. The https
relays and the delivery choice (**First relay that answers** / **All relays**) stay on Advanced → My relays. A node's
link or claim code pasted or scanned anywhere opens Nodes' add page (ND002).

**Why:** a node is something a person runs or pays for, not a setting for experts; on My relays it was hidden behind
Advanced and, with no https relay listed, not shown at all.

## ND002 — One page adds a node

**Status:** Proposed (2026-12-21). Widens the agreed "Add my node…" to a friend's link too.

**Add a node…** on Nodes is one guided page. It takes a claim code, our node's link or a friend's link, by its kind
(`RelayAddKindOf`, ON003, ON007): paste or scan → checked → claimed or added → for our node, an optional price → invite.
My relays' add field takes https relays only; a node's text there opens this page with it filled in.

**Why:** one place for every way a node arrives, so no one needs to know which kind they hold; the claim, the price
and the first invite are one job for the owner, not three pages to find.

## ND003 — The owner reads the node's status over Amp

**Status:** Accepted (Hongwei, 2026-12-21). Needs pp-node, pp-cpp-core and pp-cpp-comms.

An owner-only, read-only `status` call: health, version and whether an update is due, the reach verdict and its
reason, uptime, members with registered / paid-until, payments seen and credited, storage used of the quota. Today
these are only on the node's home-network page, its `/status` and the operator CLI; pp-node
[home-node](https://github.com/people-post/pp-node/tree/main/projects/home-node) HN006 and its design § 6 / § 9 name it
a later step. It also gives the version HN011 says the owner's app learns, and the number of friends pp-specs
PAYMENT.md wants before pricing (until then: the app's own invite list).

**Why:** the owner runs the node from the app (HN005); without it the app can only say when it last reached the node.

## ND004 — Invites and payments in the 1:1 chat, as cards of what each side keeps

**Status:** Proposed (2026-12-21). Amends Hongwei's decision of 2026-12-21 (invites and payments in the 1:1 chat
through a stored, thread-bound invite message, both kinds sent for a while and deduplicated by relay id); needs his OK.

The cards are made by the app from what each side already keeps, placed in the 1:1 thread by their time, and never
stored as messages:

| Card | Side | Made from |
|------|------|-----------|
| Invite: "You invited Ann · sent / received" | owner | pp-cpp-comms' `RelayInvitesIssued` (`IssuedInvite`: issued at, ends at, `confirmed` once the friend's app kept it) |
| Invite: "Tom invited you to his node", price, **Not now** / **Join**; a line once answered | friend | `PendingRelayInvites` (`ReceivedInvite`), the node's offers; joined = the node is in the list |
| Payment: amount, **Pay…**, state | friend | `NodeRelayPayQuote` / `NodeRelayPayStatus` |
| "Payment seen · yours until …", "Paid time ends in 3 days" + **Pay…**, "Tom's node stops on …" | friend | the last pay status read, the offers answer's end notice |

One fact the app keeps for them, on the device: the answer to an invite (relay, Join or Not now, when), since the
pending record goes once answered and the line under the card must stay. The cards are the device's:
a linked or restored device shows them only when it holds the same records, as earlier chats do not move either.

**Why:** the invite already reaches the friend: the owner's app sends it again each day until the friend's app says it
kept it (`relay_invite_ack`), so the control lane's 61-minute window delays an offline friend's invite, it does not lose
it. A stored message would add a wire kind, a time of sending both kinds, a dedupe and a pp-cpp-comms release, to show
what both apps hold already. The one gain it keeps, a quicker invite to a friend who was offline, is had by asking
pp-cpp-comms to send `relay_invite` with the relay's full window (`ControlSend::keep`, no wire change).

**Fallback** if the cards must travel as messages (say, to show on a device that never held the invite): the stored
message as decided.

## ND005 — One Pay page

**Status:** Accepted (Hongwei, 2026-12-21)

Every **Pay…** opens one pushed page with one entry (the request and what it is for): amount and fee note, account,
network, pay before, the request text, **Copy** (always), **Open wallet** (computers only, from nd5). Back on the
page, the status is read again; nothing comes back from the wallet. No balance is shown anywhere until a wallet in the
app has one (pp-specs first-loop FL003); that wallet replaces this page only. Pay shows on every device of the account:
it quotes and shows a request and changes no record of the account.

**Why:** one place to change when the wallet moves into the app; a made-up balance would be a promise the app cannot
keep, the same rule as no AI answers without a model.

## ND006 — The wallet opens payment links

**Status:** Accepted (Hongwei, 2026-12-21), optional. pp-ledger-apps and one line in pp-specs PAYMENT.md.

The wallet registers for `pp-pay-v1:` links (macOS Info.plist; Linux `.desktop` `x-scheme-handler/pp-pay-v1`; an
AppImage only when integrated; no Windows package). A link reaches the running window and opens Send filled in, as a
paste does; it never pays without the person confirming. PAYMENT.md: a request may be opened as a link; a wallet only
fills it in. On our side **Open wallet** opens the link, and where that fails says to paste the copied request.

## ND007 — The owner sets an end date from the app

**Status:** Accepted (Hongwei, 2026-12-21, with the screens). Needs pp-cpp-comms.

**Stop the service on a date…** on My node signs and sends the node's end notice. pp-cpp-core has it
(`RelayPaymentClient::SetEnd`); the pp-cpp-comms facade does not pass it on yet. A friend's node page and chat show the
date (already read from the offers answer).

## ND008 — The seam is agreed before the screens

**Status:** Accepted (2026-12-21); the types in DESIGN § 5

`src/present/` keeps the facts, the rules and every word of state (`NodeRelayFactsFor`, `RelayPayViewFor`, the pay and
offer rules); the view types take those, never an engine type, and one wording feeds the list row, the node pages, the
chat cards and the Pay page. Present's fillers (`src/present/nodes/`) are pure: facts in, the view's structs out, no engine call, so they are tested
without a hub; present includes the view's types, never the other way. Engine calls block, so present runs them on a worker and pages read again on open and on
`SetOnOurRelaysChanged`. The view types (a node row shared by the list and both node pages, one terms view, one action
card for the chat cards with the group invite moved onto it, the Pay page's one entry) are the view's, recorded in [DESIGN § 5](DESIGN.md#5-the-seam-nd008), agreed before nd1 is written.

**Why:** the screens will be rearranged again; behaviour that lives in one place under them does not move when they do.
