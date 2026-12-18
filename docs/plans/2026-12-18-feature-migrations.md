# Screen protection and desktop remote-video migrations

## Scope

Port the retained screen-protection and desktop-eight-video branches onto current owners. Preserve default protection, mobile decoder limits, compatibility and existing recovery behavior. Do not include the unrelated pending TestFlight input fix.

## Steps and acceptance

1. [in progress] Port screen preference, settings, policy and documentation to config/present/view. Verify default-on and isolated persistence; Linux hides unsupported control; protection is never lowered before a secret-free frame is presented.
2. [in progress] Port desktop-eight/mobile-four decoder admission to pp-cpp-comms. Verify exact capacity, over-cap refusal, slot reuse and mobile implementation. Dependency owns its tests and release.
3. [pending] Integrate isolated commits and build affected app tests against the migrated dependency. Run formatting, every lint step and focused Release tests; independently review privacy and media diffs. Distinguish deterministic tests from physical platform checks.
4. [pending] Open feature PRs, watch required CI, fix confirmed failures. Release the dependency after its green merge, then update the app pin in a separate pins-only PR. User has explicitly requested merging to main.
5. [pending] Merge green app changes, sync main, clean superseded feature worktrees/branches and update the local cleanup record. Preserve the unrelated active workspace and local-only artifacts.

## Ownership

Screen worker owns only its isolated app worktree. Media worker owns the dependency migration and isolated app documentation. Main owns integration, shared builds, hardware, PRs/releases and final acceptance. Independent review happens after implementation.

## Verification boundary

Do not claim screenshot prevention or eight real simultaneous camera streams from unit tests. Record unverified device/OS paths in PRs. No real calls, microphone, camera or app installation without a task need; the current task authorizes source migration and merge.
