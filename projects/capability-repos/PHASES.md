# Capability repos — phases

Ordering only; status lives in [CURRENT_STATE.md](CURRENT_STATE.md). Design: [DESIGN.md](DESIGN.md).

## P0 — Measure and gate

- [x] `scripts/check/check_capability_edges.py`: groups `src/` by capability ([DESIGN § Capabilities in the
      tree](DESIGN.md#capabilities-in-the-tree)), counts `#include` edges between groups (tests included), and
      fails on any edge against the order unless `capability_edges_allowlist.txt` holds it with exactly that
      count; fails on a directory under `lib/`, `domain/` or `feature/` no capability owns.
- [x] In CI's lint job beside the other `scripts/check/` guards.

## P1 — Cut the back edges (in-repo)

One PR per edge, lowering its allowlist line ([DESIGN § Edges against the order](DESIGN.md#edges-against-the-order)):

- [x] Misplaced tests first: calls logic tests under `feature/conversations/tests` → `lib/calls/tests`;
      `common/chat` and `common/ui` tests under `common/tests` → `common/chat/tests`, `common/ui/tests` (14 sites).
- [x] people → messaging (21): lib peers follow the capability order (CR013); cards and key stores down
      into `lib/people`, people + thread compositions up into messaging
- [x] net → messaging (10): the relay's message client and the relay / peer ports are messaging's
      (`lib/messaging/RelayClients.h`, `HttpRelayClient`, `RelayMessageSignPayload`, mocks in
      `lib/messaging/testing`); net keeps the relay API header and its own clients
- [x] base → messaging (2): the relay poll's cadences into `BackgroundSyncScheduler.h`; `ContextBudget` (a
      `Config` section) to the common root
- [x] people → net (5): `DirectoryShadowCache` on mesh's `IDirectoryClient`; profile icons (`ProfileIconFetch`,
      `ProfileIconClient`) into `lib/net`; the peers tests on fake directories
- [x] messaging → app (5): messaging's AI tools (`MessagingTools`) and their tests into `feature/product`;
      the chats list's preview prose a `ChatPresenter` port the GUI fills with AI's parser (CR007);
      `kGroupMemberLimit` into `MessagingLimits.h`; an unused `lib/ui` include dropped
- [x] node → messaging, node → calls, messaging → calls, calls → broadcast: the product's L4 protocol ids and
      `ProductMeshProtocols()` into the base (`common/ProtocolIds.h`); the people-picker ports into
      `feature/product`; an unused broadcast include out of calls
- [x] messaging → node (3): the mesh leaves the conversations hub — `ProductMesh` (`feature/product`) owns
      the `MeshHost` and gives it the role (`domain/node`); the hub borrows it through `HubMeshOwner`.
      `MeshExecutors` into pp-cpp-mesh's `mesh/types/` (v3.0.0), so `AppRuntimeMeshExecutors` is
      `foundation/runtime`'s

## P2 — Thin the base (in-repo, then pp-cpp-common / pp-cpp-crypto)

- [x] Gated (CR015 – CR017): `foundation/data`, `foundation/platform`, `foundation/i18n` are the group
      **product**, only the apps (`app`, `node_app`) may use it; the gate counts CMake links too. Baseline
      68 include / 14 link sites (`capability_edges_allowlist.txt`). Pricing DTOs into `lib/pricing` (17 sites);
      stale links dropped (conversations → calls / media, calls → broadcast, delivery tests → node,
      content → data).
- [x] Capabilities stop reading `foundation/data` (`Config`, `UserPreferences`, `MeshRole`) and
      `foundation/platform`: the app passes values and ports in (`HubSettings`, `HubMeshOwner`,
      `AttachmentPlatform`, the push registrar port, `MeshRoleOf`). People and node done (the config slices
      `MeshConfig` and `ServiceEndpoints`, `SchemaVersion`, `DialWorthyMultiaddrs` and the secure-blob port into
      `common/`; the OS store in `foundation/platform`, handed in by the app); net has `CurlSsl` left.
- [x] The hub's shell thins (CR018): mesh glue, the neutral mesh objects and the seed reservation into
      `ProductMesh`; backend clients a delivery-level set handed in.
- [x] Delivery below messaging and realtime (CR020): the gate maps delivery and pricing; calls and broadcast
      no longer include or link messaging.
- [x] `Tr()` out of capability code: text by key through `common/Localized.h`, the app's catalogs answer.
- [x] Codes where they pay: call history rows (`CallSummaryRow::Outcome`). Stored previews and call statuses stay on
      keys through the port (CR015's note).
- [x] Runtime core into pp-cpp-common v1.3.0 ([DESIGN § Runtime](DESIGN.md#runtime-core--pp-cpp-common)):
      registered owners instead of `OwnerThreadId::MediaSessions`, no product version defines.
- [x] The crypto pp-browser adds: generic pieces into pp-cpp-crypto v1.1.0 (base64url, BLAKE2b-256, `ReplayWindow`;
      `CryptoUtil` now names pp-cpp-crypto's); pp-browser's message formats into delivery (`lib/delivery`:
      session keys, AAD, PSK bundles / fingerprints, `key_init`, the PSK store port, the attachment cipher;
      `MediaKeyWrap` into `lib/calls`). pp-cpp-crypto keeps its rule: no product wire formats.

## P3 — Capability targets (in-repo)

- [x] Each capability builds as its own CMake target set and links only what is below it — its folder's targets
      (CR022), whose link closures hold nothing above them.
- [ ] The namespace and include-path scheme for capabilities ([DESIGN § Open questions](DESIGN.md#open-questions)),
      renamed in-repo. **Deferred, still open:** CR023 put namespaces and an `include/` split off until an actual repo
      split, and the first one, pp-cpp-core (2026-11-28), kept `pbr::` and the include paths the folders mirror (CR022).
- [x] Capability folders (CR022), one change each, in the order: people, net, social, delivery,
      pricing, messaging, calls, broadcast, node. Each: `git mv` into `capabilities/<name>/src/`,
      its `CMakeLists.txt` with the CTest label, a changes-filter output and its `-LE` skip in `build.yml`.

- [x] Calls repo-ready (CR023): [x] owns its tests, [x] `media` split, [x] base folder, [x] standalone build + CI
      (`capabilities/CMakeLists.txt`, the `capabilities` job), [x] host contract + README (`capabilities/calls/README.md`,
      media's `MediaHost`).
- [x] Ideas in capabilities, the database in the app (CR024): [x] delivery's ports and in-memory stores,
      [x] messaging's store ports and in-memory stores (contract-tested against SQLite),
      [x] `src/lib/storage` with the SQLite stores and the profile database, [x] calls' stores,
      [x] people's and social's stores (peer cards, posts, content's object index).

## Contracts repo (CR010; after release 1, CR025 step 2)

- [x] Decided where docs live (CR025) and did step 1: the map, `projects/_archive/`, library projects in their
      libraries, a `docs/` per capability folder.
- [x] Create pp-specs (public, 2026-11-27) with every `*_vectors.json`, imported byte for byte with a sha256 manifest and
      tagged (`v1.0.0`); pp-browser reads them at that pin and its copies are gone. pp-cpp-core, pp-cpp-common, -crypto,
      -mesh and pp-ledger-apps read them at a pin too; the relay keeps its copies held to a pp-specs tag.
- [ ] Move the shared contracts and the cross-repo programs (this project included) to pp-specs, with stubs. Open;
      new cross-repo work starts there (node-relay's relay protocol, the node-services program).
- [ ] Specs and golden vectors for formats with more than one implementation (posts, the account locker, the
      KEM binding) in their own repo; pp-browser and the TS services (app-posts, app-static-api) pin it and
      test against it instead of copied vectors. **Partly:** the vectors are in pp-specs (`post_vectors.json`,
      `account_locker_vectors.json`, `kem_binding_vectors.json`); the specs move with the item above; app-posts does
      not pin pp-specs yet.

## P4 — The capability repos (when a second app needs them, CR005 / CR027)

On demand, not on a schedule. Before it (CR012):

- [x] One pin list per app (`cmake/PpPins.cmake`) and a sibling-build mode (`-DPP_SIBLINGS_DIR=..`, HEAD checked against
      the pin).
- [x] One home for vendored deps in pp-browser: `third_party/` with its manifest (`UPSTREAM.json`).
- [x] The shared home across repos, when a second repo builds the same vendored code: pp-cpp-core holds what both apps
      build (curl, zlib, googletest; P4's plan, 2026-11-27); pp-browser's `third_party/` keeps what only it builds.

- [x] pp-node repo-ready in place (CR028): its own config type (`NodeConfig`, #809); `capabilities/product` (the headless
      product base both apps use), pp-node's own loader and its folder `apps/node/`, a standalone pp-node build with its
      CI job (#811).
- [x] The ledger role leaves `node` for its own capability, `ledger` (#812), so pp-cpp-core needs no pp-ledger; Asio gone
      for plain sockets in the base (#814).
- [x] **pp-cpp-core** (people-post, public, 2026-11-28): base, the shared product base, people, net, node, with their
      history, gate, contracts and tests; reviewers as pp-browser's (Hongwei, Kenneth, Leo). pp-browser pins it
      (`cmake/PpCore.cmake`) and dropped its copies, their cmake helpers and the vendored curl, zlib and googletest (#813,
      #818; v0.1.3 in #822); its own capabilities' table for the standalone builds is `cmake/PpBrowserCapabilities.cmake`.
- [x] The second app: pp-ledger-apps' operator app takes the relay certificate code (net's, with `RelayId` from base) from
      pp-cpp-core v0.1.3, read against pp-specs' vectors (its op1, OP008; pp-ledger-apps #31, #32). Not pp-cpp-crypto,
      which keeps product wire formats in the apps (CR021).
- [x] The **pp-node** repo (2026-11-28, before NR3's second half, which is built there now): pp-node as its own app, with
      both its builds (`pp-node` and [node-relay](https://github.com/people-post/pp-node/tree/main/projects/node-relay)'s `pp-node-plus`) and the add-ons, `relay`
      first, pinning pp-cpp-core for people, net and node; with `packaging/pp-node`, `release-pp-node.yml`, the N-* smokes,
      the hard lab and `pp_node_closure.sh`. pp-browser builds pp-node from its pin (#831), its labs use the pinned
      packaging and node scripts (#832), pp-node's docs are its own (#835). Its versions are plain `vX.Y.Z`, continuing
      pp-browser's `pp-node/v10` line, on `release/X.Y`; pp-browser pins `vX.Y.Z-dev.N` tags on its main.
- [ ] pp-node's first release (`v10.1.0-rc.1` on `release/10.1`), after its release settings.
- [ ] **pp-cpp-comms, its preparation** ([CR030](DECISIONS.md#cr030--pp-cpp-comms-what-to-do-before-the-cut), proposed):
  - [x] Payment promises and the provider receipt's client side to pp-cpp-core (v2.5.0, v2.6.0; #961).
  - [x] 1, cleanups: messaging's storage leaks, stale comments, dead ties (#963).
  - [x] 2, each library's text keys declared and checked (#963).
  - [x] 3, `modules/<name>/` in `pp::<name>`: the records plane (content, delivery, pricing, conversation, account,
        messaging; #963); the realtime plane (media, live, calls; in review: `refactor/comms-realtime`).
  - [x] 3a, the interface: each module's `interface.txt`, checked in lint; app tests through the modules' test kits
        and conformance suites; the allowlist empty (#964; media, live and calls in `refactor/comms-realtime`).
  - [ ] 4, privacy policies, each decided first (the lane key and the chat tier before the rest).
  - [x] 5, the cut: all nine modules; the live-session work waits for it (Hongwei, 2026-12-06).
        [pp-cpp-comms](https://github.com/people-post/pp-cpp-comms) created 2026-12-06 (public, with the modules'
        history); the realtime plane's projects and CALLS.md moved there (#968); pp-dude pins its v0.1.0 and its
        `modules/` is gone (in review: `refactor/pin-comms`).

## P5 — Layers (CR029)

The two-axis model ([CR029](DECISIONS.md#cr029--two-axes-audience-layers-and-planes-below-thin-products); #837, #838,
2026-11-28) mapped onto the code, one move at a time, each in pp-browser (CR004). What each capability holds now: its
`capabilities/<name>/docs/README.md`.

- [x] **Move 1, content on the records plane:** a `content` capability below delivery, messaging and posts; messaging
      no longer depends on social. Posts' media is not on it yet (social builds on the base and people only).
  - [x] 1a: the content store and the attachment cipher (#840).
  - [x] 1b: the file reference, sealing and relay-file transfer (#843).
- [x] **Move 2, the profile's session host is the app's** (done 2026-11-30), in the order 2b → 2c → 2a → 2d:
  - [x] 2b, delivery's runtime (`feature/delivery`): our relays out of the hub (#845), renamed `RelayAccess` (#848); the
        outbox, control lane, grants and relay inboxes in `DeliveryHost` (#847); reaching peers directly, `PeerAccess`,
        and the link state, `LinkStatus` (#849).
  - [x] 2c, the `account` capability: the account and contact workflows (#852); the account's registrations,
        `ProviderRegistrations`, with `RelayAccess` relays only (#857); our own account, `OwnAccount` (#861); the people
        we know, `KnownPeople` (#863).
  - [x] 2a, the session (`ProductStack`): the profile's stores (#864; `Shutdown` runs once, #865); the runtimes (#867);
        the lifecycle, messaging a participant (#870, which replaced #869); the mesh glue (#871, CR018 step 6).
  - [x] 2d, what was left (#874): the Brief LLM token's renewal is the session's (`BriefLlmTokenRenewal`); the mesh
        helpers only the app uses and the foreground's UDP socket check to `feature/product` (CR018 step 7); the session
        binds the profile's secrets (the DEK registrations stay at messaging's points: their order is load-bearing);
        messaging's API names no calls (wire names, stored data and texts unchanged); the reachability callback's race
        fixed.
- [x] **Move 3, the `conversation` capability** (above delivery and pricing, below messaging and calls). Its steps so
      far change no behaviour, wire or stored data.
  - [x] 3a, the thread model and its ports (`common/thread`; `InMemoryConversationStore`); delivery reaches the threads
        through its own `IMessageRows` and `IChatTargets` (#878).
  - [x] 3b, membership: the groups' lib (`lib/conversation`) and workflows (`feature/conversation`), sending through
        `IGroupMembershipMessaging`, which the hub fills (#881).
  - [x] 3c, thread-bound keys on `IThreadKeyState` and admission (`RelayGrantPeers`, `StrangerHold`) (#885, in review).
  - [x] 3d, the receive pipeline's split: its conversation steps (messaging's `RelayReceivePipeline`, the ingest
        classifier, the membership step). 3d-1: the ingest classifier (`E2eIngestClassifier`) moved from delivery. 3d-2:
        the steps the control lane and the chats share went down to delivery (`InboundSender`, `InboundCopy`). 3d-3:
        the membership step (`InboundMembership`, `MembershipOutcome`) and its follow-up
        (`FollowUpMembershipAfterIngest`) moved from messaging. 3d-4: the timeline step (`ThreadTimelineIngest`: the
        sync state, the replay windows, the classifier's run and the commits; the tail's rule `AdvanceContiguous` from
        messaging's chat sync) moved from messaging. 3d-5: the direct and group bodies (`ThreadReceivePipeline`, its
        outcome `ThreadReceiveOutcome`) moved from messaging, whose `RelayReceivePipeline` routes to it; messaging fills
        its two ports (`IInboundRowSteps`: `MessageRowSteps`; `IGroupCopyReader`: `GroupE2eCopyReader`).
  - [x] 3e, calls' thread resolution and peer-direct blob authorization; move 5 joined it. 3e-1: a live session's
        conversation reads (`LiveSessionConversation`: the thread it lands in, a group's members now and an account's
        standing in its session) moved from the app's call ports to the conversation. 3e-2: calls take their
        conversation through the conversation's port (`ILiveSessionConversation`), which the app fills with
        `LiveSessionConversation`; `CallDeliveryPorts` no longer resolves threads or reads groups; delivery's grant
        names a session; a group's session finds its thread as the group's messages do (`FindGroupThread`). 3e-3: a
        peer-direct request's chat (`PeerDirectRequestChat`: the blob request verified and the signer's thread found,
        the attachments we sent in it) moved from messaging's `ChatBlobResponder`, whose serving stays messaging's;
        history sync finds the requester's thread through it.
  - [x] Found in move 3's mapping: a peer-direct blob is served from our chat, not one the requester names (#876);
        a peer-direct request's sender is the account that signed it (the push gate's budget, history's addressing);
        a blob request no longer carries our local thread id (sent empty; dropped at the next auth version, Hongwei
        2026-11-30); a group member's device without the roster yet can add to a group call (V062 had read "no roster"
        as "a guest's device", against 51b358328).
  - [ ] Follow-ups: peer-direct blob serving reads only a chat's latest 10000 messages (`SentAttachmentInThread`, and
        `ChatBlobResponder`'s pending-blob keep list), so an older attachment is never served peer-direct (the
        requester falls back to the server) — it needs a lookup by content hash; the in-memory store's
        `FindGroupThread` scans the threads instead of taking the group's target first, as SQLite's does (tests only).
- [x] **Move 4, a live-sessions layer:** one session type with publishers and subscribers by role, out of calls;
      broadcast stops linking calls. As agreed (Hongwei, 2026-11-30; CR029 "Move 4, as agreed"): a `live` capability
      above media, below calls and broadcast, no conversation; one shared vocabulary and seat, each product's workflow
      on top (L001: no class hierarchy). No wire or stored-data change.
  - [x] 4a, the capability: the media session's shared parts from calls — `common/live` (`pp_live_common`: the
        leg's health and wire names, the relay stream id, the media sessions' owner) and `MediaKeyWrap`
        (`pp_lib_live`); broadcast links live, not calls (its edges to calls, the conversation and pricing: 0); the
        wire values pinned by tests (the relay stream id, the key wrap's AAD, the call frames' seal contexts).
  - [x] 4b, the media legs: `domain/transport` (`pp_domain_transport`: the Amp transport, the leg coordinator, the
        frames' seal contexts) and the direct leg's vocabulary, decisions and control codec (`LivePairSessionTypes`,
        `LivePairSessionLogic`, `LiveBundleLogic`, `LiveControlCodec`, to `lib/live`); the media legs link
        `pp_lib_live`, not `pp_lib_calls`, and build headless as the rest of live does (they named `pp_lib_calls`,
        which a headless configure does not define).
  - [x] 4c, the pure session logic to `lib/live`: the seat (`LiveMediaClaim`), mobility and the path policy
        (`LiveMobility`, `LivePathPolicy`, `LivePathMobility`), adaptation (`LiveAdaptation`), the planners'
        decisions (`LivePairPlanner`, `LivePairPathLogic`, `LiveRelayPlanner`, `LivePlannerSelectLogic`,
        `LiveTxOnlyEscalation`, `SeedParkOutcome`), the leg's errors and their words (`CallMediaError`,
        `CallMediaErrorText`; keys unchanged) and the hop's epoch key ring (`LiveKeyRing`, from `feature/calls`), with
        their tests; none of it used calls' vocabulary.
  - [x] 4d, the session's roles and its attach helper, one way: `LiveRole` (publisher, subscriber, both) and the
        seat a role asks a media relay for (`lib/live/LiveSession`: `MakeLiveRelaySeatRequest`; session id = auth,
        the product's rates unchanged, 0 in the direction the role does not use), made the mesh's request at a hop by
        `domain/transport`'s `ToMediaRelayAttachRequest` (lib/ may not include the mesh). Calls' group attach is a
        publisher and subscriber, a broadcaster a publisher, a viewer a subscriber; the workflow tests pin every field
        of each request, before and after (broadcast's feature links `pp_domain_transport`).
  - [ ] Follow-ups: the split of calls' hop and direct data paths (`CallHopPath`, `CallDirectPath`, about 8000 lines)
        behind new ports — its own design, not part of move 4: [live-sessions](https://github.com/people-post/pp-cpp-comms/blob/main/projects/live-sessions/README.md) (one
        live-session engine in live; accepted 2026-12-01, in progress there).
- [x] **Move 5, calls resolve their conversation through the conversation layer** (no wire change): with 3e
      (`ILiveSessionConversation`, `CallStackDeps::conversation`).
- [ ] **Move 6, a `publication` capability:** the author feed, announcements scoped to the account, audience replies;
      posts and broadcast on it. When posts need announcements.

Calls can leave once moves 2–5 are done.

## P6 — The network layers (CR031)

The shape, rules and pins: [NETWORK_LAYERS.md](NETWORK_LAYERS.md). Bottom up, one repo finished (a tag) before the
next; steps 1–8 are source-compatible, step 9 is the two majors.

- [x] **Step 1, pp-cpp-common:** `PublicAddress` (`common/net/PublicAddress.h`, `pp::common::net`), moved from
      pp-cpp-mesh with the same rules; every range tested at its edges — people-post/pp-cpp-common#39 and #40;
      **v1.8.0** (2026-12-08). Nothing above bumps for it until steps 4 and 6.
- [x] **Step 2, pp-cpp-mesh-types:** the repo ([created](https://github.com/people-post/pp-cpp-mesh-types) 2026-12-08,
      public) with all of `pp_mesh_types` from pp-cpp-mesh v11.0.0, unchanged (headers `mesh/types/…`, names
      `pp::mesh::`; `PublicAddress.h` forwards to common v1.8.0) — people-post/pp-cpp-mesh-types#1; **v1.0.0**
      (2026-12-08); its repo files (agent guide, CODEOWNERS, release notes) in #2; protected and set up as its siblings.
- [x] **Step 3, pp-cpp-amp:** pp-cpp-amp #63 steps 1–4 (the surface marked; `RemoteIdentity`, `BindChannel` on a
      handle, `ChannelState`, admission, counts, disclosure; one coded result; the budgets); v7.x. Four PRs, one tag
      (v7.1.0):
  - [x] 3a, the surface marked: `docs/HOST_API.md` (23 supported headers, 2 testing, 27 internal) —
        people-post/pp-cpp-amp#64
  - [x] 3b, the replacements on `MeshRuntime` (`BindChannel` / `GetChannelState` / `RemoteIdentity` by link handle;
        admission, counts, disclosure; `SetAcceptInbound`, `DatagramStats`) — people-post/pp-cpp-amp#65
  - [x] 3c, one coded result for open (`AwaitChannelOpen`), send (`ChannelSession::Send`) and end (`ChannelEnd`), a
        burst dial's code, and one `CodedFailure` (pp-cpp-common's; Amp's common pin v1.2.1 → v1.8.0) —
        people-post/pp-cpp-amp#66
  - [x] 3d, the budgets (A-ADV-01/05/07) in `PeerLinkConfig::budgets`, built but off by default until the mesh's
        role presets (step 4): strangers per source and per association before a handshake, a peer's opens, a
        peer's rekeys (held, not refused); `MeshRuntime::BudgetStats` — people-post/pp-cpp-amp#67
  - [x] v7.1.0: the version bump (people-post/pp-cpp-amp#68) and the tag, on its merge `1e0754e` (2026-12-09)
- [x] **Step 3e, pp-cpp-amp v7.2.0** (found at step 4, [NETWORK_LAYERS § Decided at step 4](NETWORK_LAYERS.md#decided-at-step-4-what-amp-opens-and-where-the-gaps-are-fixed)):
      Amp's port (a protocol on a link), the driver (the mesh's pump thread moves down), and the missing verbs the
      mesh's relays and host reach past the surface for; `HOST_API.md` first.
  - [x] The plan in `HOST_API.md` — people-post/pp-cpp-amp#69
  - [x] The verbs (open on a link, `SetPolicy`, `RefusedNoHandler`, reset on timeout, `LinksOfPeer`, `VerifyLink`,
        `NowMs`, the RTT observer, the accept cap, `LinkErr`) — people-post/pp-cpp-amp#70
  - [x] The driver (`AmpDriver`; the mesh's pump thread moves down) — people-post/pp-cpp-amp#71
  - [x] Amp's port (`ProtocolPort`: a protocol on a link; `PortOpenErr` sorts the dial's reasons into what a caller
        does; `CountOpenChannelsByProtocol`) — people-post/pp-cpp-amp#72
  - [x] v7.2.0: the bump (people-post/pp-cpp-amp#73) and the tag on its merge `a330f84` (2026-12-09; a timing test
        flaked on the shared Mac runner and passed on rerun; made robust in #74)
  - [x] v7.3.0 (found at step 4): the peer-connected listener (#75), NAT primers (#76), `MeshRuntime` → `AmpRuntime`
        (#77: the class keeps the old name until v8 so forward declarations build; `AmpRuntime` aliases it), burst
        options (#78); the bump #79, the tag on `7672ba5` (2026-12-09)
  - [x] v7.4.0 (found at step 4): `CheckSocket`, the UDP socket's health in Amp (#80); Amp's own lab — the shared
        machinery (namespaces, NATs, the runner, the nightly issues), A3 primers, A5 socket check (#81); the bump #82,
        the tag on `48903aa`. A1, A2, A4, A6, A7 after mesh v11.1.0
  - [x] v7.5.0 (found at 4c-4's lab, L4): Amp's port opens on a direct link over a relayed one under the key
        (people-post/pp-cpp-amp#83); the bump #85, the tag on `27405c8` (2026-12-09). Its TUNING note on a
        handshake's plain datagrams corrected in #84
- [x] **Step 4, pp-cpp-mesh:** links mesh-types and common's `PublicAddress`; the protocol port; the host methods
      (pp-cpp-mesh #30's, plus `RegisterEndpoint`, the wire version and what pp-node reads); role presets; off Amp's
      escapes itself; v11.x.
  - [x] 4a, the vocabulary from pp-cpp-mesh-types v1.0.0; pins pp-cpp-common v1.8.0, pp-cpp-amp v7.1.0 —
        people-post/pp-cpp-mesh#31
  - [x] 4b, the host methods (additive; no Amp change) — people-post/pp-cpp-mesh#32
  - [x] 4c, the mesh's port (reach, then Amp's) and the mesh off Amp's escapes (needs 3e): 4c-1 the pin (Amp v7.2.0)
        and the mechanical moves (people-post/pp-cpp-mesh#34); the punch fix and Amp v7.3.0 (#35); 4c-2 `AmpDriver`,
        the host and reachability on the runtime (#37); 4c-3 the relays and the DHT client on the new verbs (#38); the
        socket's health on Amp's `CheckSocket`, the lab on Amp's machinery (#39) — all merged. 4c-4 the mesh's port
        (`MeshPort`) and the `AmpRuntime` name (people-post/pp-cpp-mesh#40, on Amp v7.5.0) — merged. Left on
        Amp's internals after them: one circuit-relay fallback (`WithLiveLink` when the identity has no peer id) and the
        forward declarations of `MeshRuntime` — both go at v8/v12.
  - [ ] The mesh's lab ([NETWORK_LAYERS § The mesh's own lab](NETWORK_LAYERS.md#the-meshs-own-lab-decided-at-step-4-hongwei-2026-12-09)):
        the lab node (people-post/pp-cpp-mesh#33), the container, L1–L3 and a nightly run (#36), the machinery moved to
        Amp's lab (#39), L4 (the port: relayed, then direct; #40), then L5–L6; green to tag (soft, nightly). Its first find, the punch's NAT port race, fixed: pp-cpp-amp v7.3.0 + pp-cpp-mesh#35
  - [x] 4d, the role presets (phone, desktop, serving node): the link table and the budgets
        ([NETWORK_LAYERS § The role presets](NETWORK_LAYERS.md#the-role-presets-decided-at-step-4d-hongwei-2026-12-09);
        people-post/pp-cpp-mesh#41)
  - [x] v11.1.0: the bump (people-post/pp-cpp-mesh#42) and the tag on its merge `ef818be` (2026-12-09); lab L1–L4
        green on its tree
- [x] **Step 5, pp-cpp-core:** people-post/pp-cpp-core#40, tagged v3.0.0 on `460df41` (2026-12-09); node services removed (pp-node takes them at step 7), `people_peers` on mesh-types,
      `PublicAddress` from common, the Amp and mesh pins dropped; v3.0.0. (Reordered 2026-12-09, Hongwei: lower layers
      first, pp-node once — [NETWORK_LAYERS § Work order](NETWORK_LAYERS.md#work-order-bottom-up).)
- [x] **Step 6, pp-ledger:** `AmpHost` becomes the port (hosted, or its own Amp node); what a hosted ledger is handed
      (a port, the lane, dial registration, a count); how its RPC uses channels; pins Amp v7.5; off Amp's escapes; a
      library major. Designed and agreed 2026-12-09 ([NETWORK_LAYERS § Decided at step 6](NETWORK_LAYERS.md#decided-at-step-6-what-a-hosted-ledger-is-handed-hongwei-2026-12-09)):
  - [x] pp-cpp-amp v7.6: `AmpGuest`, `AmpRuntime::Guest()` (people-post/pp-cpp-amp#86; the bump #87, tag on `f5321f2`)
  - [x] pp-cpp-mesh v11.2: `MeshHost::AmpGuest()`; the serving node's open budget 2048 per peer a second
        (people-post/pp-cpp-mesh#43, tag on `58aa10a`; lab L1–L4 green)
  - [x] pp-ledger's library v2.0.0 on a guest (hosted and standalone); ports for serve and open; pins Amp v7.6 and
        common v1.8.0 (people-post/pp-ledger#199, `lib-v2.0.0` on `2fe9660`)
- [x] **Step 7, pp-node, once:** 7a the pin move (core v3, mesh v11.2, Amp v7.6, pp-ledger lib-v2), the node services
      in `pp_node_hosting`, `LedgerRole` on the guest (people-post/pp-node#48); 7b `NodeMetrics` on the snapshot (new
      `pp_node_role`, `pp_amp_budget_refusals_total`) and 7c `main`, `RelayService`, `NodeMeshPublish`, the probe
      and load tools off the pointers and escapes (#49); `lib-v1.6.0` on `378d701` (2026-12-09)
- [x] **Step 8, pp-cpp-comms, then pp-dude:** onto the port and the host methods; each bumps its pins once. Direction
      agreed 2026-12-09 (Hongwei): what the survey found missing is logic sitting too high, not verbs — path
      mechanics (choosing, holding, upgrading, migrating a call's links; opens on a link; standby) move down into
      the mesh as a live-path service (comms keeps path policy and the call); Amp applies a per-class policy on a
      served port (control and media on one protocol id, no wire change); the lane's turn budget follows the role,
      with a slow-turn observer; peer lookup through reach; directory listing a host method. The audio freeze was
      not a constraint here (lifted 2026-12-12). Designed and agreed 2026-12-09 ([NETWORK_LAYERS § Decided at step 8](NETWORK_LAYERS.md#decided-at-step-8-a-calls-paths-belong-to-the-mesh-hongwei-2026-12-09)):
  - [x] pp-cpp-amp v7.7: a class's policy on a port (`Port(id, policies by class)`, `PortChannel::cls`, `Open` with
        a class) — people-post/pp-cpp-amp#88, the bump #89, tag on `c32849f`
  - [x] pp-cpp-mesh v11.3: the host methods (`DhtNodes`, `ListDirectoryNodes`, `SetDirectoryNodesProvider`,
        `AddSlowTurnObserver`; DHT lookup in reach and `Warm`), `MeshPort` by link and class, the turn budget by role,
        `MeshTuning` over the presets — people-post/pp-cpp-mesh#44, tag on `5a25c69`
  - [x] pp-cpp-mesh v11.4: the live paths (from comms' `LiveLinkCoordinator`, with its mechanics tests), lab L5 —
        people-post/pp-cpp-mesh#45, tag on `6c95430` (wire pinned byte for byte, relay-only fixed, L5 max media gap
        21 ms)
  - [x] pp-cpp-comms v0.3.0: pins, its own mesh and Amp modules (copies of pp-node's, checked), the call on the live
        paths (`LivePairLegs` on `LivePathSet`; `LiveLinkCoordinator` deleted, ~2900 lines), off the pointers but the
        status bar's three reads (after Amp v7.7.1 makes `CountLinks` lock-free, `OperatorSnapshot` serves them) —
        people-post/pp-cpp-comms#5, tag `v0.3.0` on `81afb44` (the relay-only answerer gap closed)
  - [x] pp-dude: the pin move with `hosting`, the probe on `LivePairLegs`, the wiring tests and `NODE_METRICS.md` —
        people-post/pp-dude#985 (merged); the role, the turn budget by preset, `ProductMesh` / `SessionMesh` on the
        host's methods — people-post/pp-dude#987 (merged);
        from comms v0.3.0: the call probe on `LivePairLegs`, `send_path_io_lock_wiring_test` on `LivePairLegs.cpp`,
        its own `PpCppAmp` / `PpCppMesh`, the inbound `peer_key` now the authenticated PeerId pp-dude's
      pin move also: its loop over pp-node's library folders gains `hosting`; `docs/contracts/NODE_METRICS.md` gains
      `pp_node_role` and `pp_amp_budget_refusals_total` (pp-node 7b) and its "Code:" line names pp-node's
      `src/app/NodeMetrics.*`.
- [ ] **Cleanups found on the way** (listed 2026-12-09, Hongwei agreed):
  - [x] Every callback answers once: `MeshHost::ListDirectoryNodes` and `MeshConnectivity::LookUpPeer` answer a
        stopped or cancelled code instead of dropping a queued request; also the DHT's `FindPeer` and `LivePaths`
        (mesh v11.4.1, people-post/pp-cpp-mesh#46); then `SignalingPunchBurstAsync`, `RegisterPeerListenMultiaddrs`'
        `on_registered`, `TryEnsurePeerReachableAsync`, and `SignalingPunchExchange`'s bursts bound to its lifetime
        (mesh v12.0.1, people-post/pp-cpp-mesh#49; pp-node `lib-v2.0.1`)
  - [x] Amp: link-state reads off the lane no longer wait for the turn (published views, a try-lock between turns,
        `CountLinks` lock-free); a link drop tells sessions bound before their OPEN (v7.7.1, people-post/pp-cpp-amp#90).
        A guest does not turn link-state publishing on: a host whose guests read off the lane does (Hongwei
        2026-12-09)
  - [x] The role said, not inferred: pp-node sets `ServingNode` (people-post/pp-node#50); the mesh logs when serving
        overrides a role asked for — a warning for a phone, info for a desktop (v11.4.1)
  - [x] Mesh leftovers marked for v12: `AcceptedConnectionsFor` (no caller since Amp derives the accept cap),
        `MakeProductAmpLinkConfig` / `AmpLinkTable` (mesh patch, comments only)
  - [ ] pp-ledger: the client keeps "not sent" by the `PortOpenErr` code, not the message text; the standalone node
        runs the same budgets as a hosted one (its next release)
  - [ ] One `MeshLimits` (table, budgets, turn budget, the live paths' timers) as preset and override, before pp-node
        exposes its config keys
  - [x] The live paths carry the product's protocol (seam 1): `LivePaths::Options::protocol` (`LivePathProtocol`: id
        and policies by class), the call's by default — mesh v11.5.0, people-post/pp-cpp-mesh#47, tag on `f8cb3a5`;
        comms passes its own at its next pin move
  - [x] One request/reply and serve helper on comms' `PeerPort` (after the cut lands): comms' chat, account card,
        history and blob transports each write their own round trip and serve-with-inbound-policy code, and
        pp-dude's broadcast keeps two helpers for the same (`PortRoundTrip`, `PortRequestServer`); no wire change —
        comms `PeerRpc` (`AskPeer`, `AskPeerAndWait`, `PeerRpcServer`), people-post/pp-cpp-comms#11 v0.5.0 (the
        relay calls too); broadcast on it, #989 (`PortRequestServer` gone, `PortRoundTrip` maps its texts)
  - [ ] A sweep, no behaviour change: "pp-browser" in mesh and Amp comments and docs (54 and 25 files), Amp tests'
        `pbr::test`; one release-PR habit (bump in the feature PR, or a separate one) across the libraries
- [x] **Step 9, the majors:** Amp v8 (its escapes removed), then mesh v12 (its pointers removed); each consumer bumps
      once, bottom up.
  - Order agreed 2026-12-09 ([NETWORK_LAYERS § Decided at step 9](NETWORK_LAYERS.md#decided-at-step-9-the-majors-order-hongwei-2026-12-09)):
  - Hard cut (amended 2026-12-09, Hongwei): no additive releases between.
  - [x] 9.1 pp-cpp-amp v8.0 (people-post/pp-cpp-amp#91 grows into it: the type moves, the removals, the pimpl,
        `OpenChannel`'s link rule, budgets on by default) — v8.0.0; v8.0.1 (people-post/pp-cpp-amp#92): a runtime
        being destroyed drops what is posted to it (pp-cpp-mesh#48's macOS crash)
  - [x] 9.1b pp-cpp-mesh-types v2.0 (`MeshLimits` in; `capacity.links` out) and pp-cpp-core v4.0 (`mesh.limits` in
        config; the old key read with a warning) — people-post/pp-cpp-mesh-types#3 v2.0.0,
        people-post/pp-cpp-core#41 v4.0.0
  - [x] 9.2 pp-cpp-mesh v12.0 on Amp v8 (off the escapes, the v12 gaps and reach modes, the pointers and
        `IChatPeerLinks` internal) — people-post/pp-cpp-mesh#48 v12.0.0
  - [x] 9.3 pp-ledger on Amp v8 (+ its `PortOpenErr` and standalone-budget cleanups) — people-post/pp-ledger#200
        lib-v2.1.0
  - [x] 9.4 pp-cpp-comms on mesh v12 (the transports onto `MeshPort`) — people-post/pp-cpp-comms#10 v0.4.0
  - [x] 9.5 pp-node `lib-v2.0` on mesh v12 (`RelayEndpoint` on Amp's port from the mesh's guest view: it only
        answers, so no reach layer) — people-post/pp-node#52 lib-v2.0.0
  - [x] 9.6 pp-dude on all of them (broadcast onto comms' `PeerPort`, the probe) — #988
  - [x] Mesh v12: every `MeshPort` open answers with the link's kind (one answer type); chat, history, blob, relay
        watch and broadcast transports on `MeshPort` (no second way to open a protocol to a peer); `AmpPunch()` and
        `AttachAmpStack` decided (the latter to the testing header); a host method to turn link-state publishing on
        (pp-dude's `ProductMesh` still calls `Amp()->Runtime().PublishLinkState()`); the probe harness's
        `EnsureAssociation`, `AbortInflightDial`, `MarkHot` and its DHT lookup returning the record
  - [x] Mesh v12: a host method for a DHT lookup (pp-node's lab-only `PP_NODE_LAB_DHT_FIND` still reads `AmpDht()`
        for `FindPeer`), or that lab step drops it
  - [x] Amp v8: one rule for the link an open by key takes — `OpenChannel` takes the port's (a direct link over a
        relayed one, v7.5), not the key's own link first (#235)
        ([NETWORK_LAYERS § By key and by handle](NETWORK_LAYERS.md#by-key-and-by-handle-hongwei-2026-12-09))

