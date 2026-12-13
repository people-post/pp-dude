# Capability repos — the network layers (CR031)

**Status:** Accepted 2026-12-08 as [CR031](DECISIONS.md#cr031--the-network-layers-each-repo-gives-the-one-above-a-small-surface-it-owns) (Hongwei); the steps are
[PHASES § P6](PHASES.md#p6--the-network-layers-cr031).  
**Starting point:** three proposals that will not be merged — pp-cpp-amp
[#63](https://github.com/people-post/pp-cpp-amp/pull/63) (what Amp gives a host), pp-cpp-mesh
[#30](https://github.com/people-post/pp-cpp-mesh/pull/30) (what the mesh gives a host) and pp-cpp-core
[#39](https://github.com/people-post/pp-cpp-core/pull/39) (core without the mesh host or Amp) — and the review of them
(§ [What the review found](#what-the-review-found)).  
**Aim:** each repo gives the one above it a small surface it owns, and never passes on another repo's internals; the
work lands bottom up, **one repo finished before the next**, with as few pins and pin bumps as possible on the way.

## The shape

```
 pp-dude      the app people use              pp-node   the program that serves others
     │                                            │
     ├──────────── pp-cpp-comms ──────────────────┤        pp-ledger (the chain)
     │         conversations between people       │            │
     │                                            │            │
 pp-cpp-core  the person's world, no networking   │            │
     │                                            │            │
     │              pp-cpp-mesh ──────────────────┘            │
     │        finding and reaching peers; node services        │
     │                     │                                   │
     │              pp-cpp-amp  ◄──────────────────────────────┘
     │        a private conversation with one peer over UDP
     │                     │
  pp-cpp-mesh-types:  the words for peers and the mesh, no sockets
     │
 pp-cpp-common, pp-cpp-crypto   the foundation: runtime, logging, keys
```

| Repo | What it is for | What it gives the layer above | What it must not do |
|---|---|---|---|
| **pp-cpp-common / pp-cpp-crypto** | The runtime, logging, JSON, keys and PeerIds | As today, plus `PublicAddress` (moved down from core and mesh) | Know about peers or networks |
| **pp-cpp-mesh-types** (new) | All of `mesh/types`: the words for peers and the mesh — the phone book (`DirectoryHit`, `MeshNodeHit`, `IDirectoryClient`), address disclosure, hop candidates and multiaddr reading, relay scope, service load, media channels, the mesh's configuration records and its executors | Plain data types and interfaces | Open a socket, or link Amp |
| **pp-cpp-amp** | A private, reliable conversation with one peer over UDP | A node, one driver, a dial, a channel, a snapshot, budgets (#63's six things) | Hand out its link, mux or session objects |
| **pp-cpp-mesh** | Finding and reaching peers, and the services a node offers others (relay, hop, DHT, directory) | A node, a policy, a reach request, a **protocol port**, a snapshot, a lookup, operator counters, role presets | Hand out the Amp stack or its coordinators |
| **pp-cpp-core** | The person's world without networking: account, people and contacts, payment, HTTP to providers | The capabilities apps and comms build on | Link the mesh or Amp |
| **pp-cpp-comms** | Conversations between people: messaging, delivery, calls, live | Hubs and facades the apps compose | Reach below the mesh's protocol port |
| **pp-ledger** | The chain: blocks, consensus, its RPC | A library whose network side is a protocol on whatever node hosts it | Need the mesh, or a host's Amp internals |
| **pp-node** | The program a person runs to serve others: relay, mailbox, hop, DHT, directory, the ledger role; and its library of node services | Node services, shared with pp-dude's desktop node role | — |
| **pp-dude** | The app people use: UI, AI, composing everything; owns the version set | — | Reach past the facades below it |

## Five decisions the shape rests on

1. **One protocol port, in two layers** (decided at step 4, Hongwei 2026-12-09). **Amp's port is "a protocol on a
   link":** serve a protocol id (each inbound channel arrives as a `ChannelSession` with its link handle) and open it
   on a link or dial key (a coded result and a `ChannelSession`), with warm and clear warm — built only from Amp's
   promised surface. **The mesh's port is "a protocol to a peer":** the same shape, but open takes a PeerId and the
   mesh reaches the peer first (direct, punched, relayed), then opens through Amp's by the PeerId, never pinning the
   link the reach found. Amp's port picks the peer's Connected link, a direct one over a relayed one (v7.5, found by
   the mesh's lab L4): a channel opened while relayed stays on its link when a punch lands; the next open goes
   direct. The same `ChannelSession` comes back either way. comms uses the mesh's; pp-ledger uses Amp's — from its own Amp node standalone, handed over by
   pp-node when hosted. pp-ledger's `AmpHost` (today `MeshRuntime&` and `PeerLinkManager.h` in an installed header)
   becomes "give me a port", hosted or not. The mesh hands out ports, not the Amp node (its driver claim, admission
   and config are the host's).
2. **The mesh passes on only Amp's promised surface.** The port may name Amp's channel policy, channel session, link
   handle and snapshot — the things #63 makes Amp's supported API — and nothing else of Amp. An Amp major then forces a
   mesh major only when that promised surface changes.
3. **Node services move into pp-node's library.** pp-dude already pins it (`pp::node`, `lib-v1.5.0`), so the reason #39
   gave for keeping `NodeMeshServices` in core ("a second library both apps pin") does not hold. Core then needs no
   mesh at all, and the `PpCoreNode` include-order build is not needed.
4. **All of `mesh/types` gets a small repo of their own**, `pp-cpp-mesh-types` (#39's option A). Not only the shared
   records #39 named: pp-cpp-core uses `MeshHopDial`, `MeshConfigTypes`, `ServiceLoad` and `MeshExecutors` in the parts
   that stay in core, and every header depends on pp-cpp-common alone, so they all move (Hongwei, 2026-12-08). The name is agreed
   (Hongwei, 2026-12-08): it is what the target (`pp_mesh_types`), the headers (`mesh/types/…`) and the names
   (`pp::mesh::`) already say, so no call site changes; `pp-cpp-peers` (clashes with core's `people_peers`) and
   `pp-cpp-directory` (too narrow) were weighed. One new
   pin, only for the repos that talk about peers; a phone-book change moves only them. Option B (a second target in
   pp-cpp-common) adds no pin but moves the most widely shared one for every phone-book change (§ [Pins](#pins)).
5. **Budgets: Amp has the brakes, the mesh knows the role, the app picks it.** Amp builds the limits (#63 step 4,
   A-ADV-01/05/07); the mesh offers presets — phone, desktop, serving node; pp-node picks "serving node", pp-dude
   "phone" or "desktop". A minor pin bump never changes a host's limits by surprise.

## Rules across the repos

- **The app owns the version set** (CR012). Each library's CI also builds against a published set known to work
  together, the same versions the apps pin, so a library is not built in an app against versions its CI never ran
  (today Amp's CI uses pp-cpp-common v1.2.1 and the mesh's v1.5.0, while every app runs v1.7.1).
- **A public header shows its own repo's surface**, plus the promised surface of the layer directly below; never
  another repo's internals.
- **Majors land bottom up as a release train:** the new surface in a minor; every consumer moves to it and releases;
  then the major removes the old; then each consumer bumps its pin once.
- **Maintenance branches:** a library keeps a branch for any major that a supported app release still pins, and
  security fixes go there too. Today the release branches (pp-dude `release/app-1.1`, pp-node `release/10.1`) pin Amp
  v6.1.0, mesh v10.2.0, core v0.1.3 and pp-ledger `release/v1.8.1`, and no library repo has a branch.

## Pins

People-post libraries each repo pins today, and after the shape (pp-specs, test vectors only, left out):

| Repo | Today | After | Change |
|---|---|---|---|
| pp-cpp-mesh-types | — | common | new |
| pp-cpp-amp | common, crypto | common, crypto | — |
| pp-cpp-mesh | common, crypto, amp | common, crypto, amp, mesh-types | +1 |
| pp-cpp-core | common, crypto, amp, mesh | common, crypto, mesh-types | −1 |
| pp-cpp-comms | common, crypto, amp, mesh, core, ui | common, crypto, mesh, mesh-types, core, ui | ±0 (Amp comes through the mesh) |
| pp-ledger | common, crypto, amp, core (card, apps only) | the same | — |
| pp-node | common, crypto, amp, mesh, core, ledger | + mesh-types | +1 |
| pp-dude | common, crypto, amp, mesh, core, comms, node, ui, ledger | + mesh-types | +1 |

A change to these types then moves mesh-types and the five repos that pin it; pp-ledger, pp-cpp-amp and pp-cpp-crypto never
see it. Under option B the same change moves pp-cpp-common, which all eight pin.

## Work order, bottom up

Each step finishes its repo (a tag) before the next starts; "bumps" are the pins that step moves. Steps 1–8 are
source-compatible for everyone above; only step 9 removes anything.

| Step | Repo | Work | Tag | Bumps |
|---|---|---|---|---|
| 1 | pp-cpp-common | `PublicAddress` moves in | minor | none yet (taken at each consumer's own step) |
| 2 | pp-cpp-mesh-types | All of `pp_mesh_types` from pp-cpp-mesh v11.0.0, unchanged; headers stay `mesh/types/…`, names `pp::mesh::`; `PublicAddress.h` forwards to common's | v1.0.0 | common (v1.8.0) |
| 3 | pp-cpp-amp | #63 steps 1–4: mark the surface; the missing methods (`RemoteIdentity`, `BindChannel` on a handle, `ChannelState`, admission, counts, disclosure); one coded result; the budgets (v7.1.0). 3e, found at step 4: the port, the driver and the missing verbs above (v7.2.0) | v7.x | common |
| 4 | pp-cpp-mesh | Links mesh-types (drops its own `mesh/types`); the protocol port; the host methods #30 lists plus those core and pp-node need (`RegisterEndpoint`, the wire version, what `NodeBootstrap`, `LedgerRole` and `RelayService` read); role presets; moves itself off Amp's escapes | v11.x | common, amp, mesh-types |
| 5 | pp-cpp-core | Node services removed (pp-node takes them at step 7); `people_peers` links mesh-types; `PublicAddress` from common; the Amp and mesh pins dropped | major (v3.0.0) | common, mesh-types (−amp, −mesh) |
| 6 | pp-ledger | `AmpHost` becomes the port: hosted (what the host hands over — a port, the lane, dial registration, a count — settled in its design) or its own Amp node; off `Links()` / `WithLiveLink` / `FindLink`; how its RPC uses channels (one per request meets the serving node's open budget) | lib major | amp |
| 7 | pp-node (library and app) | One pin move: core v3 with the node services moved in (`pp::node`, on the host methods), mesh v11.x, the ledger's library v2; `LedgerRole` hands over what step 6 defined; `NodeMetrics` reads the operator snapshot; `main`, `RelayService` and the probes onto the host methods | lib minor | all, once |
| 8 | pp-cpp-comms, then pp-dude | Onto the port and the host methods (`LiveLinkCoordinator`, `ConversationsHub`, `CallMediaPlane`, `ProductMesh`, `SessionMesh`, the probe harness); each bumps its pins once | minors | all, once each |
| 9 | the majors | Amp v8 removes its escapes, then mesh v12 removes its pointers; the consumers, already off them since step 8, bump once each, bottom up | majors | amp, then mesh |

**Lower layers first, pp-node once** (Hongwei, 2026-12-09): core and pp-ledger, both below pp-node, finish before it,
so pp-node moves its pins once instead of twice. No copy step: core removes the node services, and pp-node takes them
in the PR that moves it to core v3 (pp-node leads pin moves; pp-dude follows at its library tag). Until their own
steps pp-node and pp-dude stay on core v2.6.0, so every set in between builds. One step may go back down: if step 6
finds a hosted ledger needs a mesh host method (Amp's port handed over), the mesh gets it as a minor before step 7.

## What the review found

From each repo's `main` on 2026-12-08 (grep), the inputs each step must cover:

- **Amp's escapes** (`Links()`, `WithLiveLink`, `FindLink`, `PeerLink*`, `Mux()`) outside Amp and the mesh: pp-ledger
  about 70 (`AmpLedgerServer`, `AmpLedgerTransport`, `LedgerAmpRuntime`, tests; the installed header
  `include/ledger/network/AmpHost.h`), pp-cpp-comms (`LiveLinkCoordinator` 52 — the "pp-dude live link coordinator" of
  #63 now lives here; `MeshDeliveryOrchestrator`, `PeerAccess`, `AmpDirectChatTransport`, tests), pp-node (probe and
  load tools, `NodeMetrics`, `ledger_role_test`), pp-dude (the call probe harness, about 38; two wiring tests),
  pp-cpp-core (`NodeMeshServices`: `Links().RegisterEndpoint`, `Links().SetAdvertisedNodeInfo` — both already on
  `MeshRuntime`, so this can move today).
- **The mesh host's pointers** (`Amp()`, `AmpDht()`, `AmpDirectory()`, the relay servers, `CircuitDeps()`,
  `Reachability()`): pp-dude (`ProductMesh`, `SessionMesh`, tests), pp-cpp-comms (`CallMediaPlane`, `CallStack`,
  `CallDirectPath`, `MessagingShellPorts`, `ConversationsHub` — #30 placed the last in pp-dude), pp-cpp-core
  (`NodeMeshServices`, 13), pp-node (`main`, `NodeMetrics`, `NodeBootstrap`, `LedgerRole`, `RelayService`).
- **A library on the node's runtime:** pp-node's ledger role passes pp-ledger `&mesh.Amp()->Runtime()`
  (`LedgerRole.cpp`); neither proposal said what replaces it once `Amp()` goes (decision 1 above).
- **Core and mesh disagreed:** #39 step 5 waited for register-endpoint and the wire version from the mesh host; #30's
  list had neither (step 4 above adds them).
- **Behaviour in a minor:** #63 step 4 turns the budgets and refusals on in `AmpStack::Create`; its direct callers
  outside the mesh (pp-ledger's standalone runtime, pp-node's tools, pp-dude's call probe) change behaviour on a minor
  bump (decision 5 above).
- **Released apps:** the attack budgets (A-ADV-01, "required for production UDP") would land in Amp v7 while the
  release branches run v6.1.0 (rules: maintenance branches).

## Decided at step 4: what Amp opens, and where the gaps are fixed

(Hongwei, 2026-12-09.) **No user of Amp needs a mux, a `PeerLink` or the `Endpoint`** — the mesh included: each use
of one is a verb missing on one of Amp's six things (node, driver, dial, channel, snapshot, budgets), and the mesh's
relays, Amp's most demanding user, are the proof the surface is complete. Amp knows links and addresses; the mesh knows
peers and paths. A survey of the mesh's own uses of Amp's escapes (2026-12-09) sorted them:

- **Already possible on v7.1 (fixed in the mesh):** binding a session on a link's mux (`BindChannel` by handle;
  protocol handlers already get the handle), learning why an open failed (`AwaitChannelOpen`'s code), finding a link
  for its peer id, endpoint or channel state (snapshots, `GetChannelState`), peer-connected listeners (link events),
  the reachability engine's `PeerLinkManager*` (the node), and the host's accept, listen, admission, counts,
  disclosure and stats calls.
- **Missing verbs (fixed in Amp, v7.2.0 — step 3e):** open on a given link; change a bound channel's policy (the
  relay's near leg, after it reads the request); a peer's connected links (a snapshot list); `VerifyLink`; a split of
  "refused" into "refused, no handler"; `AwaitChannelOpen` **resets the channel when its deadline passes** (nobody
  should leave a half-open channel behind); **the driver moves into Amp** — the mesh's pump thread (idle wait on the
  socket, wake, the driver claim) becomes Amp's driver, which pp-ledger's standalone node uses too; the socket heals
  itself (or with `NotifyNetworkChanged`) instead of the host reopening it; an RTT observer and `NowMs()` on the node;
  the accepted-association cap derived from `max_links` / `max_pending_inbound` (the host stops setting it);
  `PeerLinkManager::Err` lifted into the supported `link/Types.h` (an alias now, the only name at v8).
- **The mesh's own pointers** (`Amp()`, `AmpDht()`, the relay servers, `Reachability()`) become host methods and
  snapshots (step 4b); `LedgerRole`'s `&Amp()->Runtime()` becomes Amp's port.

### The mesh's own lab (decided at step 4, Hongwei 2026-12-09)

pp-cpp-mesh owns reach, punch and relay, so it checks them on real network shapes itself, not a release later through
pp-node's hard lab or pp-dude's app lab. **A lab node** (`tools/lab`, built with `PP_MESH_BUILD_LAB`): a `MeshHost`
from a JSON config that reaches a peer and says how (direct, punched, relayed), echoes on a test protocol and reports
the operator snapshot, as JSON lines. **One privileged container** builds the topology from network namespaces (a
namespace per peer; router namespaces doing NAT with nftables — cone, symmetric, CGNAT; `tc netem` for loss and
jitter), the same image locally (Docker) and in CI. **First scenarios:** L1 same LAN → direct; L2 cone NAT → punched;
L3 symmetric NAT or no route → relayed; L4 relayed, then the direct path opens → open channels stay, new ones go direct;
L5 CGNAT; L6 L3 under loss and jitter. **The lab should be green to tag the mesh** — soft-required, as pp-dude's: it
runs **nightly** on main (a failing scenario opens an issue labelled `lab-nightly`), not on pull requests, and by hand
for a change to reach, punch, relay or the host (Hongwei, 2026-12-09). pp-node's hard lab keeps packaged binaries and
product flows. **Its first find:** a punch through two Linux NATs made a usable link 5 times in 10 — the NAT that saw
the peer's first datagram gave its own side another port. Fixed with NAT primers (a low-TTL datagram that opens this
side's NAT and dies before the peer's) and a hold before the burst: 20 in 20 (pp-cpp-amp v7.3.0, pp-cpp-mesh#35).

### By key and by handle (Hongwei 2026-12-09)

Amp's port opens both ways, and both stay. **By key** (a dial key or a PeerId) is the normal way: "this protocol to
that peer, on its best link now" — no handle to track, and reconnects, network changes and a relayed link's upgrade
to direct happen under the caller; the mesh's port opens this way. Its cost is that "best" must be a written rule:
the port's is a direct link over a relayed one (v7.5, found by the lab's L4). **By handle** is the narrow exception:
"on exactly this link, or LinkGone" — for callers whose correctness is the path (the circuit relay's target link, an
answer on the inbound path, comparing paths, a media path policy holding a call on its path); the caller owns the
link's lifetime. **At v8, one rule:** `OpenChannel` still takes the key's own link first (#235); it takes the port's
rule, so "by key" means one thing across Amp.

### The role presets (decided at step 4d, Hongwei 2026-12-09)

The mesh's host names its role — phone, desktop or serving node (a host serving others is a serving node whatever
it says) — and the role sets the link table and turns on Amp's budgets, which Amp v7.x leaves off
(people-post/pp-cpp-mesh#41):

| | Phone | Desktop | Serving node |
|---|---|---|---|
| links / pending handshakes | 48 / 16 | 48 / 16 | 16384 (`capacity.links`) / 128 |
| datagrams naming no association, per source a second | 32 | 64 | 256 |
| sources counted a window | 4096 | 4096 | 16384 |
| plain datagrams per association before keys | 256 | 256 | 256 |
| channel opens per peer a second | 32 | 64 | 2048 (v11.2, step 6; 128 in v11.1) |
| a peer's rekeys answered at most every | 10 s | 10 s | 10 s |

A serving node's per-source budget is generous because one carrier CGNAT address fronts many phones, which redial
together after a blip; its open budget, because a relay in front of many clients opens a circuit's channel each.
Per association was proposed at 64 and agreed; the tests showed it too small: Amp seals only once the whole
handshake is done, so an honest handshake's plain datagrams grow with the RTT (64 enough at 100 ms, 128 at 2 s) —
256 for every role (pp-cpp-amp#84 corrects Amp's note).

## Decided at step 6: what a hosted ledger is handed (Hongwei, 2026-12-09)

pp-ledger already needs nothing outside Amp's supported surface: its serve becomes a port's `Serve`, its policy change
before a reply `ChannelSession::SetPolicy`, its opens a port's `Open` by dial key, and its timers, posts,
`RegisterEndpoint`, `NowMs`, `CountLinks` and endpoint stats are `AmpRuntime`'s own verbs. The question was what a
hosted library may touch — the driver, admission, advertising and listen addresses are the host's (decision 1).

1. **An Amp guest view.** `AmpGuest` (pp-cpp-amp v7.6): what a library hosted on another's Amp node uses — ports, the
   lane (posts, timers, the executor), `NowMs`, `RegisterEndpoint`, counts and snapshots — and not the driver,
   advertising, listen addresses, the refuse-unhandled switch or stopping. `AmpRuntime::Guest()` makes one; the mesh
   hands one out (`MeshHost::AmpGuest()`, v11.2, kept at v12). pp-ledger's library v2 runs on a guest both ways:
   hosted, the one it is handed; standalone, its own node's, after doing the host's part itself. Rejected: the mesh
   handing out each piece (Amp's lane verbs spread over the mesh's API); `AmpRuntime&` (breaks decision 1).
2. **One channel per request stays**, and the serving node's open budget rises to 2048 per peer a second (mesh
   v11.2): no wire change for deployed ledger nodes, the ledger's own lanes bound what a peer has in flight, and
   honest traffic measured ~125 a second per identity while a relay forwards thousands a second to its beacon.
   Rejected: a long-lived channel per peer with request ids (a new wire protocol, both served for a while).

The order: Amp v7.6, mesh v11.2, pp-ledger's library v2.0.0, then pp-node (step 7).

## Decided at step 8: a call's paths belong to the mesh (Hongwei, 2026-12-09)

What step 8's survey found missing was logic sitting too high, not verbs. Every path change of a call is two halves
today: comms' `CallDirectPath` asks the mesh's reach for a link of a kind, then tells comms' `LiveLinkCoordinator`
(~2800 lines) to move the call onto it — which it does by reaching into Amp's links and muxes.

1. **The mesh's live paths.** A service on the io lane owns the mechanics: a call's path table (active, candidate,
   retiring, standby), opening control and media on a reached link, make-before-break migration, heartbeats,
   silence, failover, quiet rebind, the reconnect window (its length a parameter), de-dupe across paths, noticing a
   direct link. One path set per call: `Open(spec, within)`, `AddStandby`, `MigrateTo`, `SetAutoUpgrade`, `Send` /
   `SendControl`, `State` / `Counters`, `Close(say_bye)`; events for control, media, path changed (its kind), path
   lost, paths gone, direct available; inbound through `Serve`. A `PathSpec` is the reach request plus `relay_only`.
   comms keeps the call (hello, bye, glare, busy, PB-018), media keys and sealing, and the path policy as `PathSpec`
   choices (standby, re-anchor, escalate to relay, upgrade).
2. **No wire change.** The path messages (`migrate`, `path_add`, `path_release`, `hb`) keep their JSON on the call's
   control channel; the mesh handles those and passes the rest up; comms says whether this side offered the call
   (the migration glare tiebreak).
3. **Relay-only holds everywhere.** A quiet rebind today can land a relay-only call on a direct link
   (`LiveLinkCoordinator.cpp:1497–1507`); the mesh's paths honour `relay_only` on every path they take.
4. **Amp applies a class's policy on a port** (v7.7): control and media share `/pp/realtime/1.0.0`, told apart by
   the channel class the open carries; `Port(id, policies by class)` binds each inbound with its class's policy and
   refuses a class it has none for; `PortChannel` carries the class; `Open` takes one. `MeshPort` opens on a link
   with a class and says the link's kind.
5. **What the product's mesh wiring needed was reach and setup:** a peer's addresses before an invite → the mesh's
   reach and `Warm` look in the DHT themselves; candidate relays and hops → `DhtNodes()`; the directory cache →
   `ListDirectoryNodes()`; the node role's directory list → `SetDirectoryNodesProvider`; the lane's turn budget →
   the role presets (10 ms for every role, as pp-dude sets now — its desktop node role is a serving node); the
   slow-turn log → `AddSlowTurnObserver(threshold, cb)`.
6. **Presets are defaults; configuration tunes them** (Hongwei, 2026-12-09). `MeshHostConfig::tuning` (`MeshTuning`,
   v11.3) overrides any preset value field by field (unset keeps the role's, 0 turns a limit off); Amp validates the
   result and a bad one fails the start; the operator snapshot says the effective limits. pp-node exposes them in its
   config at its next pin move; pp-dude keeps them in product config, per platform. A wrong budget is a config
   change, not a mesh release.

The order: Amp v7.7; mesh v11.3 (the host methods, `MeshPort` by link and class, the turn budget); mesh v11.4 (the
live paths, with `LiveLinkCoordinator`'s mechanics tests, ~40, and lab L5: a relayed call upgrading while media
flows); comms (pins, its own mesh and Amp modules, a thin call layer on the live paths, `CallMediaPlane`,
`ConversationsHub`, the status bar); pp-dude (pins, `hosting`, the role, `ProductMesh`, `SessionMesh`, the probe, the
wiring tests, `NODE_METRICS.md`). The audio freeze was not a constraint here (lifted 2026-12-12).

## Decided at step 9: the majors' order (Hongwei, 2026-12-09)

The survey (every repo's main after step 8): outside Amp every production use of an escape has a supported
replacement; the work is Amp's own headers, the tests (the mesh's ~320 escape lines), and the transports on the
mesh's `IChatPeerLinks` (~3,800 lines in comms, pp-dude, pp-node). The order, each set in between building:

1. **Amp v7.8** (additive): the supported types still in internal headers move out (`MshIdentity`, `ByteVector`,
   `MuxTuning` / `OpenBudget`, `ConnectionStats`, the handler types); supported signatures take `LinkErr` / `LinkCb`;
   small reads (a snapshot by link handle, the keepalive tier, the local capability, `IsReachable` /
   `PreferredMultiaddr` on the guest); a test-only fault hook.
2. **Mesh v11.6** (additive; two PRs, one tag): off Amp's escapes (the circuit relay's fallback, forward
   declarations, the harnesses, 25 test files, the old open and send forms); the v12 gaps (host methods for
   `PublishLinkState` and a DHT lookup returning the record, probe verbs in a testing header, `MeshPort` answering
   with the link's kind on every open, mesh-owned error and callback types for `IDialRegistry`, and three reach
   modes the transports rely on — existing-link-only opens (the disclosure gate), dial-only (no punch or circuit),
   open by a dial-key alias — as `PeerReachRequest` modes, so behaviour does not change).
3. **pp-ledger lib-v2.1** (Amp v7.8; its `PortOpenErr` cleanup).
4. **comms v0.4** (two PRs, delivery and messaging): the transports, `PeerAccess` and the hub onto `MeshPort`, the
   guest and host methods; tests off Amp's escapes.
5. **pp-node lib-v1.7**: `RelayEndpoint` on `MeshPort::Serve`; the lab's DHT lookup on the host method.
6. **pp-dude**: broadcast's transports onto `MeshPort`; `ProductMesh` on the publish host method; the probe on
   `AmpRuntime` and the testing header.
7. **Amp v8.0**: the escapes and the `MeshRuntime` name go; the runtime, stack and driver behind a pimpl; internal
   headers out of the install; `OpenChannel` takes the port's link rule; budgets on by default; and the old forms
   `HOST_API` marks (`EnqueueOutbound` returning a bool, the `WhenChannelOpen` bool forms, the `const char*` closed
   callback) go too — consumers break once.
8. **Mesh v12.0**: its pointers private (a non-installed internal header for the mesh's own code); `IChatPeerLinks`
   and `ChatDeps` internal, not deleted (the mesh's reach is built on them); `AttachAmpStack` to testing; the
   leftovers go.
9. **Consumers bump once**, bottom up: pp-ledger, comms, pp-node `lib-v2.0` (a library major: `RelayEndpoint` drops
   its `MeshChatDeps` form), pp-dude.

Amp's deferred lab scenarios (A1, A2, A4, A6, A7) slot beside step 1: they test, change no API.

**Amended the same day (Hongwei): a hard cut.** Every consumer is ours and pins exact tags, and all move now, one
after the other — so the additive releases (Amp v7.8, mesh v11.6, pp-ledger lib-v2.1, pp-node lib-v1.7) and their
compatibility shims buy nothing. Instead: **Amp v8.0** (v7.8's moves plus the removals), **mesh v12.0** on it (off
Amp's escapes, the v12 gaps, the removals), then each consumer once — pp-ledger, comms, pp-node `lib-v2.0`, pp-dude —
its migration and its pin bump in one PR. The cost: a lock-step chain (the app takes no mesh change until the chain
lands; kept short) and comms' transports moving in the same PR as its major bump (reviewable commits, the three reach
modes keep behaviour, the app lab before merge).

**Cleaner while it breaks anyway** (Hongwei, 2026-12-09): `MeshPort` keeps one extra reach mode, existing-link-only
(the disclosure gate); chat and the relay transports take the mesh's full reach (a peer behind a NAT now reached by
punch or circuit), and open by PeerId only (comms resolves account IDs first). The role is explicit: `host_*` no
longer forces a serving node, and Start refuses a contradiction. One `MeshLimits` (the link table, Amp's budgets, the
turn budget, the live paths' timers) is both preset and override. The live paths name no product protocol (comms
passes its own). The empty `io_pump` legacy and `AmpParkUntil` go. The four `host_*` flags become one services set.
"pp-browser" becomes "pp-dude" in the libraries' comments. Later, not in this cut: deleting `IChatPeerLinks` (it stays
internal to the mesh).

**The wire stays** (Hongwei, 2026-12-09): the cut may break APIs, configs and behaviour, never the wire with the
released pp-dude (`release/app-1.1`) and pp-node (`release/10.1`) — protocol ids, channel classes and policies,
message formats, wire and handshake versions, the refusals a released peer reads. A mixed-version interop (the new
builds against a released pp-node image and a peer built from `release/app-1.1`) runs before the chain lands.
`MeshLimits` moves to pp-cpp-mesh-types v2.0 (`capacity.links` leaves it), so pp-cpp-core v4.0 carries `mesh.limits`
in config; an old `mesh.capacity.links` (and pp-node's `PP_NODE_CAPACITY_LINKS`) is read with a deprecation warning,
never written, so deployed nodes keep starting. The landing order: Amp v8, mesh-types v2, core v4, mesh v12,
pp-ledger, comms, pp-node `lib-v2.0`, pp-dude.

## Open, decided at their steps

- **A pp-node behind a NAT as a hop** (Hongwei considering, 2026-12-09): to be reachable and serve as a hop from
  behind a home NAT (the Pi), a node would run the mesh's reach layer (`MeshConnectivity` with a hop policy: parking
  on relays, reachability) — a feature of its own, the operator's choice. Today pp-node runs none: its relay endpoint
  only answers, on Amp's port from the guest view; the DHT and directory publishing are `MeshHost`'s.

- **Which old majors get maintenance branches**, and whether the attack budgets get an Amp v6.x for the release
  branches.
- **Whether steps 3 and 4 also align each library's CI pins** to the apps' set (pp-cpp-common v1.7.1), or that waits
  for the published tested set.
