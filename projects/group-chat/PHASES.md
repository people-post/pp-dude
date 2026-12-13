# Group chat — phases

Ordering and checkboxes only, the app's rows: the screens (C4, the mention UI of m3–m6, the menus and sheets of o1–o5
and the guests) and the lab cases. The engine's rows moved to pp-cpp-comms
[docs/projects/group-chat/PHASES.md](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/PHASES.md). **Status:** [CURRENT_STATE.md](CURRENT_STATE.md). **Spec:**
[DESIGN.md](DESIGN.md), decisions [DECISIONS.md](DECISIONS.md); normative disk in
[DATA_LAYOUT](../../docs/contracts/DATA_LAYOUT.md).

```
C0 ── C1 ── C2 ── C3 ── C4 ── C5            (base group chat — landed)
                 └── R (signed roster + member check, G010–G013 — landed)
                       └── M (mentions, G015: m1 ── m2 ── m3 / m4 ── m5 ── m6)
L (size limit, G014) — independent
O (open groups, G017–G022, calls V062): o1 ── o2 ── o4 ── o5
                                         o3 (any time; needs only today's create-group path)
                                         guests (after o1 and o4)
```

## C0–C5 — Base group chat

C0–C3 and C5 moved to pp-cpp-comms [PHASES § C0–C5](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/PHASES.md#c0c5--base-group-chat).

- [x] C4 UI: create group, roster, invite cards, invite policy

## R — Signed roster and member check (G010–G013)

Moved to pp-cpp-comms [PHASES § R](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/PHASES.md#r--signed-roster-and-member-check-g010g013). The labs stay here:

- [x] Lab `group_restore_checks_members`, `group_removed_member_restores`, `group_restored_owner_takes_newer_roster`
- Restore itself is unsupported in the product ([at-rest A011](../_archive/at-rest-crypto/DECISIONS.md)): the member check only runs in the lab until restore returns

## L — Group size limit (G014)

Moved to pp-cpp-comms [PHASES § L](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/PHASES.md#l--group-size-limit-g014).

## M — Mentions (G015)

m1 (wire) and m2 (who a mention reaches; alerts) moved to pp-cpp-comms [PHASES § M](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/PHASES.md#m--mentions-g015).

**m3 — Mute mentions too**
- [x] `thread_local_prefs.mute_mentions` column (additive, added on open; `ThreadLocalPrefsStore`), read in the `SetOnBackgroundUnread` handler; cleared on unmute
- [x] Menu choice on a muted group: "Mute mentions too" / "Alert on mentions" (`SessionMenuItem::MuteMentions` / `AllowMentions`, `ChatPresenter::SetMuteMentions`), en + zh-Hans

**m4 — Mention marker**
- [x] `thread_mentions` rows (`ThreadMentionsStore`, DATA_LAYOUT): written by both live ingest paths (`NoteMention`; not when the chat is open; never by history sync), dropped on thread open, on message delete (for everyone or here), with the thread; gtest `thread_mentions_store_test`; lab `muted_group_alerts_on_a_mention` checks the marker comes and goes
- [x] Chat list row flag `ChatSessionRow::mentioned` (`ConversationsFacade::ThreadsWithMentions`), `OldestMention(thread)` for the jump
- [x] Chat list shows "You were mentioned" (`sidebar.rml`, `.sidebar-session-mention`); opening jumps to the oldest unread mention (`ChatPresenter::OpenedAtMention`, `ChatTranscriptScroller::JumpToMessage`)

**m5 — Sending and display**
- [x] `ConversationsFacade::SendGroupText(thread, text, spans)`: spans checked, kept in `payload_json`; a group send with spans carries the full ChatPayload (type 6) — it used to send only rich non-text content that way
- [x] Composer: `@` opens a member picker (`ChatMentionPicker`; at the start, after whitespace or non-ASCII text); inserts `@` + the member's **public nickname** (`ConversationsFacade::KeptCardNickname`, else the contact's directory nickname, else a short id) — never the private remark; owner sees `@everyone`; spans recomputed from the final text at send (`MentionSpansForDraft`)
- [x] Transcript: eligible spans highlighted (`EligibleMentionRuns`: members of the roster now, `@everyone` from its owner; UTF-8 byte ranges; links win); tap opens the member's contact
- [x] Re-encode rule: quote / share build fresh plain text (no spans carried); a quoted part's spans are never highlighted or matched at send

**m6 — Proof and promotion**
- [x] Probe `send_mentions`, `mute_mentions` / `allow_mentions`, a `notice` event (kind message: `mentions_us`, `alerts`); lab `muted_group_alerts_on_a_mention` (a plain message silent, a mention alerts, a member's `@everyone` does not, mentions muted too: silent)
- [x] Promote: WIRE_SCHEMAS normative; DATA_LAYOUT `thread_mentions` / `mute_mentions` lines match the code; G015 status → implemented. gtests `group_mentions_test`, `transcript_mentions_test`. Seen on screen 2026-10-30 (the GUI on a lab member's profile, Xvfb): "You were mentioned" in the list, the jump, highlights for a member's mention and the owner's `@everyone`, the picker (members by public name, no `@everyone` for a member), Tab choosing; a picker that did not reopen after a send was fixed. A click on any context-menu item (the picker's, and the older chat menu's alike) did nothing under Xvfb — to check on a real desktop

## O — Open groups (G017–G023)

The engine's rows of o1–o5 and the guests moved to pp-cpp-comms [PHASES § O](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/PHASES.md#o--open-groups-g017g023). The
screens and the lab cases stay here.

**o1 — Roles and presets (G017)**
- [x] The preset's switch in the group's settings came with o4 ("Who can add people and rename": Everyone / Admins only, the owner's; read-only for everyone else)
- [x] `@everyone` for the owner and admins (G015 amendment): the composer offer, the transcript highlight
- [x] "Make admin" / "Remove as admin" in the member menu and the person's group-admin card; the Admin badge in the member list and group info; the group chat's line
- [x] gtests (member tap); lab `group_owner_appoints_an_admin`

**o2 — Changes on top of the owner's statement (G018)**
- [x] Remove on the member card / menu by the viewer's role; the removed account goes read-only "removed by"; gtests (`AnAdminMayRemoveMembersOnly`, removal lines)
- [ ] Lab `admin_removes_while_owner_is_away` (the owner makes Bob admin and goes offline; Bob removes Dave; Carol leaves; the owner folds when back): written, not yet run. A member's invite while the owner is offline comes with o4

**o3 — Make a group during a call (G022)**
- [x] "Make a group…" on a call with no group and 3+ people (desktop bar and phone call page); picker prefilled with the participants, a default name from their names (`CallMakeGroupPick`, `DefaultCallGroupTitle`)
- [x] The invite shown as a banner in that call (Join / Not now, `PickGroupInviteBanner`); the group's first line "Group made during a call"
- [x] gtests (`CallScreenTest`, the picker logic, `CallGroupOfferTest`, the first line); probe `make_group_from_call`, `call_group_invite`, `call_group_invite_join`, `call_group_invite_not_now`
- [ ] Lab `call_grows_into_a_group` (a 1:1 call grows to three, one makes a group, one joins from the banner, one says not now and stays in the call): written, not yet run

**o4 — Members invite; removal (G019, G020)**
- [x] "{count} members. Joining shares your profile with {count} people." on the invite card; "Alice added Carol" (the change lines) and "Added by {name}" in the member list
- [x] The removed notice; "They keep the messages they already received" in the removal's confirm; a member's invite of someone removed refused (`chat.group.err.invite_removed`)
- [x] Bulk: "Remove everyone {name} added…" (owner, admins), "Re-invite everyone {name} removed…" (owner), on the person's page (admin card) and the desktop member menu, each asking first
- [x] Members' renames: "Carol renamed the group"; "Rename for everyone" per `GroupAllows(Rename, …)`; the preset switch in group info (owner) and the desktop group menu
- [x] gtests `GroupInfoScreenTest` / `GroupInfoSheetTest` (rename / add / preset rows by role and preset), `GroupMemberTapTest` (bulk rows by role, accountability); probe `invite_to_group`, `rename_group`, `remove_everyone_added_by`, `reinvite_everyone_removed_by`, `group_roster.added_by` / `title`, `group_invites.member_count`
- [ ] Lab (written, not yet run): `member_invites_while_owner_is_away`, `managed_group_only_admins_invite`, `admin_readmits_a_removed_member`, `remove_everyone_they_added`

**o5 — Invite links (G021)**
- [x] The secret kept encrypted (`group_invite_links`); QR through the scan flow (`ContactsController::BindGroupJoinOffer`, `IncomingLink`, the `pp` scheme registered) and on the "Invite link…" sheet
- [x] "Joining shares your profile with N people." on the preview; "{name} joined by {maker}'s link"; the live links with Revoke for the owner and admins
- [x] gtests `group_link_text_test` (who sees "Invite link…" and the links, the preview text, how a join ends), `GroupInfoSheetTest.TheInviteLinkRowAndTheOwnersLinksWithRevoke`, `GroupEventTextTest.AJoinByLinkNamesWhoseLinkItWas`; probe `make_invite_link`, `revoke_invite_link`, `join_by_link`, `confirm_join`, `group_roster.links`
- [ ] Lab (written, not yet run): `join_by_link` (a member's link, a stranger with no contacts joins, the full roster, "joined by {maker}'s link", the use counted), `refused_links` (revoked by the owner, expired, a maker who left; a wrong secret gets no answer)

**Guests in a group's call ([calls V062](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/p2p-av-calls/DECISIONS.md#v062--guests-in-a-groups-call-labelled-brought-by-members-removed-by-owner-and-admins))** — after o1 and o4
- [x] "joined as …'s guest", the Guest label
- [x] "Add {name} to the group" for a guest — whoever may invite under the preset since o4; the guest's "Joining shows you to N people"
- [ ] Lab `group_call_guest` run (registered; Bob brings Erin, a member's remove refused, the owner's rotates the key, no rejoin by herself)
