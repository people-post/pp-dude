# Own node screens — design

**Status:** Proposed (2026-12-15). Decisions: [DECISIONS.md](DECISIONS.md). Built: [CURRENT_STATE.md](CURRENT_STATE.md).
**Builds on:** [first-loop FL009](https://github.com/people-post/pp-specs/blob/main/programs/first-loop/DECISIONS.md#fl009--in-the-first-loop-messages-go-through-the-node-calls-work-as-today) (messages through the node; calls as today) and pp-node [home-node HN005](https://github.com/people-post/pp-node/blob/main/projects/home-node/DECISIONS.md#hn005--the-owners-app-claims-the-node-and-is-its-operator) (the owner's app
claims the node and is its operator).

## 1. What a person can do

Two people, neither an expert. The owner has a node that is running; its link is text (`pp-relay-v1:…`) and a QR code
([pp-specs LINK.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/LINK.md)).

1. **The owner adds their node.** They paste its link or scan its QR code. The app checks the node and registers with
   it; the node shows in their list with its state.
2. **The owner invites a friend.** From the node's row they pick a contact. The friend gets the invite.
3. **The friend joins.** They see the invite and accept it; the node shows in their list as the owner's.
4. **They talk.** A message between them that went through the node says so, plainly.

This is the plain version (ON002): every feature reachable and labelled, nothing polished. The layouts are arranged
later; the behaviour sits under them and does not move.

**Built first: steps 1 and 4 for messages** (ON005). Where the invite and the join happen (2 and 3) is a flow choice
for the app's design, asked in § 6 before it is built. Calls are not in this project: the first loop means messages
through the node, and calls work as today (FL009).

## 2. Where it lives

