# Own node screens — current state

2026-12-15: design accepted (ON001–ON005, ON007). on2 and on3 built: pp-cpp-comms v0.32.0 keeps the relays
that carried a message (`ThreadMessage::relays`), the chat store keeps them (`messages.relays`, thread.db 5), and a
message's time line says "Via your node", "Via {name}'s node" or "Via a node" (`src/present/ViaNode.{h,cpp}`).
2026-12-16: on1 built (below).
2026-12-21: [node-screens](../node-screens/CURRENT_STATE.md) nd1 moves these screens to Me → Nodes
(`src/present/nodes`, `src/view/nodes`); My relays keeps the https relays and the delivery choice. `SettingsNodeRelays`,
`SettingsRelayPayment`, `NodeRelaysModel`, `RelayPaymentModel` and `NodeRelaysView` are gone; the sections below say
what on1–on5 built at the time.

Under it, built: the engine's node relay calls (pp-cpp-comms: add by link, invites, pending, join, decline, revoke,
delivery first / all) and the settings view models and strings (`src/present/settings/NodeRelays.{h,cpp}`,
`NodeRelaysView` / `NodeRelayRowView` / `PendingRelayInviteView`, strings `settings.node_relays.*`). The scanner
returns raw text on phones and on computers with a camera.

**on1 built** (add and list): the settings commands for node relays (list, add, remove, delivery, revoke) and the
mapping of the facade's list into the facts (`NodeRelayFactsFor`); My relays' Add field and its Scan send a
`pp-relay-v1:` link to `AddNodeRelay` and anything else to the https add; the Scan beside Me opens My relays with a
node's link in that field (with Advanced not listed, a note says to turn it on); the Your nodes section (whose, state,
reach, people invited with Revoke, Remove, the delivery choice).

**on4 built plain** (ON005 as amended 2026-12-17): Invite… on a node of ours opens the people picker (saved contacts
with an Account ID, not blocked, not us or PP support; up to 10 at a time) and invites each one ticked; the invites to
friends' relays waiting for the person show under Relay invites with Accept (the relay is checked and added) and
Decline (asks first), on the main device only. Behaviour then: `SettingsNodeRelays` and `NodeRelaysModel`, gone with
node-screens nd1.

**on5 built** (the owner's claim; pins: pp-cpp-core v7.4.0, pp-cpp-mesh v14.1.0, pp-cpp-amp v9.9.1, pp-cpp-comms
v0.34.0, pp-node lib-v3.4.0, pp-specs v1.4.0): My relays' Add field, its Scan and the Scan beside Me take a node's claim
code by its kind (`RelayAddKindOf`); the claim (`NodeClaimFlow`: request card, operator key, certificate, `claim`, a
lost answer found again, then `AddNodeRelay` with the answered link), main device only, every refusal in words; an
operator key per node (ON009, by the claim code's `peer_id`) derived from the account's recovery seed by pp-cpp-core
(ON008), or for an account with no seed a sealed random key per node in `operator_key.enc` (at most 64), which Your
nodes says has no backup (`OperatorKeyStore`). The node is reached by
pp-cpp-comms' `NodeClaimTransport` over the code's address hints; dialing the code's `relays` is fl3. A lost answer is
recognised, after a restart too, by pp-cpp-core's `ClaimedBy` (relay id and owner, not the certificate's bytes). The
operator key is tested against core's derivation; core's own tests hold pp-specs' per-node vectors.

Tried end to end (2026-12-16) on the app lab's relay against pp-node main in first-run mode, with pp-cpp-comms'
claim transport (v0.34.0): the claim, a claim code read again (after a restart too), another account's
node and a wrong secret all work. A second node of the same account, refused then as listed already (one operator key
gave every node one relay id), is fixed in the app by
[ON009](DECISIONS.md#on009--an-operator-key-per-node-derived-with-its-peerid): a key per node, sealed per node for an
account with no seed, derived with the node's PeerId by pp-cpp-core v7.4.0 (`DeriveRelayOperatorSeed`) for one with a
seed.

**What a relay says of itself** (pp-specs NODE_RELAY_RECORDS.md § What the relay says of itself; pp-cpp-comms
v0.42.0's `NodeRelayOffersAnswer`): Price for friends… fills the network with the one the relay takes payments on,
words one it doesn't take (and a price where it takes none) before anything is signed, and signs within the relay's
limits; a refusal for limits above its own brings them, and the next Sign keeps to them. A refusal says why: the network,
the account, the ledger out of reach. Both panels show what the relay keeps (messages, storage while the store is on,
the grace period) and its end notice, a friend's the offer's limits lowered to the relay's own where those are lower.
Rules in `src/present/settings/RelayPayment.{h,cpp}`; the lines are model fields (`relay_offer_networks`,
`relay_*_mailbox` / `_store` / `_grace` / `_end`), placed plain in both panels: the networks under the price
form, and what the relay keeps as a card of wrapping lines, each shown only when it says something (until #1047).

**The file screens** of pp-cpp-comms' file delivery (v0.44.0, its projects/file-delivery § The file ask): a received
file the fetch could not get offers "Ask for it" on its failed card (`ConversationsFacade::AskForFile` on a worker,
once a day per file), and the card's line says what the sender answered (not available, busy, cannot place it), else
that we asked, before any retry line. The rule is `DecideFileAskNote` in `src/present/AttachmentRetryNote.{h,cpp}`,
filled into the transcript's waiting card and the download card. "Asked" stays on the device that asked (sending it to
the others would change the wire). The fetch itself, its ladder through the node, and "update the app to view" for an
older app are pp-cpp-comms'.

**Open: a restored device lists none of the owner's nodes.** Node relays live in the profile's `our_node_relays.json`,
which nothing syncs or backs up (the account locker keeps only the https relays), so after a restore My relays shows no
nodes until each is added again. What would close it: on restore, rebuild the list from the account card's
`amp_relays` (relay id and hints, each ending in the node's PeerId) and `owned_relays`, each checked against the node's
certificate. Not built.

on6 and on4's rearrangement (#1047) moved to [node-screens](../node-screens/) (2026-12-21); the restore gap above stays
open there.
