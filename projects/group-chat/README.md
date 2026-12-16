# Group chat

**Status:** In progress — Bucket C  
**Owner:** Hongwei + agents  
**Stable refs:** [P2P_MESSAGING.md](../../docs/architecture/P2P_MESSAGING.md), [WIRE_SCHEMAS.md](../../docs/contracts/WIRE_SCHEMAS.md), [chat-storage D076/D089/D095](../chat-storage-and-memory/DECISIONS.md), [e2e E022](https://github.com/people-post/pp-cpp-comms/blob/main/projects/e2e-message-crypto/DECISIONS.md)

## One-line goal

Multi-party E2E group chat with owner-signed membership, invite/block controls, and fork-with-members — built on pairwise sender-keys (N ciphertexts per message) and relaxed ingest (D046).

This folder is the user-facing part; the engine is in pp-cpp-comms [docs/projects/group-chat](https://github.com/people-post/pp-cpp-comms/tree/main/projects/group-chat).

## Documents

| File | Purpose |
|------|---------|
| [DESIGN.md](DESIGN.md) | Storage, UI surfaces, the invite card; pointers to the engine's design |
| [DECISIONS.md](DECISIONS.md) | ADRs (G001+): what the user sees; the engine's under the same ids in pp-cpp-comms |
| [PHASES.md](PHASES.md) | Ordering and checkboxes: the screens and the lab cases |
| [CURRENT_STATE.md](CURRENT_STATE.md) | What landed, what is next |

## Dependencies

| Prerequisite | Status |
|--------------|--------|
| Private direct E2E (waves 1–7) | Done |
| `e2e_public` auto-key (E013/E024) | Required for pairwise key bootstrap |
| Group wire + N ciphertexts (D095) | In pp-cpp-comms (the engine) |

## Phases

Base C0–C5, signed roster R (G010–G013), size limit L (G014), mentions M (G015), open groups O (G017–G023, accepted 2026-11-05): [PHASES.md](PHASES.md); status in [CURRENT_STATE.md](CURRENT_STATE.md).
