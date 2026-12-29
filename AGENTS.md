# Agent guide for pp-dude

Read the [common agent guide](https://github.com/people-post/pp-specs/blob/main/agents/COMMON.md) first. This file adds
what is specific to this repository.

## What this repository is

The PP app ([naming](docs/ui/PRODUCT_BRANDING.md)): a native, AI-centric shell for Linux, Windows, macOS, Android and
iOS, on SDL3 + OpenGL 3 and a UI engine forked from RmlUi (pp-cpp-ui, changed by pp). It owns the product: the
window shell and screens (`src/view/`, `src/present/`, `assets/`), the AI client and its turn pipeline (`src/ai/`,
`src/ai/hub/`), the app's storage and platform code, the capabilities still here (`capabilities/<name>/`), the
app's contracts and the app release. The source is in layers, `app → gui → feature → domain → lib → foundation → common`
([SRC_LAYOUT.md](docs/architecture/SRC_LAYOUT.md)). The UI engine, the mesh, the shared capabilities and the comms
modules are libraries below it: they change in their own repositories and are pinned here.

## What it builds on

Every library is pinned in [`cmake/PpPins.cmake`](cmake/PpPins.cmake), one `pp_pin` line each; `cmake/Pp<Lib>.cmake`
adds it with its options.

- **pp-cpp-common** (runtime, JSON, logging), **pp-cpp-crypto** (sodium, ML-KEM / ML-DSA, BoringSSL, the PeerId:
  [MESH_IDENTITY.md](docs/architecture/MESH_IDENTITY.md)), **pp-cpp-third-party** (SQLite, zlib, googletest).
- **pp-cpp-mesh-types**, **pp-cpp-amp** (the Amp links) and **pp-cpp-mesh** (the mesh host, reachability, DHT,
  directory, relays; `mesh::` in app code): [MESH.md](docs/architecture/MESH.md),
  [NETWORKING.md](docs/architecture/NETWORKING.md).
- **pp-cpp-core**: base, product, people, payment and net, with curl.
- **pp-cpp-comms**: the records' modules, content to messaging and net_binding.
- **pp-cpp-realtime**: live and calls; it adds **pp-cpp-media** (the devices, codecs and media engine; Opus from
  pp-cpp-third-party). The joins between calls and the records, and between voice messages and media's devices, are
  this tree's [`modules/calls_binding`](modules/calls_binding/) and [`modules/voice_binding`](modules/voice_binding/)
  (pp-specs DG014).
- **pp-node**: its library `pp_node_hosting` for the node role; the `pp-node-standalone` target builds pp-node from its
  own root, on this tree's set.
- **pp-cpp-ui** (the UI engine: [RMLUI_UPSTREAM.md](docs/architecture/RMLUI_UPSTREAM.md)) and **pp-cpp-sdl** (SDL3,
  SDL3_image).
- **pp-specs**: the shared contracts' frozen vectors, for the tests.

Other vendored code is in [`third_party/`](third_party/). To build with a local checkout of a library:
`-D<PREFIX>_SOURCE_DIR=<path>` or `-DPP_SIBLINGS_DIR=..` ([BUILD § Pins and sibling builds](docs/ops/BUILD.md#pins-and-sibling-builds)).

A third-party component (vendored code, a font, an icon, a sound, code taken from another project) is listed in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) and [`third_party/UPSTREAM.json`](third_party/UPSTREAM.json) in the
pull request that adds, changes or upgrades it, with its full licence text (pp-specs cpp-source-layout CS023).

## Docs

- [docs/README.md](docs/README.md): the map of `docs/` by tier (architecture, contracts, ui, ops), and which repository
  holds which doc.
- [projects/README.md](projects/README.md): projects in flight and done; status in each `CURRENT_STATE.md`; finished
  ones in [`projects/_archive/`](projects/_archive/README.md). A capability's docs are in `capabilities/<name>/docs/`.
- Read first: [ARCHITECTURE.md](docs/architecture/ARCHITECTURE.md), [SRC_LAYOUT.md](docs/architecture/SRC_LAYOUT.md),
  [COMPONENTS.md](docs/architecture/COMPONENTS.md), [UI_FUNCTIONAL_BOUNDARY.md](docs/architecture/UI_FUNCTIONAL_BOUNDARY.md),
  [THREADING.md](docs/architecture/THREADING.md), [COMPATIBILITY.md](docs/contracts/COMPATIBILITY.md) and
  [BUILD.md](docs/ops/BUILD.md).
- [REVIEW.md](REVIEW.md): what a reviewer flags first here.

## Build, test and checks

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Platforms, the node, Android and iOS: [BUILD.md](docs/ops/BUILD.md). Tests: [TESTING.md](docs/architecture/TESTING.md)
(design as oracle, promote a failure to the cheapest tier) and [TEST_STRATEGY.md](docs/ops/TEST_STRATEGY.md)
(deterministic tests, temp SQLite dirs on Windows).

- **Before a pull request, run every step of the `lint` job** in `.github/workflows/build.yml`
  ([BUILD § Lint](docs/ops/BUILD.md#lint)). Formatting needs exactly clang-format 23.1.5
  (`./scripts/check/check_format.sh`, `--fix` to apply); the release relay id check's self-test needs `PP_SPECS_DIR`
  from `scripts/dev/pp_specs_at_pin.sh`.
- **CI builds Release** on Linux, Windows and macOS, and compiles iOS and Android: Debug-only asserts do not run in
  CI, and Release can expose dangling reads that Debug hides.
- **The `sanitizers` job is required** (stricter than the common suggestion): every test under ASan + UBSan, with
  LSan, on Linux and Clang (`-DPP_SANITIZE=address,undefined`). A report there is a bug, not a flake; one in a library
  goes to that library. For a change to threads or shared state, also run TSan locally
  ([BUILD § Sanitizer builds](docs/ops/BUILD.md#sanitizer-builds)).
- **Only this repository's tests run here:** pp-cpp-core's, pp-node's and the other libraries' tests are off in this
  build ([BUILD § Tests](docs/ops/BUILD.md#tests)).

## Rules here

- **Compilers refuse different things.** Warnings are errors (`PP_WARNINGS_AS_ERRORS`). macOS CI is Apple clang with
  `-Werror` and catches what GCC misses, such as unused private fields. MSVC (`/W4 /WX`) refuses POSIX names such as
  `getpid`. The Windows app targets Windows 7 today (`_WIN32_WINNT=0x0601` in the top-level `CMakeLists.txt`).
- **Platform code** lives in platform files (`*_Win32`, `*_Android`, … or `src/platform/`), never behind an
  `#ifdef` elsewhere ([PLATFORM_CODE.md](docs/architecture/PLATFORM_CODE.md)). A PR or issue about one platform carries
  `platform:linux`, `platform:macos`, `platform:windows`, `platform:ios` or `platform:android` (several if several,
  none if all): where the symptom or the change is, not where it was found.
- **Pins.** pp-dude is at the top of the dependency chain. Its pins move in batches at the start of a release cycle,
  all pending releases at once; a user-visible change, or a security, crash or data fix, may move alone. A pinned tag
  is on the dependency's `main`. On a release branch, `check_release_pins.sh` holds the pp-node and pp-ledger pins to
  library release tags (`lib-vX.Y.Z`), never a candidate, dev tag, branch or commit.
- **Pinning ahead of pp-node** (pp-specs DG012). pp-node's library is not released only to move pins, so a lower tag
  may be pinned here before pp-node's own list takes it, on a proof: run pp-node's `proof.yml` from its `main` on the
  pinned `lib-v` tag and exactly this set (`-f set='<repo>=<tag>@<commit> …'`), and add the lines its last job prints
  to [`cmake/PpNodeProofs.txt`](cmake/PpNodeProofs.txt), with the date, in the pin pull request.
  `scripts/check/check_node_set.py` (the lint job) refuses a set that differs from the `lib-v` tag's own list on a
  repository both pin with no record that matches it (a green proof of that tag and commit, each repository at the tag
  used here and the commit it names now), and a tag older than any pinned library asks for. A release branch, and the backport
  bot's branch for one, takes no record: it ships the set its `lib-v` tag lists. `pp-node-standalone` and the lab's node image build on this set.
- **Deprecate with a doc comment, never `[[deprecated]]`:** this tree and its libraries build with `-Werror`, so the
  attribute turns a pin move into a forced code change.
- **Released apps keep working.** Wire compatibility with released apps holds, and every in-range app version keeps
  working against the relay ([COMPATIBILITY.md](docs/contracts/COMPATIBILITY.md)). A release branch takes fixes only
  ([RELEASE § Release branches and backports](docs/ops/RELEASE.md#release-branches-and-backports)).
- **The relay contract has two sides:** read the relay's own spec as well as
  [SERVICE_ENDPOINTS.md](docs/contracts/SERVICE_ENDPOINTS.md) before relying on relay behaviour; the relay's
  maintainers review a change to what the app expects.
- **Public repository, private relay deployment.** Write contracts here (formats, endpoints, vectors, what a client
  does) and say "the relay's deployment" for the rest: secret names, cloud permissions, which function reads what,
  infrastructure repositories, who holds which operator key. `scripts/check/check_private_infra.sh` fails on them; its
  allowlist is empty.
- **Startup has two entry points.** A change to bootstrap, registration, restore, device linking or the account's
  network gates is checked in both `src/app/Application.cpp` and `src/app/probes/app_probe/main.cpp`: the lab probe
  drives `ProductStack` without `Application`. Run the affected app-lab scenarios and say in the PR which were not run.
- **Layers and capability order** ([SRC_LAYOUT.md](docs/architecture/SRC_LAYOUT.md)): `check_capability_edges.py`
  fails on a new edge; when you cut one, lower its line in `capability_edges_allowlist.txt`. No new `::Instance()`
  coupling between UI controllers and no functional writes to `ShellHost::State()`
  ([UI_FUNCTIONAL_BOUNDARY.md](docs/architecture/UI_FUNCTIONAL_BOUNDARY.md)); only the owner destroys a child
  ([OWNERSHIP.md](docs/architecture/OWNERSHIP.md)); lower peers name no higher peer's concepts
  ([COMPOSITION_VOCABULARY.md](docs/architecture/COMPOSITION_VOCABULARY.md)). Names and code shape:
  [SRC_LAYOUT § Type names by role](docs/architecture/SRC_LAYOUT.md#type-names-by-role). Extend existing patterns
  (`ChatController`, `DataModelHost`, `SettingsCommands` ports) before adding frameworks.
- **Headers on disk win** for symbol names: layer moves and renames leave stale names in docs and PR text.
- **UI and AI output** follow [UI_DESIGN_SYSTEM.md](docs/ui/UI_DESIGN_SYSTEM.md),
  [RML_PROFILE.md](docs/ui/RML_PROFILE.md) and [RCSS_PROFILE.md](docs/ui/RCSS_PROFILE.md); unsupported RCSS only shows
  as a parse error at runtime. The prompt text is built in `src/ai/PromptBuilder.cpp`.
- **Settings rows:** adding or moving a control also updates `tests/data/settings_phone_rows.txt`,
  `tests/data/settings_row_checklist.txt` and the high-risk handler counts in `tests/settings_layout_parity_test.cpp`.
  Run the screen test binary with `--gtest_filter='*Settings*'` to cover the row and layout contracts.

## Common tasks

| Task | Where to look |
|------|---------------|
| A format change (wire, signed bytes, HTTP, the relay's data) | [COMPATIBILITY.md](docs/contracts/COMPATIBILITY.md), [projects/release-compatibility/](projects/release-compatibility/) |
| Default chat UI | `assets/samples/window_shell.rml`, `assets/views/home.rml`, `assets/views/chat.rml`, `src/present/chat/ChatController.cpp` |
| Window shell, layout, theme | `src/view/shell/ShellHost.*`, `assets/themes/base.rcss`, [WINDOW_SHELL.md](docs/ui/WINDOW_SHELL.md), [WORKING_SET_PANEL.md](docs/ui/WORKING_SET_PANEL.md) |
| App entry, bootstrap, config, profiles | `src/app/Application.cpp`, `src/app/main.cpp`, `src/app/Bootstrap.*`, `src/config/`, [DATA_LAYOUT.md](docs/contracts/DATA_LAYOUT.md), [CONFIGURATION.md](docs/ops/CONFIGURATION.md) |
| AI turns, structured replies, agent conversation | `src/ai/` (`TurnPlan.*`, `StructuredTextParser.cpp`, `PromptBuilder.cpp`), `src/ai/hub/` (`AgentSession`, `TurnExecutor`), [AGENT_CONVERSATION.md](docs/ui/AGENT_CONVERSATION.md) |
| Friend search from the AI | `src/product/MessagingTools.cpp`, pp-cpp-comms' account hub; planner rules in `src/ai/PromptBuilder.cpp` |
| QR scan | `src/view/scan/`, `src/present/scan/`, `src/scan/`, [SCANNING.md](docs/ui/SCANNING.md) |
| Contacts UI | `src/present/contacts/`, `src/view/contacts/`, `assets/views/contacts.rml`; the store is pp-cpp-core's (`people/ContactsStore.h`) |
| Messaging | pp-cpp-comms' messaging and delivery modules, [P2P_MESSAGING.md](docs/architecture/P2P_MESSAGING.md), [WIRE_SCHEMAS.md](docs/contracts/WIRE_SCHEMAS.md) |
| Chat storage | `src/storage/SqliteThreadStore.*`, [projects/chat-storage-and-memory/](projects/chat-storage-and-memory/) |
| Mesh, Amp, channels | [MESH.md](docs/architecture/MESH.md), [NETWORKING.md](docs/architecture/NETWORKING.md), [L4_PROTOCOL_KINDS.md](docs/contracts/L4_PROTOCOL_KINDS.md); the stack: [pp-cpp-amp's docs](https://github.com/people-post/pp-cpp-amp/blob/main/README.md#docs) |
| Calls | [CALLS.md](docs/architecture/CALLS.md) (the app's screens), pp-cpp-realtime's [CALLS.md](https://github.com/people-post/pp-cpp-realtime/blob/main/docs/architecture/CALLS.md) (the call itself) |
| Live broadcast viewer | `capabilities/broadcast/` |
| Relay endpoints, blobs | [SERVICE_ENDPOINTS.md](docs/contracts/SERVICE_ENDPOINTS.md) |
| Message and at-rest encryption, PIN | [MESSAGE_ENCRYPTION.md](https://github.com/people-post/pp-cpp-comms/blob/main/docs/contracts/MESSAGE_ENCRYPTION.md), [AT_REST_ENCRYPTION.md](docs/contracts/AT_REST_ENCRYPTION.md), `src/present/PinGateController.*` |
| What a user can send as diagnostics | [DIAGNOSTICS.md](docs/contracts/DIAGNOSTICS.md); `ShareableLine`, `Diag`, `Metrics` are pp-cpp-core's (`base/`) |
| In-app settings (Me tab) | `src/present/settings/SettingsController.*`, `assets/views/settings.rml` |
| Threading | [THREADING.md](docs/architecture/THREADING.md) |
| The node role | [BUILD § Headless mesh node](docs/ops/BUILD.md#headless-mesh-node-pp-node) |
| Labs and the local test driver | [TEST_STRATEGY.md](docs/ops/TEST_STRATEGY.md), `scripts/test/pp_local_test.sh` |
| Scripts | [scripts/README.md](scripts/README.md) |
| Releases, macOS signing | [RELEASE.md](docs/ops/RELEASE.md), [MACOS_SIGNING.md](docs/ops/MACOS_SIGNING.md) |
