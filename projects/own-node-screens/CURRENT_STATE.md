# Own node screens — current state

2026-12-15: design accepted (ON001–ON005, ON007). on2 and on3 built: pp-cpp-comms v0.32.0 keeps the relays
that carried a message (`ThreadMessage::relays`), the chat store keeps them (`messages.relays`, thread.db 5), and a
message's time line says "Via your node", "Via {name}'s node" or "Via a node" (`src/feature/presenters/ViaNode.{h,cpp}`).
2026-12-16: on1 built (below).

Under it, built: the engine's node relay calls (pp-cpp-comms: add by link, invites, pending, join, decline, revoke,
delivery first / all) and the settings view models and strings (`src/feature/settings/NodeRelays.{h,cpp}`,
`NodeRelaysView` / `NodeRelayRowView` / `PendingRelayInviteView`, strings `settings.node_relays.*`). The scanner
returns raw text on phones and on computers with a camera.

**on1 built** (add and list): the settings commands for node relays (list, add, remove, delivery, revoke) and the
mapping of the facade's list into the facts (`NodeRelayFactsFor`); My relays' Add field and its Scan send a
`pp-relay-v1:` link to `AddNodeRelay` and anything else to the https add; the Scan beside Me opens My relays with a
node's link in that field (with Advanced not listed, a note says to turn it on); the Your nodes section (whose, state,
reach, people invited with Revoke, Remove, the delivery choice). Invite, the pending invites, join and decline wait for
on4.

**on5 built** (the owner's claim; pins: pp-cpp-core v7.3.0, pp-cpp-mesh v14.1.0, pp-cpp-amp v9.9.1, pp-cpp-comms
v0.33.0, pp-node lib-v3.2.0): My relays' Add field, its Scan and the Scan beside Me take a node's claim code by its kind
(`RelayAddKindOf`); the claim (`NodeClaimFlow`: request card, operator key, certificate, `claim`, a lost answer found
again, then `AddNodeRelay` with the answered link), main device only, every refusal in words; the operator key
derived from the account's recovery seed by pp-cpp-core (ON008), or for an account with no seed a sealed random key in
`operator_key.enc`, which Your nodes says has no backup (`OperatorKeyStore`). **Waiting:** the engine call that
reaches an unclaimed node over Amp (pp-cpp-comms, [design § 3 The claim](DESIGN.md#the-claim)): until it is pinned the
claim says this version cannot set up a node yet. pp-node's side (hn2) is not merged, so nothing is tested end to end.
A lost answer is recognised, after a restart too, by pp-cpp-core's `ClaimedBy` (relay id and owner, not the
certificate's bytes). The operator key is tested against core's derivation for a fixed seed; pp-specs' recovery seed
vectors (which add its public key) are not at a tag yet, and a vector test follows when they are.

Tried end to end (2026-12-16) on the app lab's relay against pp-node main in first-run mode, with pp-cpp-comms'
claim transport (#76, to be v0.34.0): the claim, a claim code read again (after a restart too), another account's
node and a wrong secret all work. **Open:** a second node of the same account is claimed, but the engine's list keys
node relays by relay id, and one operator key gives every node of the account the same relay id, so the add refuses
it as listed already.

Not built: on4 and on6 in [PHASES.md](PHASES.md).