All on **Me → My relays** (ON001), the page that already lists the https relays
([UI_DESIGN_SYSTEM § My relays](../../docs/ui/UI_DESIGN_SYSTEM.md#my-relays)). A node is a relay to the person; one
page answers "where does my mail go".

| Part | What it shows | Under it |
|------|---------------|----------|
| **Add relay…** (existing) | The same field and **Scan QR code**. A node's link is accepted beside an https relay's link | The link's kind picks the call (ON003): `pp-relay-v1:` → `AddNodeRelay`, else the https add |
| **Your nodes** (new section, after the https relays) | One card per node: whose (yours / "<name>'s node"), registration (`Registered until <date>` / `Registering…` / why not, in words), reach (`Reachable` / `Couldn't reach it`), and on yours the people invited (each with its end date, "waiting" until they keep it, **Revoke**). **Remove…** on each, the delivery choice (**First relay that answers** / **All relays**) | #957's `NodeRelaysViewFor` and `NodeRelaysView` / `NodeRelayRowView`, unchanged |
| **Invite…**, **Invites to nodes**, a count on Me | Waits for the invite flow (ON005, § 6); if it is settings, a picker page and a section with **Join** / **Decline** | `InviteToMyRelay`; #957's `PendingRelayInvitesViewFor`; `AcceptRelayInvite` / `DeclineRelayInvite` |
| **The sign** | A message: "Via your node" (or "Via <name>'s node") in its status line | A per-message record (§ 3) |

A scan from the **Scan** action beside Me that reads a node's link opens My relays' add with the link filled in
(ON003), so the person does not need to know where nodes go.

**The owner's add becomes a claim** (HN005), as [pp-specs CLAIM.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/CLAIM.md)
defines it: the add field (and its Scan, and the Scan beside Me) takes a claim code by its kind, as it takes a link
(ON003, ON007), and the app adds the node by the link the `claim` reply carries, as a pasted link is added. Only the
main device claims. While it runs the field says `Setting up your node…`; each refusal is in words. A plain node link
still goes to the node add. The link's optional `relays`
([LINK.md](https://github.com/people-post/pp-specs/blob/main/contracts/relay/LINK.md)) reads with the pinned core and
is handed to the engine as it came.

## 3. Under the screen

What exists (pp-cpp-comms v0.33.0, pp-cpp-core v7.2.0 and pp-dude main) and what each part still needs.

### Add by link

- **Exists:** `ConversationsFacade::AddNodeRelay(text)` finds the link anywhere in the text, checks the node over Amp
  and registers (the owner without an invite, anyone else with the owner's invite). It blocks: the app runs it on a
  worker and re-reads the list on `SetOnOurRelaysChanged`. Its refusals are already worded (`MyRelaysFailureText`:
  unreadable link, unreachable, needs a newer app, not ours and no invite, list full, already listed, not the main
  device). The scanner (`QrScanController`) returns raw text on phones and on a computer with a camera.
  `IsNodeRelayLinkText` exists.
- **Missing (pp-dude):** the settings commands for node relays (list, add, remove, delivery, invite, invitees, revoke,
  pending, join, decline); the mapping of the facade's lists into #957's facts; the routing by link kind in the add
  field and in the Me scan (today a scanned node link goes to the https add and fails there, and the Me scan calls it
  unsupported).

### The claim

- **Built (pp-dude, on5):** `NodeClaimFlow` (`src/feature/settings/NodeClaim.{h,cpp}`) over pp-cpp-core's claim code
  and `NodeClaimClient`: the request card, the operator key (ON008, `OperatorKeyStore::ForAccount`: pp-cpp-core's
  derivation from the account's recovery seed, never written; only an account with no seed keeps a sealed random key in
  `operator_key.enc`, and Your nodes tells its owner that key has no backup), the certificate the key signs
  for the node (version 2, the Amp binding, the account as `owner`; read back before it goes), `claim`, then
  `AddNodeRelay` with the answered link (the engine lists it in `owned_relays` and registers as owner). A claim whose
  answer was lost is made again: on the node's `already_claimed` (a claimed node says it to `claim_request` already),
  pp-cpp-core's `NodeClaimClient::ClaimedBy` reads its identity and finds the claim took when the certificate is our
  operator set's for this node naming this account (CLAIM.md § A lost answer); nothing is kept between claims, so it
  works after a restart, and a node already in our list (that relay id and PeerId) is done. `NodeClaimFailureText` words
  every refusal. The routing by kind is `RelayAddKindOf`.
- **Missing (pp-cpp-comms):** a way for the app to reach an unclaimed node over Amp. The engine reaches node relays on
  its own relay port (`NodeRelayAccess`, private to the hub); the facade offers no relay-call transport to a PeerId that
  is not yet a relay of ours. Needed: a facade call that answers an `IRelayTransport` over Amp to a claim code's PeerId
  with its address hints (and, once the engine dials them, its `relays`), on the hub's relay port and detached with the
  mesh; none while the mesh is down. Until it is there the app's claim port is unset and the claim says this version
  cannot set up a node yet.
- **Not testable end to end yet:** pp-node's side of the claim (home-node hn2) is not merged; the flow is tested
  against a node played in memory.

### Invite and join

- **Exists:** `InviteToMyRelay(account, relay)`, `RelayInvitesIssued(relay)`, `RevokeRelayInvites`; on the friend's
  side `PendingRelayInvites()`, `AcceptRelayInvite`, `DeclineRelayInvite`. Invites are sent only when asked; a sweep
  renews, re-sends and revokes. The invitee must be a contact whose relay grant we hold and who is not blocked.
- **Missing (pp-cpp-comms):** a query of the contacts who can be invited to a relay (the hub's check is internal; the
  picker must not offer people the engine would refuse). A hook when an invite arrives, so the count and a notice can
  show without polling (today only the general our-relays change fires).

### The sign

- **Messages, missing (pp-cpp-comms):** which relay carried a message. A message records only `Relayed` and its
  transport (`Relay` / `Direct`), never which relay. Sending copies to a node goes on a background task that never
  fails the send; receiving marks `Relay` whichever inbox was polled. Needed: the relay key that accepted an outgoing
  copy and the inbox an incoming one came from, kept with the message, and readable by the view model (ON004).
- **Calls: not in this project** (FL009). For a later change of its own, what was found: nothing makes a call between
  two people who share a node choose that node as its hop (a pp-node can host the mesh's media relay, but the hop is
  not picked by it), and the call's state names the path's kind (direct / punched / circuit), never which relay.

### The card check

pp-node's question: does an account card that lists an own node, and no https origin, pass a relay's card check? **It
passes.** The check (`CheckSemantics` → `VerifyCardRelays`) validates only the card's https `relays` list. A node goes
in the card's extension area as `amp_relays` and `owned_relays`, both non-critical (a reader that does not know them
keeps them), and the check refuses only unknown critical entries. The app never puts a node's key into `relays`
(`OwnCards::SetRelays` drops anything that is not https). A malformed `owned_relays` value fails only the owner's
receipt authority, not a registration. Nothing to change.

## 4. What the layout may move and what must stay

For the arrangement after the plain version:

- **Free:** where each part sits, on this page or another; grouping, order of sections, wording, a guided path over
  the same calls; whether the sign is a word, an icon or a detail.
- **Stays:** the calls and their order where the engine needs it. Add checks then registers (one action). A friend's
  node can be added only after its invite is joined. Only the main device changes the list. Invite needs a picked
  contact from the eligible list. Remove of a node of ours revokes its invites.

## 5. Not here

- The node's own start, its QR code and its status page (pp-node, fl2); reachability at home (fl3).
- Payment (fl4): the app's "what to pay" text and QR come in a later project.
- Files, push, the directory and the assistant stay on the https relay (the node is never preferred, NR4).

## 6. Open: the invite flow

Two choices for the app's design, answered before the invite is built (ON005). The engine sends, keeps, renews and
revokes invites the same way in every case; what differs is where a person meets them.

1. **Where the owner invites a friend.**
   - *From the node, in settings:* the node's card on My relays has **Invite…**, which opens a list of the people who
     can be invited. Needs from the engine: the list of contacts the node can invite (today the engine checks this
     inside, and the app cannot ask).
   - *From the friend:* the friend's chat or contact page has **Invite to my node** (shown when the person has a node
     and the friend can be invited). Needs: the same check, asked for one person.
2. **Where the friend sees the invite and joins.**
   - *In settings:* My relays lists the invites waiting, with **Join** / **Decline**, and a count shows on Me. Needs: a
     signal when an invite arrives (today only the general change of the relay list fires).
   - *In the chat with the owner:* the invite shows as a line in their chat, with **Join**, like a group's invite.
     Needs: the engine to post that line when the invite arrives and to mark it joined or ended later (today it posts
     nothing in the chat).

Any pair works with the same engine calls; the chat line is the only part that needs new engine work beyond a query.

