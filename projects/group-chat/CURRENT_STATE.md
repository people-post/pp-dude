# Group chat — current state

**Last updated:** 2026-12-12 (the engine's state moved to pp-cpp-comms; this file keeps the screens' rows). Before
that: 2026-11-05 (o5 on `feat/group-invite-links`).

The engine's state (base group chat, per-pair numbering, the signed roster and member check, groups in the account
locker, the size limit, dissolve, mentions' wire and alerts, open groups o1–o5) moved to pp-cpp-comms
[docs/projects/group-chat/CURRENT_STATE.md](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/CURRENT_STATE.md). Ordering and checkboxes: [PHASES.md](PHASES.md).

## Landed

| Area | State |
|------|-------|
| Mentions on screen (G015, m3–m6) | The `thread_mentions` marker ("You were mentioned", jump to the oldest); composer `@` picker with public nicknames; transcript highlight checked at display; "Mute mentions too" on a muted group (`thread_local_prefs.mute_mentions`). Lab `muted_group_alerts_on_a_mention` |
| Open groups on screen (o1–o5) | "Make admin" / "Remove as admin"; "Make a group…" in a grown call and the in-call banner; "Joining shares your profile with N people.", "Alice added Carol" / "Added by"; the bulk remedies; the preset switch ("Who can add people and rename"); "Invite link…" with its QR and the live links with Revoke; "Add {name} to the group" for a guest. Labs: [PHASES § O](PHASES.md#o--open-groups-g017g023) |
| Search in a chat (#462) | The "⋯" menu searches inside the open chat; the matching text is marked, not the whole row |

## Open (next first)

1. A click on a context-menu item under Xvfb did nothing (the picker's and the chat menu's) — check on a real desktop.

## Notes for whoever picks this up

- The UI (`ChatPresenter`, `PeoplePickerController`) still decides the owner by roster role where `IsLocalOwner` is
  not asked, while the engine checks `metadata.owner_identity`.
- Lab group scenarios: `./scripts/test/pp_local_test.sh run --suite app --no-build` with `PP_APP_LAB_ARGS="--only <scenario>"`.
