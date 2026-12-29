# Documentation map

pp-dude docs are split by **stability and blast radius**, not by feature name. Feature delivery notes live under [`projects/`](../projects/).

| Tier | Folder | Change bar | Purpose |
|------|--------|------------|---------|
| **Architecture & platform** | [`architecture/`](architecture/) | Rare; wide consequences | How the app is shaped (layers, forks, platforms) |
| **Contracts** | [`contracts/`](contracts/) | Versioned; additive preferred | Interop and on-disk formats that create historical debt |
| **Product / UI** | [`ui/`](ui/) | Evolve with product | Shell, theme, RML/RCSS profiles — stable enough for agents, not wire-hard |
| **Ops / howto** | [`ops/`](ops/) | Freely | Build, release, configuration howto |

**`docs/` = what the system is. `projects/` = what we are changing.** Phase status lives only in each project’s `CURRENT_STATE.md` — not in [`AGENTS.md`](../AGENTS.md).

**Active feature work:** [`projects/README.md`](../projects/README.md) — DESIGN → PHASES → CURRENT_STATE → DECISIONS; promote normative outcomes into **contracts/** (or the matching tier) when shipped.

Agent entry points: [`AGENTS.md`](../AGENTS.md) (orientation), this map (stable docs), [§ Where docs live](#where-docs-live) (which repo holds what).

**Decisions are history, `docs/` is now.** A `projects/*/DECISIONS.md` entry records what was decided then and why; later entries amend or supersede it, and code sometimes moved on before an entry did. Before acting on one, read its **Status** line and look for later entries naming it: the matching `docs/` file states what holds now and wins over the entry. When you amend or supersede a decision, update the old entry's Status and the `docs/` statement in the same change, so there is never a second current version.

---

## Where docs live

Decided in pp-specs [repo-docs](https://github.com/people-post/pp-specs/blob/main/programs/repo-docs/README.md) (RD001–RD010), which finishes [CR025](../projects/capability-repos/DECISIONS.md#cr025--documentation-lives-with-what-it-describes-pp-specs-public-holds-shared-contracts-vectors-and-cross-repo-programs):

1. **A doc lives with what it describes** ([RD001](https://github.com/people-post/pp-specs/blob/main/programs/repo-docs/DECISIONS.md#rd001--a-doc-lives-with-what-it-describes-in-both-directions)): the repo of the code, or of the contract. What more than one repo shares lives in pp-specs; this repo links there.
2. **One copy** ([RD007](https://github.com/people-post/pp-specs/blob/main/programs/repo-docs/DECISIONS.md#rd007--few-docs)): a moved or stale doc is deleted, not kept as a stub ([§ Moving a doc](#moving-a-doc)).
3. **Decision ids never change.** RC020 stays RC020 wherever its file lives. Code cites ids (`thread-ownership T001`), not paths.

Specs and designs are public. Plans and infrastructure details are private, as [AGENTS.md § Rules here](../AGENTS.md#rules-here) draws the line for the relay's deployment.

### The organisation's repositories

| Repository | Visibility | Its docs |
|------------|------------|----------|
| **pp-dude** (this one) | public | The app: architecture, ops, UI ([tiers above](#documentation-map)), app-local contracts ([DATA_LAYOUT](contracts/DATA_LAYOUT.md), [AT_REST_ENCRYPTION](contracts/AT_REST_ENCRYPTION.md)), app-only projects, a `capabilities/<name>/docs/` per capability. It still holds some contracts and programs other repos share, until they move to pp-specs ([next table](#shared-docs-where-they-are)). |
| [pp-specs](https://github.com/people-post/pp-specs) | public | Contracts more than one repo implements (`contracts/`), every `*_vectors.json` (`vectors/`, tagged, pinned by each implementation), cross-repo programs (`programs/`), the common agent guide (`agents/COMMON.md`) |
| **pp-plan** | private | Roadmap, priorities and to-dos, with the organisation's project board #3. Nothing technical: whatever code relies on stays public. |
| [pp-cpp-common](https://github.com/people-post/pp-cpp-common) | public | README: the shared C++ base, the runtime core ([CR002](../projects/capability-repos/DECISIONS.md#cr002--runtime-core-goes-to-pp-cpp-common)); writes `ext_area_vectors.json` |
| [pp-cpp-crypto](https://github.com/people-post/pp-cpp-crypto) | public | README: shared crypto and PeerId; writes `alg_id_vectors.json` |
| [pp-cpp-amp](https://github.com/people-post/pp-cpp-amp) | public | `docs/` ([index](https://github.com/people-post/pp-cpp-amp/blob/main/README.md#docs)): the stack's big picture and layer map, its contracts (ADP, AMP-SESSION, AMP-CHANNEL's L3), design, decisions (adp's A001–A029 that are the transport's), test matrices, status (CR026); ownership, keepalive, tuning, link-plane ADRs, fault and performance cases |
| [pp-cpp-mesh](https://github.com/people-post/pp-cpp-mesh) | public | `docs/`: DHT, directory, errors, peer reach, threading; `docs/contracts/MESH_DIRECTORY_AMP.md` (CR026); `projects/media-hop-reachability/` |
| [pp-cpp-mesh-types](https://github.com/people-post/pp-cpp-mesh-types), [pp-cpp-sdl](https://github.com/people-post/pp-cpp-sdl), [pp-cpp-third-party](https://github.com/people-post/pp-cpp-third-party) | public | `AGENTS.md`, `docs/` (build, release; the SDL fork's patches): the mesh's vocabulary, the SDL fork, the other third-party code the libraries share |
| [pp-cpp-core](https://github.com/people-post/pp-cpp-core) | public | `docs/`: one doc per capability it holds (base, product, people, payment, net), the build |
| [pp-cpp-comms](https://github.com/people-post/pp-cpp-comms) | public | `modules/<name>/docs/` per module (content, delivery, peer_rpc, pricing, conversation, account, messaging, net_binding), `docs/` (architecture, build, release), `projects/` (group chat, e2e message crypto, file delivery, …) |
| [pp-cpp-realtime](https://github.com/people-post/pp-cpp-realtime) | public | `modules/<name>/docs/` (live, calls), `docs/` (build, release, `architecture/CALLS.md`), `projects/` (calls, live sessions, media-client-layers, call-path resilience, membership convergence, the lab) |
| [pp-cpp-media](https://github.com/people-post/pp-cpp-media) | public | `src/media/docs/` (how media works), `docs/` (build, release), `projects/audio-resilience/` |
| [pp-node](https://github.com/people-post/pp-node) | public | `docs/` (build, configuration, release, testing, services, metrics, stress lab), `projects/` (node-relay, node-lab, node-services, home-node) |
| [pp-cpp-ui](https://github.com/people-post/pp-cpp-ui) | public | `AGENTS.md`, `docs/`: the engine's layout ADRs, source layout, upstream provenance |
| [pp-ledger](https://github.com/people-post/pp-ledger) | public | Its own `docs/` (architecture, contracts, ops, product) and `projects/` |
| [pp-ledger-apps](https://github.com/people-post/pp-ledger-apps) | public | `docs/` (release, reproducible builds, guides) and `projects/` (one per app) |
| pp-relay-apis | private | The relay: `SPECS.md` and `openapi/relay.yaml` (what each route does), `docs/` (architecture, conventions, local stack, operators), its server designs, the relay's deployment |
| pp-relay-support-site | private | The support staff's console for the relay's admin API |
| The infrastructure repositories | private | The relay's, the chain's and the management account's infrastructure, and the infrastructure halves of the cross-repo programs. Not named in this public repo; pp-relay-apis' README lists the relay's. |
| [pp-js-lib](https://github.com/people-post/pp-js-lib), [people-post.github.io](https://github.com/people-post/people-post.github.io) | public | A JS library; the homepage |
| pp-js-api, pp-js-app, pp-js-main, pp-js-node | public, archived | The retired JS stack; frozen |

### Shared docs: where they are

| What | Where |
|------|-------|
| Contracts more than one repo implements | pp-specs [`contracts/`](https://github.com/people-post/pp-specs/blob/main/contracts/README.md) (media, relay, sharing). Still here until they move: [SERVICE_ENDPOINTS](contracts/SERVICE_ENDPOINTS.md), [WIRE_SCHEMAS](contracts/WIRE_SCHEMAS.md), [ACCOUNT_CARD](contracts/ACCOUNT_CARD.md), [ACCOUNT_LOCKER](contracts/ACCOUNT_LOCKER.md), [SIGNED_EXTENSIONS](contracts/SIGNED_EXTENSIONS.md), and the ones the libraries implement with the app (AMP-LINK-ERRORS, [AMP-CHANNEL](contracts/AMP-CHANNEL.md)'s protocols on channels, L4_PROTOCOL_KINDS); the DHT's is pp-cpp-mesh's [docs/DHT.md](https://github.com/people-post/pp-cpp-mesh/blob/main/docs/DHT.md) |
| Contracts one library implements | That library: ADP, AMP-SESSION, AMP-CHANNEL's L3 ([pp-cpp-amp `docs/`](https://github.com/people-post/pp-cpp-amp/blob/main/README.md#docs)), MESH_DIRECTORY_AMP (pp-cpp-mesh), [MESSAGE_ENCRYPTION](https://github.com/people-post/pp-cpp-comms/blob/main/docs/contracts/MESSAGE_ENCRYPTION.md) (pp-cpp-comms), [CODED_FAILURE](https://github.com/people-post/pp-cpp-common/blob/main/docs/CODED_FAILURE.md) (pp-cpp-common; where the app reads codes: [CODED_FAILURE_USE](architecture/CODED_FAILURE_USE.md)) ([CR026](../projects/capability-repos/DECISIONS.md#cr026--pp-cpp-amp-takes-the-stacks-design-and-the-contracts-it-alone-implements)) |
| Vector files | pp-specs [`vectors/`](https://github.com/people-post/pp-specs/blob/main/vectors/README.md), read by the tests at the tag `cmake/PpPins.cmake` pins |
| Cross-repo programs | pp-specs [`programs/`](https://github.com/people-post/pp-specs/blob/main/programs/README.md). Still here: [release-compatibility](../projects/release-compatibility/), [multi-relay](../projects/multi-relay/), [support-chat](../projects/support-chat/), [push-notifications](../projects/push-notifications/), [relay-blob-upload](../projects/relay-blob-upload/), [capability-repos](../projects/capability-repos/) (their server sides in pp-relay-apis) |
| Library projects | The library's `projects/`: media-hop-reachability (pp-cpp-mesh), node-relay and node-lab (pp-node), e2e-message-crypto (pp-cpp-comms), media-client-layers and live-sessions (pp-cpp-realtime); adp's library half in pp-cpp-amp `docs/`. adp's app half ([adp](../projects/adp/)) and [p2p-mesh](../projects/p2p-mesh/) stay here |
| A capability's docs | `capabilities/<name>/docs/README.md` here; a capability in a library has its docs there |
| Finished projects | [`projects/_archive/`](../projects/_archive/README.md) |

### Moving a doc

A doc moves whole and leaves nothing behind ([RD007](https://github.com/people-post/pp-specs/blob/main/programs/repo-docs/DECISIONS.md#rd007--few-docs)):

- **Across repos:** copy it, with a header line in the copy ("Moved from pp-dude `<path>` at `<commit>`"), delete the old file, and repoint every link to it in this repo (code comments and scripts included) to the new URL. No stub. Links back into this repo become absolute `https://github.com/people-post/pp-dude/blob/main/…` URLs.
- **Inside one repo:** `git mv` and fix every link, code comments included.
- Ids and headings stay as they were, so anchors survive the move.

