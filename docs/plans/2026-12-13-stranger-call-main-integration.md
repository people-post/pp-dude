# PR #983: refresh after the Windows teardown failure

Integrate main d6d93eb53 into kenneth/stranger-call-chat at e71265c69. Preserve the existing PR behavior; do not merge the PR or republish TestFlight as part of this task.

1. Confirm the failed Windows case and bring in main's shell listener and UI v0.9.3 scrollbar lifetime fixes. Status: implemented; the sole failed case was AskSideLayoutTest.TheSlotIsThereBesideAnOpenChatAndHiddenUntilOpened with an access violation in TearDown. The merge has no conflicts.
2. Review Application/CallController automatic merges and compatibility with current comms. Status: independent read-only review found no confirmed integration issue. Preserve startup/network gates and the newer call audio behavior.
3. Configure/build with the published pin sources. Run stranger-call product/presenter regressions, transcript/context rules and the original teardown regression. Status: native macOS Release application and relevant test targets built. Product 11 and presenter/flow 22 cases passed 50 shuffled repetitions each; transcript 19 and model-context policy 6 passed; the original AskSide failure and drawer-remount regression (2 cases) passed 50 shuffled repetitions. Module-interface and clang-format 23.1.5 checks passed. Windows execution is CI-only; no fresh device validation is claimed.
4. Update the existing PR and push one reviewed integration commit to rerun CI. Status: ready to push after local validation; remote CI remains pending. Actual results are recorded in the PR and today's developer log.

The existing user-facing behavior remains: ringing alone creates no chat; local decline or evidence of local invitation expiry adds one display-only call row with no unread count, notification, relay delivery or model context. A caller summary hides the corresponding local row.

Validation limits: no fresh device calls or full-app ASan/TSan execution in this refresh. Main's lifetime fixes have their upstream sanitizer evidence in #1023/#1024; normal repeated runs are not a substitute for Windows execution or sanitizer coverage. Existing unrelated main whitespace was preserved; the integration diff relative to main passes whitespace checks.

## Follow-up: latest Windows ProductStackMeshTest failure

Scope: fix the test lifecycle on PR head f9978db; keep the stranger-call behavior and production startup gates unchanged.

1. Confirm the latest CI failure and reproduce with AddressSanitizer. Status: complete. Windows run 49080402237 fails only ProductStackMeshTest.ARegisteredAccountAtStartUpBringsTheMeshUpAsBefore. Native macOS Release passes 50 repetitions; the unchanged ASan binary reproduces a heap-use-after-free on repetition 5. A NotifySiblings worker reads OwnCards after the test body calls CloseProfile and frees MeshDeliveryOrchestrator.
2. Move cleanup to the fixture's gated owner teardown. Status: complete. Removed eight cleanup-only CloseProfile calls; TearDown requests shutdown before FreeLikeTheApp quiesces and destroys the stack. Preserve the explicit quiesce/close/reopen sequences that test profile reset.
3. Build Release and ASan product tests, repeat the original failure and related mesh cases 50 times, and independently review the diff. Status: complete locally. Release and ASan product targets built; all 12 ProductStackMeshTest cases passed 50 repetitions each in each build (1,200 test executions). clang-format 23.1.5 and whitespace checks passed. Independent read-only review found no confirmed issues and checked the app/probe teardown contract. Windows execution remains pending CI; native sanitizer results do not establish Windows success. Private-infrastructure lint could not run with the system Bash 3.2 (its associative arrays require newer Bash); no infrastructure content was changed. Delivery: user authorized committing and pushing this follow-up to PR #983 and rerunning CI. Native checks and independent review are complete; fresh Windows CI is the remaining acceptance check.

Lesson: the test lifecycle review should have caught a profile close before the fixture's quiesce. Checking IsMeshReady or draining workers once does not ensure later worker/UI follow-up work has finished. Keep cleanup in the fixture so the existing teardown gate covers the profile and its borrowed objects; verify the original startup regression under ASan as well as ordinary repeated execution.
