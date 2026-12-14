# Profile layout and recovery-input corrections

## Intended result

- Restore the approved phone My profile page: photo/badge, nickname, account ID, status and advanced rows. Keep Copy/Share/QR on the separate Settings-home My card entry.
- Display Account ID as the first14 characters, an ellipsis and the final6 characters (including the displayed account: prefix). IDs20 characters or shorter stay whole. Storage, Copy/Share/QR retain full values. Narrow rows may wrap without losing the suffix.
- Keep the final recovery-word rows visible and editable above the phone keyboard, including when the recovery gate covers cached AI Home.
- Include current main and the existing iOS document-import metadata fix from PR1027.

## Implementation status

1. Integration complete: branch starts from document-import fix2e7252e21 and merges main55c1d259d. Dependencies remain at main's published pins.
2. Profile complete: inline phone sharing card and its obsolete styles/tests removed; My card routes and existing desktop bindings retained. UI guidance and row inventories updated.
3. Account ID complete: a display-only binding abbreviates the full identity; the row preserves its suffix on narrow layouts. Final lengths are14+6.
4. Keyboard complete: active PIN gates do not inherit Home's keyboard-dock suppression; after viewport layout the current phrase input is revealed once without changing focus. Parsing, crypto and restore submission are unchanged.
5. Local tester delivery complete: macOS and iPhone development-signed PP DEV156 installed without resetting profiles. No automatic launch for the final build, per user preference. No TestFlight publication.
6. Submission pending: user authorized commit/push and merge only once this exact PR head has all CI checks passing. Any changed head, failure, conflict or incomplete check must prevent unattended merge.

## Verification actually performed

- macOS Release application and GUI/view test targets built; iOS Release application built and signed.
- Profile/keyboard changes:97 focused cases and4 checklist cases passed.7 changed regressions passed50 repetitions each. Both new keyboard regressions failed with pre-fix layout behavior restored temporarily; the fixed source was restored and rebuilt.
- Earlier20+10 Account ID formatting:78 related cases passed;9 cases passed50 repetitions each, including full-ID copy, live binding refresh and actual row/font geometry at320/390/414dp.
- User's final14+6 correction: expectations updated; macOS/iOS applications rebuilt and installed. Local tests were intentionally not rerun at the user's request; fresh CI must verify this final value.
- Independent review found no confirmed implementation issues. clang-format23.1.5, RML bindings, locale and whitespace checks passed during implementation; commit formatting is applied before submission.

## Limits and lessons

Physical iPhone keyboard/IME entry and a fresh Files-app card import/ASC upload were not manually validated. iPhone launch was initially blocked by lock screen; the user elected to open and test the installed app themselves. macOS launch was verified for the initial build; SDL/OpenGL background navigation did not respond, so no foreground takeover or new manual UI screenshot is claimed.

One CTest discovery process exceeded its5-second timeout after relinking; direct listing took0.01s, direct layout cases passed, and subsequent discovery, the78-case suite and repetitions passed. The discovery timeout's cause was not established.

Design review should keep account-setup sharing out of the general profile. The keyboard regression must focus a final-row input before keyboard arrival over cached Home; a static full-height layout cannot catch that transition. New checks guard both conditions.

Main agent owns integration, profile/display changes, builds, tests, installation and delivery. A developer implemented the keyboard correction; an independent auditor reviewed the implementation and final cleanup. The original worktree's unrelated AGENTS.md edit is preserved.
