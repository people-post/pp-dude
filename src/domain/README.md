# `src/domain`

**No modules of its own.** The domain layer is where shared capabilities composed from libs sit: what two or more
features (or pp-node, the probes) need, without any one feature's hub. Every such module moved with its capability to
the library that holds it now (capability-repos CR022, CR027–CR031), so this folder holds no code. Rules for the layers:
[SRC_LAYOUT.md § Domain subfolders](../../docs/architecture/SRC_LAYOUT.md#domain-subfolders).

What is left here:

- [`CMakeLists.txt`](CMakeLists.txt) keeps the app's aggregate `pp_domain` (an `INTERFACE` target `pp_feature`
  links): the moved modules below, the last three only outside headless builds.
- `scripts/check/check_domain_includes.sh` (CI lint) still checks that nothing in `src/` includes `domain/` upward and
  that any folder added under `src/domain/` or `capabilities/*/src/domain/` is in its order. With no folders, only the
  upward check has anything to read.

| Former module | Target | Lives in |
|---------------|--------|----------|
| `registration/` | `pp_core_net_registration` | pp-cpp-core [`src/core/net/`](https://github.com/people-post/pp-cpp-core/tree/main/src/core/net/) |
| `peers/` | `pp_core_people_peers` | pp-cpp-core [`src/core/people/peers/`](https://github.com/people-post/pp-cpp-core/tree/main/src/core/people/peers/) |
| `node/` | `pp_node_hosting` | pp-node [`src/hosting/`](https://github.com/people-post/pp-node/tree/main/src/hosting/) |
| `relay/`, `ledger/`, `mailbox/` | (pp-node's own) | pp-node [`src/relay/`](https://github.com/people-post/pp-node/tree/main/src/relay/), [`src/ledger/`](https://github.com/people-post/pp-node/tree/main/src/ledger/), [`src/mailbox/`](https://github.com/people-post/pp-node/tree/main/src/mailbox/); the app links none of them |
| `transport/` (was `call_media/`) | `pp_live_transport` | pp-cpp-comms [`modules/live/transport/`](https://github.com/people-post/pp-cpp-comms/tree/main/modules/live/transport/) |
| `attachments/` | `pp_messaging_attachments` | pp-cpp-comms [`modules/messaging/attachments/`](https://github.com/people-post/pp-cpp-comms/tree/main/modules/messaging/attachments/) |
| `delivery/` | `pp_delivery` | pp-cpp-comms [`modules/delivery/`](https://github.com/people-post/pp-cpp-comms/tree/main/modules/delivery/) |
