# Capability repos

**Status:** In progress — P0–P3 done; P4: pp-cpp-core and the pp-node repo created (2026-11-28); P5: CR029's move 3
(the conversation layer) under way. Today: [CURRENT_STATE.md](CURRENT_STATE.md)  
**Owner:** Hongwei + agents  
**Stable refs:** [SRC_LAYOUT § Modules leaving later](../../docs/architecture/SRC_LAYOUT.md#modules-leaving-later), each
capability's `capabilities/<name>/docs/README.md`, the gate (`scripts/check/check_capability_edges.py`)

## One-line goal

pp-browser's capabilities get boundaries clean enough that another app can pick them, as apps pick pp-cpp-amp and
pp-cpp-mesh; they leave in a few layered repos, each born when a second app needs it
([CR027](DECISIONS.md#cr027--layered-repos-each-born-on-demand-instead-of-one-capabilities-repo)), and inside the tree
they follow a two-axis layer model: audience layers and planes below thin products
([CR029](DECISIONS.md#cr029--two-axes-audience-layers-and-planes-below-thin-products)).

## Documents

| File | Purpose |
|------|---------|
| [DESIGN.md](DESIGN.md) | Goal, the target (repos, layers, the capability order), rules, costs, open questions |
| [DECISIONS.md](DECISIONS.md) | ADRs (CR001+) |
| [PHASES.md](PHASES.md) | Ordering and checkboxes, with PRs |
| [CURRENT_STATE.md](CURRENT_STATE.md) | Where we are, what is in flight, defaults taken |
| [NETWORK_LAYERS.md](NETWORK_LAYERS.md) | **CR031 (accepted 2026-12-08):** the network layers' shape — pp-cpp-amp, pp-cpp-mesh, a records repo, core without the mesh, the protocol port — and a bottom-up work order with the fewest pins |

## Related

| Where | What |
|-------|------|
| [pp-cpp-core](https://github.com/people-post/pp-cpp-core) | The first layered repo: base, product, people, net, node (CR027) |
| [pp-node](https://github.com/people-post/pp-node) | The pp-node app, its add-ons (relay) and the ledger role; [node-relay](https://github.com/people-post/pp-node/tree/main/projects/node-relay) lives there |
| [pp-specs](https://github.com/people-post/pp-specs) | Shared contracts, vectors and cross-repo programs (CR010, CR025), e.g. [node-services](https://github.com/people-post/pp-specs/tree/main/programs/node-services) |
| [content-cas](../content-cas/) | The content store, now the `content` capability (CR029 move 1) |
| [profile-model](../profile-model/) | Providers and registrations ([PM014](../profile-model/DECISIONS.md#pm014--providers-run-services-an-account-registers-once-per-provider)), behind move 2c's `ProviderRegistrations` |
| [multi-device-account](../multi-device-account/) | The account workflows (`account`), device-pair sessions staying delivery's (M024) |
| [group-chat](../group-chat/) | Membership, now the `conversation` capability's (move 3b) (engine: [pp-cpp-comms docs/projects/group-chat](https://github.com/people-post/pp-cpp-comms/tree/main/projects/group-chat)) |
| [p2p-av-calls](https://github.com/people-post/pp-cpp-realtime/tree/main/projects/p2p-av-calls/) | Calls and their conversation (V005; moves 3e and 5) |
| [chat-storage-and-memory](../chat-storage-and-memory/) | The threads the conversation took (move 3a); history sync stays messaging's |
| [feature-layer-reorg](../feature-layer-reorg/) | The layers inside each capability (CR011) |
