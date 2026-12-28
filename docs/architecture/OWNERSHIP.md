# Ownership — parent-only destroy

**Tier:** architecture  
**Related:** [RUNTIME_COMPOSITION.md](RUNTIME_COMPOSITION.md) (who owns what at the composition root), [COMPOSITION_VOCABULARY.md](COMPOSITION_VOCABULARY.md) (no upward concepts through ports), [COMPONENTS.md](COMPONENTS.md) (a component is what it owns), [SRC_LAYOUT.md](SRC_LAYOUT.md) (layer edges), [THREADING.md](THREADING.md) (affinity), mesh specialization [A027](https://github.com/people-post/pp-cpp-amp/blob/main/docs/architecture/DECISIONS.md#a027--parent-only-destroy-l3l4-ownership-hierarchy) / [AMP-CHANNEL § Ownership](https://github.com/people-post/pp-cpp-amp/blob/main/docs/contracts/AMP-CHANNEL.md#ownership-hierarchy-a027).

## The rules

The rules and their review questions are pp-specs
[cpp-source-layout § 12](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/README.md#12-ownership-and-lifetime), one
convention for every C++ repository. This page holds pp-dude's part: which thread owns what, where the parents are,
the stop and join owners, and the list under rule 7.

## Affinity

Which thread owns what (§ 12 rule 3: destroy on the owner's thread):

| Kind | Typical owner affinity |
|------|------------------------|
| Rml / SDL teardown | UI |
| `MediaEngine` `Stop` | Calls owner; devices and threads are released on the session's own retirement thread |
| `ChannelSession` / mux / PeerLink | IO (`MeshPump`) |
| SQLite stores | whatever opened them — close store before wiping files (a profile's: its session, `ProductStack`'s `ProfileData`, after the hub's `Shutdown`) |

Calls chrome: [CALLS.md](https://github.com/people-post/pp-cpp-realtime/blob/main/docs/architecture/CALLS.md) (never TearDown SDL on a worker).

## No use-after-erase

Copy fields out of a container element, then erase by id/key. Never touch the object (or a reference into it) after the owning container has destroyed it.

## Observers

Callbacks and listeners are **non-owning** (`weak_ptr`, raw under a documented parent lifetime, or id + lookup). Do not form strong cycles from child → parent that let the child drop the parent.

## Where this shows up

| Area | Parent | Child |
|------|--------|-------|
| App composition | `Application` / Hub | services, presenters ([RUNTIME_COMPOSITION](RUNTIME_COMPOSITION.md)) |
| Profile session | `ProductStack` | the profile, the runtimes, the mesh, the hub, the participants (the hub's one listener is the session: a non-owning pointer it clears, with its participants' list, before they go) |
| Calls | `CallStack` / UI path | SDL / SFU / ringtone |
| Mesh | `AmpRuntime` (its link table) → link/mux → L4 slot | `ChannelSession` (A027) |
| Tests | gtest fixture | stores, then `remove_all` ([TEST_STRATEGY](../ops/TEST_STRATEGY.md#unit-test-conventions)) |

## Stop / join before destroy (IStoppable)

Long-lived thread owners follow § 12 rule 6, with the stop contract in [THREADING.md](THREADING.md):

```text
RequestStop(gen) → Drain(deadline) → Join(deadline) → destroy
```

On a join timeout the object leaks until the process exits (`release()`), as `MeshHost` / `ThreadRuntime` shutdown does.

Primary owners: `CallStack`/`CallDirectPath`, `ConversationsHub` (borrows the `MeshHost` its owner `ProductMesh` builds and the session's mesh part `SessionMesh` starts and stops — the hub reads it through `HubMeshOwner` and attaches / detaches its transports — the profile's stores and data objects its session `ProductStack` opens — `ProfileData`, closed after the hub's `Shutdown` — and the session's runtimes — `SessionRuntimes`: our relays, the status line, the account's registrations, our own account, the people we know, the system-control registry and people's key stores for the session's whole life, the key resolver and the directory nicknames per profile; the hub sets their ports, opens and closes them inside its `Initialize` / `Shutdown` and takes its ports off when it goes; it reports its lifecycle points to its one listener, the session, which runs the participants — calls, broadcast — at each and holds them: the session clears the hub's listener and forgets its participants after the profile closes, before any of them goes), `AppRuntime`, LAN mDNS (`ProductMesh`'s, started and stopped with the mesh's services by `SessionMesh`), `ILocalNotifier`, `CallRingtone`.

## Lifetime (ticket + Invalidate)

§ 12 rule 7 says when an owner posts through `pp::Lifetime` (pp-cpp-common
[`common/Lifetime.h`](https://github.com/people-post/pp-cpp-common/blob/main/include/common/Lifetime.h)) and how
`Invalidate` works. Below is pp-dude's part.

**Teardown vs mid-life:** `Lifetime` is for owners that stop or abort **mid-life** on their own strand. Teardown of the messaging graph (quit, profile reset) is covered centrally by the `AppRuntime` gate — [THREADING.md § Teardown quiesce](THREADING.md#teardown-quiesce); do not add per-owner gates for it.

### Whitelist (§ 12 rule 7's list: who may capture raw self via Lifetime)

| Owner | Notes |
|-------|--------|
| `MeshHopPolicyFeed` (`product/MeshConnectivityWiring.h`) | Pushes to a worker through `Post`, its refresh timer through `Bind`; Stop `InvalidateAndWait`s, since a push may run on a worker while the UI thread stops it |
| `CallsParticipant` | The roster change it posts to UI goes through `Bind`; the ticket is its last member, so its destruction invalidates first |
| `BroadcastParticipant` | `deferred_`: announces posted to UI; a reset of the broadcast hub Invalidates it |
| `StorageManagerController` | Storage change and open-item replies, the long-press pick and the item menu (`Alive`); destruction invalidates |
| `ContactsController` | A contact's refresh reply and the wide row menu (`Alive`); the ticket is its last member |
| Amp L4 coordinators (`CircuitRelayServer` / `CircuitClientCoordinator`, `MediaRelayServer` / `MediaRelayClientCoordinator`) | `PostIo` → `deferred`; also `lifetime` for ticks/handlers (an abort Invalidates `deferred` only; Stop both) |
| Amp protocols (`AmpPunchCoordinator`, `DialBackServer`, `AmpDhtProtocol`, `AmpDirectoryProtocol`) | Protocol-handler `Bind`; Invalidate on Stop |
| `MeshConnectivity` / `CircuitRendezvousCoordinator` | OnRelayChosen (connectivity); reserve / park / repark cbs (rendezvous); `InvalidateAsyncOps` → `Invalidate` at mesh stop and Clear (a pending park answers `false` at once: its deadline was a timer on the stopping runtime) |
| `AmpCircuitHopReach` | AbortPending Invalidates; EnsureViaCircuit / punch cbs check Alive |

pp-dude's transports (broadcast's `AmpBroadcastTransport`, `AmpPeerAnnounceTransport`) hold their state through a
weak pointer (rule 5), not a ticket, so they are not on this list. Everything else uses § 12 rules 1–5, a weak pointer, or a finish callback that does not capture the owner. A new owner that captures raw self enters this table in the pull request that adds the capture.
