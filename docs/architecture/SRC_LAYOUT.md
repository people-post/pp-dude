# Source layout

**Tier:** architecture

`src/` is organized in **product layers** (folders). Dependencies flow downward only. See [independence rules](#independence-inside-a-layer) before adding includes.

**North Star sentence:** `common` names the shared language; `foundation` implements the shared kernel; `lib` implements independent product capabilities; `domain` combines them into capabilities features share; `feature` composes those into what the user does; **`gui` presents** them; `app` constructs the graph.

> **Paths:** `src/` holds the app: the product's base `foundation/{data,platform,i18n,product}`, the app's `common/ui`, `lib/{ai,scan,storage,ui}`, `feature/`, `gui/`, `app/`, and `domain/`, which has no modules of its own any more ([§ Domain subfolders](#domain-subfolders)). The capabilities below the app come from the libraries it pins — [pp-cpp-core](https://github.com/people-post/pp-cpp-core) (`"core/<module>/…"`), [pp-cpp-comms](https://github.com/people-post/pp-cpp-comms) (`"<module>/…"`), pp-cpp-mesh, pp-cpp-amp and pp-node's hosting library — and two still live in this repo, under [`capabilities/<name>/src/`](#capability-folders), which mirrors `src/` (`capabilities/social/src/lib/posts/…` is included as `"lib/posts/…"`). Foundation bands use `#include "foundation/…"`, `pp_foundation_*`. Lib peers use `#include "lib/…"`, `pp_lib_*` (aggregate `pp_lib` in [`lib/CMakeLists.txt`](../../src/lib/CMakeLists.txt)). GUI uses `#include "gui/…"`, `pp_gui`. Convenience `pp_base` (foundation + Amp + the mesh + `pp_lib`) lives in [`src/CMakeLists.txt`](../../src/CMakeLists.txt).

## Layers

| Layer | Target path | Role |
|-------|-------------|------|
| Common (external) | FetchContent [`pp-cpp-common`](https://github.com/people-post/pp-cpp-common) | App-independent utilities (logger, `ResultOrError`, `Module`, `WorkerPool`, serialize) — namespace `pp` |
| **Core (external)** | FetchContent [`pp-cpp-core`](https://github.com/people-post/pp-cpp-core) | The capabilities every app builds on: the base (`core/types`, `core/base`: helpers, shared vocabulary and ports; runtime, TLS, errors, diagnostics, crypto), the headless product base, people, payment, net — namespace `pp::core` |
| Crypto (external) | FetchContent [`pp-cpp-crypto`](https://github.com/people-post/pp-cpp-crypto) | libsodium + ML-KEM-768 / ML-DSA-65 natives + thin `pp::` wrappers; product wire helpers stay in foundation/lib crypto |
| UI (external) | FetchContent / sibling [`pp-cpp-ui`](https://github.com/people-post/pp-cpp-ui) | Hard-forked RmlUi + FreeType / HarfBuzz / LunaSVG + SDL3/GL3; product host/overlays stay in browser |
| **Foundation** | [`src/foundation/`](../../src/foundation/) | The product's own base on top of core: config and data (`data`), platform hooks and the window host (`platform`), catalogs (`i18n`), the product's name (`product`) |
| **Lib** | [`src/lib/`](../../src/lib/) | The app's peer libs (`ai`, `scan`, `storage`, `ui`); the capabilities' libs are in the libraries above and in `capabilities/<name>/src/lib/` |
| **Domain** | [`src/domain/`](../../src/domain/) | **Shared capabilities** composed from libs, Rml-free, no hub or session lifecycle. Every such module now lives in a library (pp-cpp-core, pp-cpp-comms, pp-node); the folder only keeps the app's `pp_domain` aggregate ([§ Domain subfolders](#domain-subfolders)) |
| Feature | [`src/feature/`](../../src/feature/) | **Top-level features**: hubs, sessions, presenters' decisions; **wires** common contracts to concrete lib / domain types (Rml-free at module edge) |
| **GUI** | [`src/gui/`](../../src/gui/) | Product Rml/SDL presenters + shell ([F008](../../projects/feature-layer-reorg/DECISIONS.md#f008--gui-layer-above-feature)); name **gui** avoids clash with `lib/ui` |
| App | [`src/app/`](../../src/app/) | Composition root: `main`, `Application`, `Bootstrap` |

## Dependency rule

```
app → gui → feature → domain → lib → foundation → common → pp_common (FetchContent)
          gui     → feature / domain / lib / foundation / common
          feature → domain / lib / foundation / common     (no gui)
          domain  → lib / foundation / common               (no feature)
          lib     → foundation / common
```

Convenience link aggregate (not a folder layer):

```
pp_base INTERFACE = pp_foundation + pp_amp_{l1,l2,l3,link} + pp_lib
```

Foundation uses `pp_foundation_*` and `#include "foundation/…"`. Lib uses `pp_lib_*` and `#include "lib/…"`. The domain modules are the libraries' now; the app links them through `pp_domain` ([§ Domain subfolders](#domain-subfolders)). Amp uses FetchContent targets `pp_amp_*`.

```
app → gui → feature → (pp_base, pp_domain) → lib / foundation / amp → pp-cpp-core → pp_common
```

`common` may use `third_party`. No upward `#include` across layers.

**Lifetimes** (who may destroy whom) are separate from include layers — see [OWNERSHIP.md](OWNERSHIP.md).

## Independence inside a layer

Folders **are** layers. Default: modules **inside** a layer do not depend on each other.

| Layer | Inside-layer rule |
|-------|-------------------|
| **common** | Fully independent units (headers / small TUs). No cycles. Depend only on `pp_common` (+ `pp_crypto` for wire Base64) and other common headers. |
| **foundation** | **Exception:** small **ordered bands** (not peer-independent). Config/paths/crypto naturally stack. Documented below. |
| **lib** | **Peers only down the capability order** ([CR013](../../projects/capability-repos/DECISIONS.md#cr013--lib-peers-follow-the-capability-order)). A peer may `#include` and `PUBLIC_LIBS`-link a peer of a lower capability (`lib/messaging` → `lib/people`); two peers of one capability (`lib/calls` / `lib/call_audio`, `lib/messaging` / `lib/voice`), or an edge against the order, may not — share through a contract/DTO in `common`, or wire in `feature` (or `app` for lifetimes). `check_base_includes.sh` / `check_base_public_libs.sh` take the allowed pairs from `check_capability_edges.py --lib-edges`. |
| **domain** | **Ordered**, acyclic: a module uses only the ones before it. The modules are the libraries' now, and their own gates hold the order; `check_domain_includes.sh` still checks that nothing here includes `domain/` upward. |
| **feature** | Acyclic module order (see [`src/feature/README.md`](../../src/feature/README.md)). Prefer ports over reverse edges. Must not include `gui/`. |
| **gui** | May use feature/lib/foundation; must not include `app/`. Bands share `pp_gui` for now. |
| **app** | Single composition root. |

### Litmus tests

- **Common (FetchContent):** reusable in another project; no pp-browser product types.
- **Common (in-tree):** shared language or seam; **no ownership** of durable state / I/O engines. “Could two lib peers need this name without owning the lifecycle?”
- **Foundation:** owned kernel every lib peer may use. Opens paths, holds config/session, crypto primitives, process runtime — **not** messaging policy or HTTP product clients.
- **Lib:** owns a store, client, codec, or engine; **heavy** product coding. Single purpose.
- **Domain:** combines two or more libs into a capability, or is used by two or more features — and owns **no user-facing lifecycle** (no hub, session, screen). "Would a second feature want this without the first one's hub?" Yes → domain. It owns a hub / session / screen → feature.
- **Feature:** a top-level thing the user does (conversations, a call, a broadcast, the agent, settings): its hub / session and its screen's decisions, composed from domain and lib.
- **App:** exists only to run and wire the product.

## Capabilities (across layers)

Layers order code horizontally; **capabilities** cut vertically through them, so that another app can pick
one ([capability-repos](../../projects/capability-repos/DESIGN.md)). Both hold: the layer rules apply inside
every capability, and a capability's DTOs under `common/<capability>/` belong to it.

```
base (common, foundation) ─► people ─┬─► net ─────┬─► delivery ─► pricing ─► conversation ─┬─► messaging (+ social, media)
                                     └─► social ──┘     │                                 └─► calls (+ live)
                                                        └─► broadcast (+ live)
base ─► media (devices, codecs, the engine) ─► live (the media session calls and broadcast share; + people, net)
                             people, net ─► node, relay     app (shell, GUI, AI): anything
product (foundation/data, platform, i18n) ─► apps only     node_app (pp-node): people, net, node, product
                                                            (and the node services: ledger;
                                                             pp-node-plus also the add-ons)
```

| Capability | Where it lives |
|------------|----------------|
| base | pp-cpp-core `core/types`, `core/base`, `core/error`, `core/runtime`, `core/diagnostics`, `core/sockets`, `core/tls`, `core/crypto` ([capability-base](https://github.com/people-post/pp-cpp-core/blob/main/docs/capability-base.md)) |
| product | pp-cpp-core `core/product` (the headless part both apps use) and this repo's `foundation/data`, `foundation/platform`, `foundation/i18n`, `foundation/product` — config, paths, platform hooks, text (CR015) |
| people, payment, net | pp-cpp-core `core/people`, `core/payment`, `core/net` ([capabilities](https://github.com/people-post/pp-cpp-core/blob/main/README.md)) |
| content, delivery, pricing, conversation, account, media, live, messaging, calls | pp-cpp-comms `modules/<name>/` ([modules](https://github.com/people-post/pp-cpp-comms/blob/main/README.md); CR029, CR030) |
| social | this repo, `capabilities/social/src/lib/posts` |
| broadcast | this repo, `capabilities/broadcast/src/lib/broadcast`, `.../feature/broadcast` — on the live session, not on calls (CR029 move 4) |
| node, relay, mailbox, ledger, node_app | pp-node `src/hosting` (the one pp-node library the app links), `src/relay`, `src/mailbox`, `src/ledger`, `src/app` ([pp-node](https://github.com/people-post/pp-node)) |
| app | `app`, `gui`, `feature/product`, `feature/presenters`, `feature/settings`, `feature/ai`, `lib/ui`, `lib/ai`, `lib/storage`, `lib/scan`, `common/ui` |

A capability includes and links only those before it in the order (tests included: they move with it). The
product's base is the apps' to read; capabilities take values and ports from them, and ask for user-facing text by key
through `common/Localized.h` (the app's catalogs answer). Convenience bundles
(`pp_foundation`, `pp_lib`, `pp_base`) are the app's. `scripts/check/check_capability_edges.py` (CI lint) holds
the map and the order and checks includes and CMake links (CR016); edges still to cut are in
`capability_edges_allowlist.txt`, which may only shrink. A new directory under `lib/`, `domain/` or
`feature/` must be added to the map.

### Capability folders

A capability moved out of `src/` into its own folder, `capabilities/<name>/`, before any repo split
([CR022](../../projects/capability-repos/DECISIONS.md#cr022--capabilities-move-into-capabilitiesname-before-any-repo-split)),
and then, one by one, into the library that holds it now (the table above; capability-repos CR027–CR031). Two folders
are left here: `capabilities/social/` and `capabilities/broadcast/`. The base and the headless product base are
pp-cpp-core's, calls and the other comms modules pp-cpp-comms', and the node pp-node's. `src/` keeps the desktop's own
product base (`foundation/data`, `platform`, `i18n`, `product`) and the app (`app`, `gui`, `common/ui`, `lib/ui`,
`lib/ai`, `lib/storage`, `lib/scan`, the app's `feature/` modules).

- `capabilities/<name>/src/` mirrors `src/`, so include paths do not change. The folder's `CMakeLists.txt`
  calls `pp_browser_capability(<name>)` (`cmake/PpBrowserCapability.cmake`): the lib and feature helpers then add that
  `src/` — and only that, never the app's `src/` (`pp_browser_own_include_root`) — as an include root of their
  targets, and its tests get the label. Its targets link only what they name, so the gate, which reads named links,
  sees every link a folder has. `src/CMakeLists.txt` adds the folders in the capability order, after pp-cpp-core's
  modules and pp-cpp-comms' (`pp_comms_add_modules`).
- The gate and the include checks read every folder as they read `src/` (`scripts/check/source_trees.sh`); the
  gate fails when a folder holds another capability's path.
- A target sees the include roots of what it links, so a capability's code cannot even include a capability above
  it or beside it, the product's base or the app: the compiler holds the order too (the gate checks it first).
- Its tests carry the CTest label `capability:<name>`. A PR skips them (`ctest -LE`) when neither the folder nor
  anything below it changed; pushes to main run all.
- `capabilities/CMakeLists.txt` configures the folders on their own, without the app (`cmake -S capabilities
  -DPP_CAPABILITIES=broadcast`: the folder and everything below it, from the pinned libraries; CR023 step 4); a link
  to a target it does not define — one above — fails that configure. Its table of what each folder builds on
  (`cmake/PpBrowserCapabilities.cmake`) is the gate's order (the gate checks it). CI's **capabilities** job builds and
  tests them so.
- A later split into a library is a `git subtree split` of the folder, as the moved ones were.
- A capability ships ideas, not a database ([CR024](../../projects/capability-repos/DECISIONS.md#cr024--capabilities-own-ideas-the-app-owns-the-database)):
  its records, its logic, the ports that keep them, and in-memory stores for tests. The app owns the database file,
  every schema and migration, at-rest encryption and the SQLite implementations, in one storage module,
  [`src/lib/storage`](../../src/lib/storage/) (the profile database, the thread store, rosters, prefs, mentions, peer
  sessions, the control lane's seen ids, people's cards, social's posts), and fills the libraries' store ports. An
  in-memory store and its SQLite one pass the same contract test (`lib/storage/tests/*_contract_test`).

## The base's shared vocabulary

The helpers and the shared vocabulary any capability may use without linking another are pp-cpp-core's base:
`core/types` (vocabulary and ports: ids, protocol ids, the mesh config, service endpoints, store ports) and
`core/base` (small utilities: rate limiters, length-prefixed codecs, the lines that may leave the device) —
[`src/core/base/README.md`](https://github.com/people-post/pp-cpp-core/blob/main/src/core/base/README.md) says what belongs there. This repo's
`src/common/` holds only the app's `common/ui` (UI working-set codecs and types), and
[`compat/`](../../compat/) the old `pbr` names (`common/PbrCompat.h`, `common/MeshAlias.h`) the app still reads.

## Foundation vs lib

### Foundation (ordered bands)

Downward only within foundation:

```
runtime, platform(_core)
  ↑
error, i18n
  ↑
data
  ↑
crypto
  (+ identity / PeerId as kernel)
```

| Path | Contents |
|------|----------|
| `foundation/runtime/` | The product's side of the process runtime: its owner threads (`ProductOwners`: `kMediaSessionsOwner`, `ProductRuntimeConfig`), lifecycle, branding/version. `AppRuntime`, the coordinator, owner threads and `RuntimeOwnerExecutor` are pp-cpp-common's (`common/runtime/`, bridged into `pbr` by `PbrCompat.h`) |
| `foundation/platform/` | OS adapters: paths, assets, credentials, notifications; `platform/ui/` = window host + RmlUi Backend + overlays. See [PLATFORM_CODE.md](PLATFORM_CODE.md) |
| `foundation/error/` | App error categories on top of common |
| `foundation/i18n/` | Localization catalogs |
| `foundation/data/` | Config, session, profiles, schema (`BootstrapTypes.h`) |
| `foundation/crypto/` | E2E/at-rest crypto primitives, vault, KEM helpers (not messaging policy) |
| `foundation/identity/` | The mesh PeerId link target (`pp_foundation_identity`: pp-cpp-crypto; reading one out of a multiaddr is `common/MultiaddrPeerId.h`); the derivation is pp-cpp-crypto's (`crypto/PeerId.h`) |

### Lib (peers, down the capability order)

| Path | Contents |
|------|----------|
| `lib/people/` | Identity and contacts stores; presentation DTOs; registration classify (`RegistrationStatus`); linking a device (`LinkDeviceCoordinator`, `LinkDeviceExchange`: the account from its recovery seed, for a link and a restore alike; `LinkOffer`: the new device's one-time key); account recovery — the encrypted account locker and the account state it keeps (`AccountLocker`, `AccountStateCodec`, the contacts' sync register `ContactClock`), the retired Keychain item's cleanup (`RetiredKeychainBackup`, over the `ISecureBlobStore` port in `common/` the app hands in); account cards and what is known of peers' keys (`AccountCard`, `AccountCardRequest`, `PeerCards` over the `IPeerCardStore` port, `PeerSigningKeyStore`, `PeerKemKeyStore`); a device's PeerId from its key (`DevicePeerIdFromKey`) |
| `lib/delivery/` | Secure delivery (CR020): pairwise and public E2E sessions (`IPeerSessionStore`, `E2ePublicSessionLogic`, the PSK, rotate and bundle codecs; the thread-bound key state on them is `lib/conversation`'s), envelopes and their signing (`EnvelopeSigner`, `RelayWirePayload`, `E2eRelayPayloadCodec`), the record payload codecs (`ChatPayloadCodec`, `ChatPayloadValidator`), the control lane's envelopes, the outbound row (`OutboundMessage`), a received envelope's sender check and copy (`InboundSender`, `InboundCopy`: the receive pipeline's first steps, step 3d), the relay's mailbox client over a transport and its ports (`RelayMailboxClient` on `IRelayTransport`: `HttpRelayTransport`, with `HttpRelayClient` the two together; `RelayClients`, mocks in `testing/`), the local keys (`LocalKeys`) |
| `lib/messaging/` | Chat: SQLite/JSON stores, a group copy's codec (`GroupE2ePayloadCodec`); the inbound receive engine (`RelayReceivePipeline`: the router — the copy this device reads (`lib/delivery`'s `InboundCopy`), a direct or group copy to `lib/conversation`'s `ThreadReceivePipeline` (the thread, the sender check, the read, `ThreadTimelineIngest`, `InboundMembership`; its outcome extends `ThreadReceiveOutcome`), with messaging's row steps (`MessageRowSteps`: retracts, edits, the reaction cap) and group copy reader (`GroupE2eCopyReader`); the control lane, a sibling's sent copies and a newer app's envelopes stay its own; the local keys through a `LocalKeys` port, filled from people by `LocalKeysFromIdentity`); messaging over people: a peer's Brief route (`PeerBriefRoute`, `ContactRelayRoute`), the name a thread or sender shows (`PeerDisplayResolver`; the directory cache and group titles through `feature/conversations/PeerDisplaySources`), a direct thread's target from a contact (`DirectChatTargetFromContact`), what the AI model is told about people and threads (`ModelFacingJson`); the ports to the relay and to peers (`RelayClients`: `IRelayClient`, peer-direct history and chat blobs) and the relay's mailbox calls (`RelayMailboxClient` over HTTPS or Amp, signing with `RelayMessageSignPayload`; mocks in `lib/delivery/testing`); the control lane (`ControlLaneEnvelope`, `SqliteControlLaneSeenStore`); what a send of ours writes and puts on the wire (`OutboundMessage`: the row, the sealed payload, the envelope); what a transcript shows (`TranscriptAssembly`; the GUI draws it); attachment prepare; chat attachment policy (views, posters, suppression, the RAM plaintext cache) — features wire it to `lib/content` |
| `lib/calls/` | Call vocabulary (`CallTypes`, `CallLifecycleTypes`), control codec and its system-control family (`CallControlFamily`), session and media-key stores and what a call's rows say (`CallSessionQueries`: who is in it, a peer's roster applied), the media key exchange (`CallMediaKeyExchange`, its control-lane sends through a port), the calls on this device and what they show (`LiveCalls`: call state, media Status, path gates), the call's pure hop / migration logic (`CallHopAttachLogic`, `CallHopJoinLogic`, `CallHopPlan`, `SoftMigrateLogic`, `PeerCapsLogic`, `CallMediaStatusLogic`); the seat, the path policy, the planners' decisions and the adaptation policy are live's (`lib/live`, CR029 move 4c). No messaging include: messaging carries call control as a system-control family |
| `lib/broadcast/` | Live broadcast: join tickets, viewer ladders, relay media, broadcast RPC codec; the signed peer-announce feed (`PeerAnnounce*`, `Announce*`) |
| `lib/conversation/` | The conversation capability's lib (`pp_lib_conversation`, CR029 move 3): the groups' membership (step 3b) — the group's model and store ports (`GroupTypes`, `IGroupRosterStore`, `IGroupInviteLinkStore`; the SQLite ones the app's), the owner-signed roster and the signed changes on it (`GroupRosterStatement`, `GroupChange`, `GroupRosterRules`, G012, G018), the member check (`GroupRosterSync`, its codec and control family, G013), roles and presets (`GroupPermissions`, G017), the invite gate (`GroupInviteGate`; the inviter's standing through a port, filled from people by `GroupInviteStanding`), invite links and joins by link (`GroupInviteLink`, `GroupLinkJoin`, G021), the membership controls and their lines (`GroupMembershipCodec`, `GroupMembershipApply`, `GroupChangeLines`), the groups we are in (`LiveGroups`); a peer's DM (`PeerThreadLogic`); the thread-bound keys (step 3c) — a private chat's PSK (`PskSessionCoordinator`, E011, E020), a public 1:1 chat's device lock and auto-rekey (`PublicPskLockCoordinator`, E027), the epoch bump and pause (`EpochBumpCoordinator`, D014, D038), on delivery's sessions through `IThreadKeyState`; the receive pipeline's conversation steps (step 3d): the ingest classifier (`E2eIngestClassifier`, D013, a received message's place in its thread's numbering, over `ReplayWindow`) and the membership step (`InboundMembership`: a received membership control applied to the roster and the group's lines, what it leaves to send in `MembershipOutcome`, the groups a copy's sender shares with us) and the timeline step (`ThreadTimelineIngest`: a chat copy's sync state, its replay window and the classifier's run, then its commit — stored, a refused seq consumed, a private chat latched compromised, a newer app's seq closed; the tail's rule `AdvanceContiguous`, which messaging's chat sync uses too) and the direct and group bodies (`ThreadReceivePipeline`: a chat copy taken into its thread — found or opened, its sender admitted and checked, read under the pair's session, the timeline step in its turn, membership and a family's apply, the row stored with the app's steps on each side of its append through `IInboundRowSteps` (`common/thread`); a group copy opened through `IGroupCopyReader`; what it sets in `ThreadReceiveOutcome`); a live session's conversation reads (step 3e: `LiveSessionConversation` — the thread it lands in, `ResolveSessionThread`; a group's members now, `GroupMembersNow`; an account's standing in the group's session, `GroupStandingOf`; the port's implementation, `LiveSessionConversation`, over the catalog, people's contacts and the roster store); a peer-direct (Amp) request's chat (`PeerDirectRequestChat`: a blob request verified and its chat found from who signed it, `AuthorizeBlobRequest`; the signer's direct thread with us, end-to-end only, `RequesterDirectThread`, which history sync uses too; an attachment we sent in it, `SentAttachmentInThread`; serving stays messaging's `ChatBlobResponder`); and its stores in memory for tests (`InMemoryConversationStore`: threads and peer sessions over shared rows, as the app's SQLite stores; `InMemoryGroupStores`: rosters and invite links; `FakeLiveSessionConversation`: a live session's conversation; `pp_lib_conversation_testing`); the thread model and its ports are its `common/thread` (`pp_conversation_common`) |
| `lib/account/` | The account capability's lib (CR029 move 2c): the account-card locator (`ContactLocator`: the QR code and invite link carrying an Account ID, a nickname and the devices; [ACCOUNT_CARD § Locator](../contracts/ACCOUNT_CARD.md#locator-qr-code-invite-link)) |
| `lib/pricing/` | Initiation billing (codec, store) and the system-control families billing and payment promises ride (`PricingControlFamilies`); the payment promise itself is pp-cpp-core's `core/payment/` |
| `lib/posts/` | Public posts ([social-posts](../../projects/social-posts/DESIGN.md)): entries and head statements (`PostEntry`: canonical bytes, hash, sign / verify, chain, fork), kind bodies and protocol limits (`PostBodies`, `PostTypes`), the post store's port (`IPostStore`: entries with forks and stubs, heads, the device's own lane; SQLite in `lib/storage`), the device's writer (`PostAuthor`). Keys come from callers; no lib peers |
| `lib/content/` | The profile's content store ([C012](../../projects/content-cas/DECISIONS.md#c012--module-home-stay-in-messaging-until-public-cas-has-a-second-owner)): content-addressed private and public realms (`CasStore` over the `IObjectIndex` port, `CasTypes`; the SQLite index is `lib/storage`'s), the library (`CasLibrary`), private content by hash (`PrivateContent`); its functions take the profile's `CasStore`, which the profile session opens (`ProfileData`) and the conversations hub lends out. Messaging's lib never includes it: features wire attachments to it (`domain/attachments/AttachmentContent`, `ChatBlobContentSource`) |
| `lib/net/` | HTTP client and the Brief backend's own clients: registration, directory, blobs, the locker, push devices, client compat; the relay API's signed header (`RelayApiSignPayload`). No messaging types: the relay's message client is delivery's |
| `lib/media/` | The media capability: devices (`MediaDeviceArbiter`: a device thread per family, budgets, the SDL3 backend; the OS audio session `AudioSession`, held by each live user, `VoipHold`), hardware codecs (`IVideoCodec`, the platform's, behind `GuardedVideoCodec`), the media engine (`MediaEngine`: capture, encode, send / receive, decode, play; per-session, L016). It applies `MediaTargets` and reports `MediaEngineHealth` (`common/media_engine`); the policies are the features'. Behind the headless session port in `common/media_engine` (`IMediaSessionEngine`, `MediaPacket`) through `MediaEngineAdapter` (live-sessions S3) |
| `lib/call_audio/` | Calls' sounds: the ringtone and the caller's ringback (`CallRingtone`, `Ringback`), on a media speaker lease |
| `lib/voice/` | Voice messages (messaging): record and play a clip as Ogg Opus (`VoiceRecorder`, `VoicePlayer`, `OggOpus`, `VoiceFile`), the touch-and-hold gesture, their audio session (`VoiceAudioSession`) |
| `lib/scan/` | QR scanning (the app's): one camera scan at a time and the decoder (`QrScanner`, `QrDecode`), for `gui/scan` |
| `lib/ai/` | LLM client, turn types, parsers, payload plan builder; turn planning and the Brief turn runner (`TurnPlanner`, `BriefTurnRunner`); tool permissions and their prompt (`ToolPermissionPolicy`, `ToolPermissionPrompt`, `ParkedApproval`); `conversation/`, `mcp/` and `tools/` (web search, MCP tool adapters, the registry built from them) sublibs |
| `lib/ui/` | Product shell: theme, catalogs, input, context menu, `ShellLayout`, `ShellInterruption`, `ShellGestureAxis`, calendar/form helpers, `UiEditSession`, chat widget config builders |

Window host / Backend / overlays: `foundation/platform/ui/` (not a lib peer).

Module maps: [`src/foundation/README.md`](../../src/foundation/README.md), [`src/lib/README.md`](../../src/lib/README.md).

**Lib rule:** `net` must not link `people`/`messaging`; `ai` must not link concrete messaging stores; cross-peer needs go through `common` contracts and `feature` wiring.

Amp L1–L3 + link are FetchContent [`pp-cpp-amp`](https://github.com/people-post/pp-cpp-amp) targets (`pp_amp_l1` … `pp_amp_link`). The mesh on top of it — host, ports, reachability, L4 protocols — is FetchContent [`pp-cpp-mesh`](https://github.com/people-post/pp-cpp-mesh) (`pp_mesh`, namespace `pp::mesh`, `#include "mesh/…"`), composed by `feature/` and `app/`. App code spells it `mesh::X` (`common/MeshAlias.h`); `common/` / `foundation/` / `lib/` may include only its vocabulary, `mesh/types/` (`pp_mesh_types`, via pp-cpp-core's `pp_core_types`). See [MESH.md](MESH.md).

## Forks and their glue

RmlUi is a hard fork in [`pp-cpp-ui`](https://github.com/people-post/pp-cpp-ui) (`rmlui/`); Amp L1–L3 + link are [`pp-cpp-amp`](https://github.com/people-post/pp-cpp-amp) (both FetchContent). Their product glue:

| Path | Role |
|--------------|------|
| `foundation/platform/ui/gl/` | Mobile GL lifecycle helpers |
| `foundation/platform/ui/renderer/` | Product overlays (loupe, call video tiles) |
| `foundation/platform/ui/host/` | `BrowserHost` product `Backend::*` bootstrap |

Product UI composition (`ShellHost`, `DocumentLoader`, `RmlMount`) lives under `src/gui/shell/` ([F008](../../projects/feature-layer-reorg/DECISIONS.md#f008--gui-layer-above-feature)).

## Domain subfolders

`src/domain/` has no modules of its own: each one moved with its capability ([`src/domain/README.md`](../../src/domain/README.md)
lists where). Its `CMakeLists.txt` only keeps the app's aggregate `pp_domain`, which `pp_feature` links:
`pp_core_net_registration` (pp-cpp-core), `pp_node_hosting` (pp-node), `pp_live_transport` and, outside headless
builds, `pp_core_people_peers`, `pp_messaging_attachments`, `pp_delivery`. The app's probes (`pp-app-probe`,
`pp-call-probe`) are in `src/app/probes/`; the node's tools are pp-node's.

## Feature subfolders

Module map, dependency rules, and test placement: [`src/feature/README.md`](../../src/feature/README.md).

| Path | Contents |
|------|----------|
| `feature/settings/` | Settings apply logic (no conversations/gui deps) |
| `feature/delivery/` | Delivery's feature level (`pp_feature_delivery`, CR029 move 2b): `RelayAccess` — the backend's clients, My relays (`MyRelaysWorkflow`), the relays' identity pins, the push bindings (`PushDeviceCoordinator`); relays only: it asks the account's registrations through `AccountRegistrations` (CR029 2c); the profile session (`ProductStack`, in messaging's `SessionRuntimes`) owns it, the conversations hub borrows it and fills its ports. `DeliveryHost` — the outbox, the control lane, relay grants, recipients' relays, our relay inboxes' polls and the preferred relay's health; messaging's `MeshDeliveryOrchestrator` owns it and fills its ports (the transports, the receive pipeline, a send's outcome on its row). `PeerAccess` — reaching peers directly: the peer links behind the address-disclosure gate, direct chat and the account cards over them, the dial book (contacts, directory nodes, seeds, DHT answers, ranked for this device), the warm marks (`PeerWarmMarks`); the orchestrator owns it and fills its ports (an inbound envelope, an account's devices), and the hub decides whose endpoints go to it (CR018). `LinkStatus` — the status line's state from the OS network and our relay's polls; the session owns it, the hub borrows it and tells it |
| `feature/account/` | The account capability's workflows (`pp_feature_account`, CR029 move 2c): our own account (`OwnAccount`: our card, devices and linking, the locker and a restore, our profile — multi-device M021, M023, M027), the account locker (`AccountLockerWorkflow`), our profile icon (`OwnProfileIconSync`), the people we know (`KnownPeople`, which does not reach `OwnAccount`: contacts and the peers whose cards we hold, kept fresh — profiles from the directory, the contact page's Refresh, their photos, contact cards, the directory's lookup cards, where cards are asked) and its workflows (`ContactRefreshWorkflow`, `ContactCardExchange`, `ContactProfileRefresh`), the directory search (`PeopleSearch`, over `PeopleSearchSources`), the account's registrations with providers (`ProviderRegistrations`, profile-model PM014: today at our relays — the preferred relay's and our other relays' — answering delivery's `AccountRegistrations`); the profile session (`ProductStack`, in messaging's `SessionRuntimes`) owns them, the conversations hub borrows them and fills their ports |
| `feature/conversation/` | The conversation's feature level (`pp_feature_conversation`, CR029 move 3, step 3b): the groups' membership workflows — a group's membership (`GroupMembershipWorkflow`), invite links (`GroupInviteLinkWorkflow`, G021), a batch of invites (`GroupInviteBatch`); what they send and the inbox's notice go to messaging through `IGroupMembershipMessaging`, which the conversations hub fills (`HubGroupMembershipMessaging`, over the delivery orchestrator); the hub owns them. Admission (step 3c): who gets a relay grant (`RelayGrantPeers`, MR005; the grants are delivery's `RelayGrantCoordinator`) and the stranger hold (`StrangerHold`, B236). After a received membership control (step 3d): what the hub has the workflow send (`FollowUpMembershipAfterIngest`) |
| `feature/conversations/` | Conversations hub, chat on delivery (chat history and chat blobs over the mesh, `PeerTransports`, on delivery's `PeerAccess` links); what the app's profile session (`ProductStack`) owns and the hub borrows: the profile's stores and data objects (`ProfileData`) and the runtimes on each profile (`SessionRuntimes`); never includes calls / broadcast / call_media, and names none in its API (a participant's *live session*, a *wake for a participant*, CR029 move 2d) — the hub reports its lifecycle to its one listener (`HubLifecycleListener`: the session), which runs them, and brings the mesh up and down (the hub keeps attaching its own transports) |
| `feature/presenters/` | The app's headless presenters (`pp_feature_presenters`, CR019): `ChatPresenter`, `CallPresenter` and their text (`SessionListText`, `SessionMenu`, `GroupEventText`); only app/ and gui/ include them |
| `feature/product/` | `ProductStack` (`pp_feature_product`): the profile session (CR029 move 2a) — owns the profile's stores and data objects (`ProfileData`) and the runtimes that run on each profile (`SessionRuntimes`: our relays, the status line, the account's registrations, our own account, the people we know, the system-control registry, people's key stores and, per profile, the key resolver and the directory nicknames), which the hub borrows; owns the mesh (`ProductMesh`, built for the profile's role over `domain/node`, its mechanics, read by the hub as its `HubMeshOwner`), the session's mesh part (`SessionMesh`, step 2a-4: when the mesh comes up and goes down, the decisions on it, what calls borrow, the foreground's UDP socket check) with the mesh's glue only the app uses (`MeshConnectivityWiring`: the reach inputs, the hop policy and its feed; `MeshNetworkReaction`: the mesh's side of a network change; move 2d), the Brief LLM token's renewal (`BriefLlmTokenRenewal`, move 2d: the app's AI credential, renewed while messaging runs) and the hub (its messaging part), and runs the lifecycle (step 2a-3): the hub reports its points to the session (`HubLifecycleListener`), which runs its participants (`SessionParticipant`: calls, `CallsParticipant`, then broadcast, `BroadcastParticipant`) at each, in reverse on the way down; where messaging meets AI (`MessagingTools`) and the people picker (`MessagingPeoplePickerPorts`); only app/ and gui/ include it |
| `feature/live/` | Live's feature level (`pp_feature_live`, live-sessions S3, LS001): the live-session engine calls and broadcast compose — so far the session (`LiveSession`: the engine's start and stop, its one key ring, the participants' liveness clocks; calls' `CallMedia` holds one) and its handle on the media engine (`LiveEngineHandle`) over media's session port; a relay seat's data plane (`LiveFrameChannel`, on published views and closable send ports) and the seat itself (`LiveRelaySeat`: the attach, the frame reader, the subscriptions, the loss watch); a session's two paths (LS003 3), each asking the product's `ILivePolicy`: the pair path (`LivePairPath`: the connect sequence, its Diag lines `LiveConnectDiag`, the receive side, the key wait, the upgrade's, the standby's and the re-anchor's schedules, the TX-only escalation's once) and the relay path (`LiveRelayPath`: the migrate flight and its generation, the attach wait, the seat taken and kept and its recovery loop, the announce, the seat's streams, the participants' liveness step); this device's side of every session (`LiveDevice`: the media seat, the pair doorway `LiveDoorway`, the relay view; built by `ProductStack`, lent to calls); every part passive (LS006: no runner; the products' runners host the sessions they create), headless (LS005), naming no product; its test library `pp_live_testing` (`testing/`: the deterministic fake-network simulator, live-sessions S2) for live's, calls' and broadcast's tests |
| `feature/calls/` | Call session (`pp_feature_calls`); delivery via ports |
| `feature/broadcast/` | Live broadcast (`pp_feature_broadcast`): `BroadcastHub`, viewer / broadcaster workflows; `BroadcastServices` (the announce feed, publisher, notifications and ticket server on the mesh's ports — `AmpPeerAnnounceTransport`, `AmpBroadcastTransport` on pp-cpp-comms' `PeerPort`, their wire and round trip in `BroadcastRpc.h`); never includes calls / conversations (sibling, [media-client-layers L001](https://github.com/people-post/pp-cpp-comms/blob/main/projects/media-client-layers/DECISIONS.md)) |
| `feature/ai/` | AgentSessions (one AgentSession per conversation) and AiTurnPool (threads for AI turns), AgentSession (the agent's runner), TurnExecutor (runs a plan's tools, people included), UI ports |

Feature module libraries stay acyclic. Conversations invoke AI through `AgentInboundPorts` (app-filled); `pp_feature_conversations` does not link `pp_feature_ai`. Calls invoke delivery through `CallDeliveryPorts` (hub-filled) and reach the conversation a call belongs to through its `ILiveSessionConversation` (CR029 move 5); `pp_feature_calls` does not include conversations:

```
settings
ai/tools → ai
calls
conversations → calls
```

Feature modules use domain modules directly (`conversations → domain/registration`; `product → domain/node`, for the mesh it builds for the profile's role; `calls → domain/transport`).

## GUI subfolders

Module map: [`src/gui/README.md`](../../src/gui/README.md).

| Path | Contents |
|------|----------|
| `gui/` | Shared presenters (settings, call, pin, emoji, badges, flow, …) |
| `gui/shell/` | ShellHost, mount, shell ports |
| `gui/contacts/` | Contacts + people-picker |
| `gui/chat/` | ChatController, its parts (AgentTurnController, ChatMenus, ChatPeerSheet) + screen helpers |

`pp_gui` links `pp_feature_*` (and lib/foundation as needed). Feature must not link or include `gui/`.

**The view library.** `pp_gui_view` holds the `src/gui/` sources whose include closure stays inside `gui/` and `lib/ui/` (gestures, layout, data models, pure rules) and links only the UI engine and the base; `pp_gui` links it. The sources are `PP_GUI_VIEW_SOURCES` in `src/gui/CMakeLists.txt`; the files stay where they are and keep their `gui/…` includes. Their tests live in `src/gui/tests/view/` and build as `pp_browser_gui_view_test`, without the feature layer: `cmake --build build --target pp_browser_gui_view_test`. Two checks keep the list honest: `pp_gui_view_closure_check` (links the whole archive with only its own libraries, so a source that needs `pp_gui` or a feature fails on every platform) and the `gui_view_includes` ctest (`scripts/check/check_gui_view_includes.py`; no include chain into `lib/`, `domain/`, `feature/`). A view file that now needs those layers moves back to `pp_gui`, and its view tests back to `src/gui/tests/`.

Cross-controller wiring (tool registration, tab ticks) lives in `src/app/`. Settings uses only `SettingsCommands` (declared in `feature/settings/`, bound on `SettingsController` from app) — no `BindMessaging`. Contacts/people-picker chat navigation uses injected `ChatSessionPorts` (filled from `ChatController` in app) without reversing the link graph.

## CMake targets

| Target | Layer |
|--------|-------|
| `pp_common` | common (FetchContent) |
| `pp_core_*` | pp-cpp-core's modules (`pp_core_base`, `pp_core_types`, … `pp_core_net`), added from its pin |
| `pp_foundation_*` | foundation modules under `src/foundation/` |
| `pp_foundation` | foundation aggregate (`INTERFACE`) |
| `pp_lib_*` | lib peers under `src/lib/` (or a capability folder's `src/lib/`) |
| `pp_lib` | lib aggregate (`INTERFACE` in [`lib/CMakeLists.txt`](../../src/lib/CMakeLists.txt); peers for this build) |
| `pp_amp_l1` / `pp_amp_l2` / `pp_amp_l3` / `pp_amp_link` | Amp (FetchContent pp-cpp-amp) |
| `pp_base` | convenience product stack (`INTERFACE` = foundation + Amp + `pp_lib`) |
| `pp_feature_*` | feature — one static library per module folder |
| `pp_feature` | feature aggregate (`INTERFACE`) |
| `pp_gui` | gui layer aggregate (presenters + shell) |
| `pp-dude` | app executable (defined in [`src/app/CMakeLists.txt`](../../src/app/CMakeLists.txt)) |

Foundation/lib module tests compile to one executable per folder (e.g. `pp_browser_people_test`). Feature module tests use a `pp_browser_feature_<module>_test` prefix.

Fork product profiles: pp-cpp-ui `PpCppUi.cmake`. Shared `third_party` wiring: `cmake/dependencies.cmake` (this tree's), after pp-cpp-core's `cmake/PpCoreDependencies.cmake` (curl, zlib).

## Test placement

- Fork-level RmlUi tests live in pp-cpp-ui `rmlui/Tests/` and run in that repo’s CI (`PP_UI_BUILD_TESTS`), not under pp-browser ctest.
- Mesh tests live in pp-cpp-mesh (`tests/`, its CI); pp-browser's tests that drive the mesh use its harnesses (`pp_mesh_testing`, `mesh/testing/…`).
- Keep integration and environment-heavy **pp-browser** tests outside the fork when they span app layers; colocate module unit tests under the owning module’s `tests/` and `src/feature/.../tests/`.
- Place a test with the **highest layer it includes or links** (foundation/lib tests must not depend on `pp_feature`).
- Module `CMakeLists.txt` files add `tests/` subdirectories when `PP_BUILD_TESTS` is on.
- Tests in a capability folder are labelled `capability:<name>` (`ctest -L capability:people`), set by the folder.

## Includes

Include roots: `${CMAKE_SOURCE_DIR}/src`, and each capability folder's `src/` (public on its targets). Use
layer-prefixed paths, the same in either root:

```cpp
#include "common/ValueJson.h"
#include "foundation/data/Config.h"
#include "lib/people/ContactsStore.h"
#include "gui/chat/ChatController.h"
#include "app/Application.h"
```

Fork public APIs use their upstream include style (`<RmlUi/...>`, `<amp/...>`), with include roots from platform ui / Amp PUBLIC dirs; sibling libraries use their prefix (`"common/…"`, `"crypto/…"`, `"amp/…"`, `"mesh/…"`).

### Prefer include over forward declaration

When a type lives in a **legal dependency** (same layer / lower layer / allowed feature-module edge), **`#include` its header** rather than forward-declaring it. Forward declarations are for cycle-breaking and illegal upward edges — not the default for every pointer or reference member.

| Prefer `#include` when… | Prefer forward declare when… |
|-------------------------|------------------------------|
| The type is in a lower layer (`feature` → `lib`/`foundation`/`common`, `app` → …) | Including would create an **upward** or **cyclic** edge |
| The type is on an **allowed** same-layer / intra-feature edge | Incomplete type is enough **and** the include would force a forbidden module edge |
| You need the full definition for members, nested types, or `sizeof` | Breaking a temporary compile cycle while a ports/DTO extraction is planned |

Examples: feature/app headers that hold `SessionStore*` should `#include "foundation/data/SessionStore.h"`, not `class SessionStore;`. Do **not** forward-declare lower-layer types just to keep a header “lean.”

Still keep headers focused: avoid pulling unrelated heavy trees when a small `*Types.h` / ports header already exists (e.g. `SettingsCommands`, `ChatSessionPorts`).

### L4 protocols: `serve/` and `client/`

An Amp L4 protocol folder in pp-cpp-mesh (`l4/<protocol>/`, `dht/`, `discovery/`, `reachability/dial_back/`, `reachability/punch/`) keeps **shared wire types and pure decisions at its root** and splits the two ends of the protocol into sub-folders, so node-side code is easy to tell from the attaching side:

| Folder | Holds | Naming |
|--------|-------|--------|
| `<protocol>/` | Wire types, frame codecs, pure decision logic both ends use | `<Protocol>Types.h`, `<Protocol>Logic.*` |
| `<protocol>/serve/` | The side that answers inbound requests (what a node hosts) | `<Protocol>Server` (+ its state machines) |
| `<protocol>/client/` | The side that dials out and uses the service | `<Protocol>Client` (request / response), `<Protocol>ClientCoordinator` (session state), `I<Protocol>Client` / `Amp<Protocol>Client` (port + adapter) |
| `<protocol>/Amp<Protocol>` | Only when both ends share state — DHT record store, directory config, punch candidate addresses: a thin owner that composes the server and client | `AmpDhtProtocol`, `AmpDirectoryProtocol`, `AmpPunchCoordinator` |

Say **serve / server** for the answering side — not "host" (MeshHost, host sessions and `host_*` flags already mean other things). A client may use a co-located server directly (e.g. the media_relay local hop); the server never reaches into the client. Otherwise `MeshHost` owns the two ends directly (media_relay, circuit, dial-back). `call_media` is not split: both ends of a 1:1 media leg are peers running the same session.

### Type names by role

Prefer a role suffix that matches the type's job. Do **not** add a new `*Service` unless it is a long-lived kernel capability with no better word (`LocalizationService` is an existing exception).

| Role | Suffix / name | Examples / home |
|------|----------------|-----------------|
| App/domain capability | `*Engine` | `ProfileSecretsEngine` (pp-cpp-core) |
| Platform bootstrap hooks | `*Hooks` | `PlatformHooks` |
| Product assembler | `*Hub` | `ConversationsHub` |
| UI-safe surface | `*Facade` | `ConversationsFacade` |
| Durable state | `*Store` | thread/CAS/contacts stores |
| Outbound I/O port | `*Client` | `IRelayClient`, blob/history clients |
| Org HTTP client bag | `OrgBackendClients` | `OrgBackendClients.h`, `CreateOrgBackendClients`; the relay's mailbox client is delivery's (`RelayMailboxClient` over a transport; `HttpRelayClient` over HTTPS) |
| Mesh L4 protocol | `*Protocol` | `AmpDhtProtocol`, `AmpDirectoryProtocol`, `AmpDialBackProtocol` |
| L4 protocol ends | `serve/*Server`, `client/*ClientCoordinator` | `MediaRelayServer` / `MediaRelayClientCoordinator`, `CircuitRelayServer` / `CircuitClientCoordinator`, `DhtServer` / `DhtClient` — [§ L4 protocols](#l4-protocols-serve-and-client) |
| Reachability engine | `*Engine` | `ReachabilityEngine` |
| Feature Amp adapter | `*Transport` | `AmpDirectChatTransport`, `AmpChatBlobTransport`, … |
| Delivery plane | `*Orchestrator` | `MeshDeliveryOrchestrator` |
| Multi-step product flow | `*Workflow` | `ChatSyncWorkflow`, `AttachmentFetchWorkflow`, `GroupMembershipWorkflow` |
| Session state machine | `*Coordinator` / `*Manager` | calls stack (prefer these over `*Service`) |
| UI→functional edge | `*Ports` / `*Commands` | settings/CAS commands |

In one line: Hub owns, Facade exposes, Store persists, Client speaks I/O, Protocol/Transport speaks Amp, Workflow orchestrates product steps, Engine is an app/domain capability.

- **Dual names across layers can be intentional** (domain `CasLibraryRow` vs settings port `CasLibraryItemView`): match the vocabulary of the layer you are in; do not invent aliases.
- **Docs name paths** (`CasLibrary.h`, `CasLibraryCommands.*`) rather than restate full signatures that rot. The headers on disk are the names; check them before writing call sites.
- **App wiring stays thin** (readiness + deps only); orchestration goes in `feature/` / `lib/`, so a rename stays local.

### Free-function module names

Prefer a **topic / capability** filename (`AttachmentFetch`, `ShellLayout`, `ChatAttachmentPrepare`, `ChatBlobRequest`, `RegistrationClient`, `BlobQuota`) over `*Util` / `*Helper` grab-bags. Keep `*Codec` / `*Json` / `*Cache` when that is the job. Rare `*Util` is OK for small pure shared bags (`CryptoUtil`, `PeerIdUtil`). One file is about one capability. Place by layer ownership; merge only within one capability, never "one Utilities.cpp per folder". Nest helpers under an owner type only when that type is the sole caller.

### Function and file size

- **Keep functions shallow, one job each.** As a rule of thumb, don't grow a function past ~80–100 lines or nest deep branching / lambdas when a named helper would clarify the steps. Orchestrators (`Wire`, `Build*`, phase hooks) call helpers; don't re-inline multi-step setup into one function. Extract when you touch the area; no repo-wide rewrite.
- **Don't split one class across `.cpp` files for size.** Prefer named helpers in the **same** translation unit, or a **new type** with a clear role (`*Ports`, `*Coordinator`, logic in `lib/`). Don't add another `.cpp` that only implements more methods of an existing class (inbound call-control arms live in `CallSessionManager.cpp`).

## Open layout work

Remaining moves and their history: [`projects/feature-layer-reorg/`](../../projects/feature-layer-reorg/) ([CURRENT_STATE](../../projects/feature-layer-reorg/CURRENT_STATE.md)).

## Related

- [TESTING.md](TESTING.md) — tiers mapped to these layers; push-down seams; where suite ledgers live
- [TEST_STRATEGY.md](../ops/TEST_STRATEGY.md) — purpose IDs, CI ladder, inventory
- [HARD_LAB.md](https://github.com/people-post/pp-node/blob/main/packaging/pp-node/HARD_LAB.md) — Tier C forced-hop / impairment ladder (design)
