# Own node screens — current state

2026-12-15: design accepted (ON001–ON005; ON007 proposed). on2 and on3 built: pp-cpp-comms v0.32.0 keeps the relays
that carried a message (`ThreadMessage::relays`), the chat store keeps them (`messages.relays`, thread.db 5), and a
message's time line says "Via your node", "Via {name}'s node" or "Via a node" (`src/feature/presenters/ViaNode.{h,cpp}`).
Next: on1.

Under it, built: the engine's node relay calls (pp-cpp-comms: add by link, invites, pending, join, decline, revoke,
delivery first / all) and the settings view models and strings (`src/feature/settings/NodeRelays.{h,cpp}`,
`NodeRelaysView` / `NodeRelayRowView` / `PendingRelayInviteView`, strings `settings.node_relays.*`). The scanner
returns raw text on phones and on computers with a camera.

Not built: on1 and on4–on6 of [PHASES.md](PHASES.md).
