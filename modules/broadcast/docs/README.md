# broadcast — module docs

Live broadcast: join tickets, viewer ladders, relay media, the RPC codec, the signed peer-announce feed and the viewer workflow. A sibling of calls on the same neutral layers — the live session they share ([live](https://github.com/people-post/pp-cpp-realtime/blob/main/modules/live/docs/README.md), in pp-cpp-realtime: the relay stream a publisher sends on, the media sessions' owner, the media key wrap, the roles and the seat they ask a media relay for: a broadcaster attaches as a publisher, a viewer as a subscriber) — never on calls; calls never names it.

**Paths:** this folder ([`modules/broadcast/`](../)) and its hub ([`hub/`](../hub/)); includes read `"broadcast/…"`, namespace `pp::broadcast`. Its targets (`pp_broadcast`, `pp_broadcast_hub`) are in [`CMakeLists.txt`](../CMakeLists.txt); its tests carry the CTest label `capability:broadcast`.

**Below it:** live, media, delivery and what is below them — not calls, the conversation or pricing (CR029 move 4) ([capability-repos DESIGN § Target](../../../projects/capability-repos/DESIGN.md#target), [SRC_LAYOUT § Dependency order](../../../docs/architecture/SRC_LAYOUT.md#dependency-order)).

## Docs about it

- Vectors: pp-specs `vectors/`: `broadcast_join_ticket_vectors.json`, `peer_announce_tip_vectors.json` (at the tag `cmake/PpPins.cmake` pins; [pp-specs](https://github.com/people-post/pp-specs/blob/main/vectors/README.md))
- Projects: [peer-scoped-broadcast](../../../projects/peer-scoped-broadcast/), [media-client-layers](https://github.com/people-post/pp-cpp-realtime/tree/main/projects/media-client-layers/)
- Decisions: [CR003](../../../projects/capability-repos/DECISIONS.md#cr003--calls-and-broadcast-are-one-repo-realtime), [CR022](../../../projects/capability-repos/DECISIONS.md#cr022--capabilities-move-into-capabilitiesname-before-any-repo-split)

This folder holds the module's own docs and leaves with its code when the module leaves this repository ([CR025](../../../projects/capability-repos/DECISIONS.md#cr025--documentation-lives-with-what-it-describes-pp-specs-public-holds-shared-contracts-vectors-and-cross-repo-programs), [CR005](../../../projects/capability-repos/DECISIONS.md#cr005--move-a-capability-only-when-a-second-app-needs-it)). The contracts and projects above stay where they are until then; shared ones go to pp-specs after release 1.
