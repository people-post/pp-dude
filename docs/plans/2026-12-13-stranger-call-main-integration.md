# PR #983: refresh after the Windows teardown failure

Integrate main d6d93eb53 into kenneth/stranger-call-chat at e71265c69. Preserve the existing PR behavior; do not merge the PR or republish TestFlight as part of this task.

1. Confirm the failed Windows case and bring in main's shell listener and UI v0.9.3 scrollbar lifetime fixes. Status: implemented; the sole failed case was AskSideLayoutTest.TheSlotIsThereBesideAnOpenChatAndHiddenUntilOpened with an access violation in TearDown. The merge has no conflicts.
2. Review Application/CallController automatic merges and compatibility with current comms. Status: independent read-only review found no confirmed integration issue. Preserve startup/network gates and the newer call audio behavior.
3. Configure/build with the published pin sources. Run stranger-call product/presenter regressions, transcript/context rules and the original teardown regression. Status: native macOS Release application and relevant test targets built. Product 11 and presenter/flow 22 cases passed 50 shuffled repetitions each; transcript 19 and model-context policy 6 passed; the original AskSide failure and drawer-remount regression (2 cases) passed 50 shuffled repetitions. Module-interface and clang-format 23.1.5 checks passed. Windows execution is CI-only; no fresh device validation is claimed.
4. Update the existing PR and push one reviewed integration commit to rerun CI. Status: ready to push after local validation; remote CI remains pending. Actual results are recorded in the PR and today's developer log.

The existing user-facing behavior remains: ringing alone creates no chat; local decline or evidence of local invitation expiry adds one display-only call row with no unread count, notification, relay delivery or model context. A caller summary hides the corresponding local row.

Validation limits: no fresh device calls or full-app ASan/TSan execution in this refresh. Main's lifetime fixes have their upstream sanitizer evidence in #1023/#1024; normal repeated runs are not a substitute for Windows execution or sanitizer coverage. Existing unrelated main whitespace was preserved; the integration diff relative to main passes whitespace checks.
