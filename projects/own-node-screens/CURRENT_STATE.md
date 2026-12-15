# Own node screens — current state

2026-12-15: design proposed; no screen built.

Under it, built: the engine's node relay calls (pp-cpp-comms: add by link, invites, pending, join, decline, revoke,
delivery first / all) and the settings view models and strings (`src/feature/settings/NodeRelays.{h,cpp}`,
`NodeRelaysView` / `NodeRelayRowView` / `PendingRelayInviteView`, strings `settings.node_relays.*`). The scanner
returns raw text on phones and on computers with a camera.

Not built: everything in [PHASES.md](PHASES.md).
