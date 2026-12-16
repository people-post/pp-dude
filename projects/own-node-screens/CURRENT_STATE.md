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

Not built: on4–on6 in [PHASES.md](PHASES.md).
