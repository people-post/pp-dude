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

## ND004 — A node invite is a chat message, as a group invite is

**Status:** Accepted (Hongwei, 2026-12-21). Replaces the control-lane invite; no compatibility kept with it.

The owner's invite to a node is a message in the 1:1 chat, built as the group invite is: a system message with its
payload (the signed invite and the node's link), sent, held and retried as any message, kept in both chats. The
friend's app takes the invite into its waiting invites from the message and adds **Not now** / **Join**; the answer
is kept on the message (as a group invite's is), which then reads as a line ("You joined Tom's node"). The owner's copy
reads "You invited Ann" with its delivery state.

The friend's app writes the payment lines into the same chat itself, kept and never sent, as the "group owner can't be
reached" card is: a payment card (amount, **Pay…**, state, updated in place), "Payment seen · yours until …",
"Paid time ends in 3 days" + **Pay…**, "Tom's node stops on …", each when a read of the node's pay status or offers
finds it.

The control-lane `relay_invite` and its ack and daily re-send go: no one uses node invites yet (Hongwei, 2026-12-21),
so nothing is sent both ways and released apps are not kept in step for this feature. The invite's renewal, end and
revoke travel the same way, as hidden system messages in the direct chat (as group membership events do): a renewal
refreshes the friend's record without a line; an end or a revoke drops it and marks the invite's message ended. The
revoke to our own node is unchanged.

**Why:** the group invite already does all of it: delivery to an offline friend, a card in both chats, the answer kept
with the history. Every row in a chat stays a message, so the chat needs no rows of another kind and the app keeps no
facts of its own beside them.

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

## ND009 — A node is the person's own only after they say so

**Status:** Accepted (Hongwei, 2026-12-31). Needs pp-cpp-comms v0.106.0 (`OwnerWord`, `ConfirmOwner`,
`owner_confirmed`); pp-specs CLAIM.md and CARD_ENTRIES § owned_relays.

A node whose certificate names this account is the person's own once they said it is: **Add a node…** asks **Is this
your own node?** before a claim code is claimed, and for a link to such a node; **Yes, it's mine** adds it as theirs,
**No, don't add it** adds nothing. A node of ours kept before this was asked stays as it is, with its page asking above
the owner's tools until they answer; there, **No** removes it after a confirm. Until they say yes, calls do not use it
as their own node, and it vouches for nothing. A friend's node is never asked. Only the main device asks.