---

## Architecture & platform

| Doc | Topic |
|-----|--------|
| [architecture/ARCHITECTURE.md](architecture/ARCHITECTURE.md) | Overall system shape |
| [architecture/SRC_LAYOUT.md](architecture/SRC_LAYOUT.md) | North Star: `app → feature → domain → lib → foundation → common` — feature/app cleanup: [projects/feature-layer-reorg/](../projects/feature-layer-reorg/) |
| [architecture/TESTING.md](architecture/TESTING.md) | Testing doctrine: tiers, push-down seams, promote failures downward, skip taxonomy, doc homes |
| [architecture/RUNTIME_COMPOSITION.md](architecture/RUNTIME_COMPOSITION.md) | App ↔ messaging / shell / chat / settings wiring + threads |
| [architecture/OWNERSHIP.md](architecture/OWNERSHIP.md) | Parent-only destroy (repo-wide); mesh detail [A027](https://github.com/people-post/pp-cpp-amp/blob/main/docs/architecture/DECISIONS.md#a027--parent-only-destroy-l3l4-ownership-hierarchy) |
| [architecture/COMPOSITION_VOCABULARY.md](architecture/COMPOSITION_VOCABULARY.md) | No upward concepts through ports (repo-wide); calls [V048](https://github.com/people-post/pp-cpp-realtime/blob/main/projects/p2p-av-calls/DECISIONS.md#v048--composition-vocabulary-no-upward-concepts) |
| [architecture/COMPONENTS.md](architecture/COMPONENTS.md) | A component is what it owns: one state, one thread, one reason to change, a narrow surface, testable alone; the component card (repo-wide) |
| [architecture/THREADING.md](architecture/THREADING.md) | Thread roles — coordinator, worker pool, `AppRuntime` |
| [architecture/CODED_FAILURE_USE.md](architecture/CODED_FAILURE_USE.md) | Where the app reads coded failures (calls, chat send, live); the rules are pp-cpp-common's [CODED_FAILURE.md](https://github.com/people-post/pp-cpp-common/blob/main/docs/CODED_FAILURE.md) |
| [architecture/LOGGING.md](architecture/LOGGING.md) | Logger obtain rules — Module / static `InitLogging` / free-fn `Logger&` |
| [architecture/UI_FUNCTIONAL_BOUNDARY.md](architecture/UI_FUNCTIONAL_BOUNDARY.md) | UI vs functional systems; state / config / actions / events; app-owned presenters |
| [architecture/SERVICE_CAPABILITIES.md](architecture/SERVICE_CAPABILITIES.md) | Coarse readiness flags; early UI vs async mesh; port/service gating |
| [architecture/PLATFORMS.md](architecture/PLATFORMS.md) | Desktop / Android / path providers / screen capture protection |
| [architecture/PLATFORM_CODE.md](architecture/PLATFORM_CODE.md) | OS code layout, `#ifdef` policy |
| [architecture/P2P_MESSAGING.md](architecture/P2P_MESSAGING.md) | Messaging architecture (pointers to wire/crypto) |
| [architecture/NETWORKING.md](architecture/NETWORKING.md) | **HTTP + Amp mesh** doctrine; settle rails; no WebRTC product path |
| [architecture/MESH.md](architecture/MESH.md) | Mesh layer organization (Amp + PeerId) |
| [architecture/MESH_IDENTITY.md](architecture/MESH_IDENTITY.md) | Mesh identity binding |
| [architecture/CALLS.md](architecture/CALLS.md) | Calls in the app: the ring on screen, the call screen, the phone's call screens; decisions in [projects/call-screen](../projects/call-screen/). The call itself: pp-cpp-realtime's [CALLS.md](https://github.com/people-post/pp-cpp-realtime/blob/main/docs/architecture/CALLS.md) (code map) and [p2p-av-calls](https://github.com/people-post/pp-cpp-realtime/tree/main/projects/p2p-av-calls/) |
| [architecture/RMLUI_UPSTREAM.md](architecture/RMLUI_UPSTREAM.md) | In-tree RmlUi fork deltas |

---

## Contracts (normative)

Shapes that peers, relay, older clients, or last year’s disk must understand. Prefer **one canonical file** per concern; projects link here after promotion — do not keep a second editable copy.

| Doc | Topic | Version axes |
|-----|--------|--------------|
| [contracts/WIRE_SCHEMAS.md](contracts/WIRE_SCHEMAS.md) | Relay envelope, ChatPayload, history wire | `envelope_version`, `payload_version`, protocol ids |
| [MESSAGE_ENCRYPTION.md](https://github.com/people-post/pp-cpp-comms/blob/main/docs/contracts/MESSAGE_ENCRYPTION.md) (pp-cpp-comms) | E2E AEAD, AAD, signing | `aad_version`, crypto blob version |
| [contracts/ACCOUNT_CARD.md](contracts/ACCOUNT_CARD.md) | Account cards: keys and devices that prove themselves; locator; card exchange over Amp | `card_version`, `pp-browser-contact-v1:`, `/pp/account-card/1.0.0` |
| [contracts/LINK_DEVICE.md](contracts/LINK_DEVICE.md) | Linking a device: the sealed QR handshake (the new device's one-time key, the main device's sealed seed, the 4 digits) | link offer v1, link reply v1 (`pp-browser-link-offer:` / `pp-browser-link-reply:`) |
| [contracts/ACCOUNT_LOCKER.md](contracts/ACCOUNT_LOCKER.md) | Account locker: recovery-seed keys, sealed snapshot, state JSON, sync between devices, restore | `pp-browser:account-locker` (record v2), `account_locker.json` |
| [contracts/AT_REST_ENCRYPTION.md](contracts/AT_REST_ENCRYPTION.md) | PIN vault, DEK, `identity.enc` | vault file version |
| [contracts/DATA_LAYOUT.md](contracts/DATA_LAYOUT.md) | Paths, profile tree, JSON schema versions | on-disk layout |
| [contracts/COMPATIBILITY.md](contracts/COMPATIBILITY.md) | Dirty folders; newer peer/API; wipe vs migrate | policy |
| [contracts/SIGNED_EXTENSIONS.md](contracts/SIGNED_EXTENSIONS.md) | Every signed object's shared rules: outside/inside version, signed-bytes header, the extension area (`ext_b64`), algorithm ids and typed blobs, the receiver's order; the vector files | each object's `*_version`; extension types, algorithm ids (registries) |
| [contracts/SERVICE_ENDPOINTS.md](contracts/SERVICE_ENDPOINTS.md) | HTTP relay / directory / registration | `/v1/…` surface |
| pp-cpp-mesh [DHT.md](https://github.com/people-post/pp-cpp-mesh/blob/main/docs/DHT.md) | AMP Kademlia peer routing (n2) | wire `version` 1, `protocol_id` `/pp-mesh/dht/1.0.0` |
| pp-cpp-mesh [MESH_DIRECTORY_AMP.md](https://github.com/people-post/pp-cpp-mesh/blob/main/docs/contracts/MESH_DIRECTORY_AMP.md) | Amp directory twin of HTTP phone book (N029 nd4) | `/pp-mesh/directory/1.0.0`, Amp-first then HTTP |
| pp-cpp-amp [ADP.md](https://github.com/people-post/pp-cpp-amp/blob/main/docs/contracts/ADP.md) | Association Datagram Protocol (UDP L1) | wire version `1` |
| pp-cpp-amp [AMP-SESSION.md](https://github.com/people-post/pp-cpp-amp/blob/main/docs/contracts/AMP-SESSION.md) | AMP Session (L2 MSH + full AEAD) | `msh_version`, `session_epoch` |
| pp-cpp-amp [AMP-CHANNEL.md](https://github.com/people-post/pp-cpp-amp/blob/main/docs/contracts/AMP-CHANNEL.md) | AMP Channel mux (L3); ownership hierarchy [A027] | `channel_frame_version`, `protocol_id` |
| [contracts/AMP-CHANNEL.md](contracts/AMP-CHANNEL.md) | The protocols on channels: `protocol_id` map, call-media bundle (path migration, failover, `bye`), circuit tunnel requests | `protocol_id`, message `v` |
| [contracts/L4_PROTOCOL_KINDS.md](contracts/L4_PROTOCOL_KINDS.md) | L4 conversation kinds + gate for new `protocol_id`s ([A028](../projects/adp/DECISIONS.md#a028--l4-protocol-kinds--seven-conversation-shapes) / [N030](../projects/p2p-mesh/DECISIONS.md#n030--adopt-l4-protocol-kinds-gate)) | kind taxonomy (wire ids versioned separately) |
| [contracts/AMP-LINK-ERRORS.md](contracts/AMP-LINK-ERRORS.md) | Stable Amp `LinkErr` / mesh `DialErr` link code table | link/port codes only |
| [MEDIA_CHANNELS.md](https://github.com/people-post/pp-specs/blob/main/contracts/media/MEDIA_CHANNELS.md) (pp-specs) | Media frame `channel_id`: track kind + video level; relay QoS type; level negotiation | layout (one byte: kind / level) |
| [contracts/DIAGNOSTICS.md](contracts/DIAGNOSTICS.md) | What may leave the device: shareable lines (`Diag`, `Metrics`), the crash record, Send run logs (test phase: the archive, the pre-filter) | `schema_version` 1; event names / keys |

Configuration howto (Me tab, presets, env): [ops/CONFIGURATION.md](ops/CONFIGURATION.md).

---

## Product / UI conventions

| Doc | Topic |
|-----|--------|
| [ui/UI_DESIGN_SYSTEM.md](ui/UI_DESIGN_SYSTEM.md) | Tokens, components, theme |
| [ui/PRODUCT_BRANDING.md](ui/PRODUCT_BRANDING.md) | Product name (PP), icon asset paths, naming rule |
| [ui/WINDOW_SHELL.md](ui/WINDOW_SHELL.md) | Shell layout |
| [ui/shell_layout_review.html](ui/shell_layout_review.html) | Static HTML mock — expanded vs compact pages (team UI review) |
| [ui/WORKING_SET_PANEL.md](ui/WORKING_SET_PANEL.md) | Auxiliary pane |
| [ui/SCANNING.md](ui/SCANNING.md) | In-app QR scan, friend confirmation and extension ports |
| [ui/RML_PROFILE.md](ui/RML_PROFILE.md) / [ui/RCSS_PROFILE.md](ui/RCSS_PROFILE.md) | AI-safe RML/RCSS (agent conventions) |
| [ui/CHAT_TEMPLATES.md](ui/CHAT_TEMPLATES.md), [ui/INPUT.md](ui/INPUT.md), [ui/AGENT_CONVERSATION.md](ui/AGENT_CONVERSATION.md) | Chat UX / agent conversation |

---

## Ops / howto

| Doc | Topic |
|-----|--------|
| [ops/BUILD.md](ops/BUILD.md) | Build and test |
| [../scripts/README.md](../scripts/README.md) | Repo scripts layout (`check/` `platform/` `vendor/` `test/` `dev/`) |
| [ops/TEST_STRATEGY.md](ops/TEST_STRATEGY.md) | Purpose IDs (`N-*` / `B-*` / `N-HARD-*`), inventory, CI ladder, SQLite test conventions — doctrine: [TESTING.md](architecture/TESTING.md); hard lab: [HARD_LAB.md](https://github.com/people-post/pp-node/blob/main/packaging/pp-node/HARD_LAB.md) |
| [ops/RELEASE.md](ops/RELEASE.md) | Branching (`main` only), app `v*` vs `pp-node/v*` trains, artifacts |
| [ops/runbooks/](ops/runbooks/README.md) | Runbooks: release, hotfix, app incident (the relay's live in pp-relay-apis) |
| [ops/MACOS_SIGNING.md](ops/MACOS_SIGNING.md) | Apple Developer ID — sign + notarize PP.app |
| [ops/IOS_BUILD.md](ops/IOS_BUILD.md) | iOS simulator/device build + provisioning placeholders |
| [ops/APP_STORE_EXPORT_COMPLIANCE.md](ops/APP_STORE_EXPORT_COMPLIANCE.md) | App Store Connect encryption questionnaire + crypto inventory |
| [ops/CONFIGURATION.md](ops/CONFIGURATION.md) | Config resolution, Me tab, presets, env vars |

---

## Promotion rule (contracts)

1. Explore and decide in `projects/<name>/` (`DESIGN`, `DECISIONS`).
2. Ship behind `PHASES`; keep `CURRENT_STATE` accurate.
3. When a wire/disk/HTTP shape is **shipped**, promote the normative text into **`docs/contracts/`** in the same release window.
4. Mark project ADRs **superseded by** the contract doc for outcomes; leave rationale in `DECISIONS.md`.
5. When delivery ends, `git mv` the project to [`projects/_archive/`](../projects/_archive/README.md), fix its links, and list it under **Done / archived** in [`projects/README.md`](../projects/README.md) (CR025; its ids stay valid).
6. Never mirror phase status into [`AGENTS.md`](../AGENTS.md).
