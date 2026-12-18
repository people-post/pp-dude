# Screen protection and desktop remote-video migrations

## Scope

Port the retained screen-protection and desktop-eight-video branches onto current owners. Preserve default protection, mobile decoder limits, compatibility and existing recovery behavior. Do not include the unrelated pending TestFlight input fix.

## Steps and acceptance

1. [implemented; automated checks passed; device checks pending] Port screen preference, settings, policy and documentation to config/present/view. Verify default-on and isolated persistence; Linux hides unsupported control; protection is never lowered before a secret-free frame is presented.
2. [implemented; library CI passed; release/pin pending] Port desktop-eight/mobile-four decoder admission to pp-cpp-comms. Verify exact capacity, over-cap refusal, slot reuse and mobile implementation. Dependency owns its tests and release.
3. [automated checks and independent review complete for screen port] Integrate isolated commits and build affected app tests against the migrated dependency. Run formatting, every lint step and focused Release tests; independently review privacy and media diffs. Distinguish deterministic tests from physical platform checks.
4. [in progress] Open feature PRs, watch required CI, fix confirmed failures. Release the dependency after its green merge, then update the app pin in a separate pins-only PR. User has explicitly requested merging to main.
5. [pending] Merge green app changes, sync main, clean superseded feature worktrees/branches and update the local cleanup record. Preserve the unrelated active workspace and local-only artifacts.

## Ownership

Screen worker owns only its isolated app worktree. Media worker owns the dependency migration and isolated app documentation. Main owns integration, shared builds, hardware, PRs/releases and final acceptance. Independent review happens after implementation.

## Verification boundary

Do not claim screenshot prevention or eight real simultaneous camera streams from unit tests. Record unverified device/OS paths in PRs. No real calls, microphone, camera or app installation without a task need; the current task authorizes source migration and merge.

## Validation and review

- Mac Release app and affected test targets built. Config JSON:30 passed; settings sections/scoped save:7; secure-screen policy:6; rendered settings/security pages:18. Policy suite repeated50 times. Existing presenter video-tile tests:10 passed.
- All22 app lint workflow steps passed using Bash5 and clang-format23.1.5.
- Independent privacy review found a failed-swap release path. Fixed by propagating SDL3 swap success through both normal/live-resize calls into the latch; the new regression retains both protection flags on a failed swap. Follow-up independent review accepted the fix.
- Comms Release:8 focused tests and19 related tests passed; capacity test50 repetitions passed. Actual Mac H264 encode ran. A subsequent native hardware probe kept eight VideoToolbox decoder sessions alive and decoded48 synthetic640×360 frames; sustained network cadence remains unverified. All9 library lint steps passed. Comms manual cross-platform CI50231632016 passed every job including Linux ASan/UBSan, macOS, Windows, iOS, Android and headless; ready PR CI50266697135 also passed every job; merge is blocked by required human approval.
- No application was installed or launched, and no real call/microphone/camera was used. OS capture/app-switcher enforcement remains a manual verification boundary.

## CI settings-oracle follow-up

- The first app manual run caught missing phone-row/checklist recordings in its macOS full suite. Updated the exact row tokens, visibility gate and high-risk handler parity; the direct-save toggle has no section-save handler annotation. No scanner or gate checks were weakened.
- Broader local screen selection `*Settings*`:232 passed,5 expected platform/build-mode skips. All22 lint steps passed again. The affected AGENTS UI index now names the fixture obligations and broader selection.
- User authorized requesting yhw1630 to review these migration PRs after their CI is green. Comms PR89 already has automatic review requests for yhw1630 and leofreiheit; no duplicate request sent.
