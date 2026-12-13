# Group chat — decisions log

Cross-project refs: [D076/D089/D095](../chat-storage-and-memory/DECISIONS.md), [E022](../e2e-message-crypto/DECISIONS.md).

The engine's decisions (membership, the wire, the roster and its checks, the limits) live in pp-cpp-comms
[docs/projects/group-chat](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md).
This file keeps what the user sees; ids are unchanged.

---

## G001 — Invite authority: owner-only (v1), role-extensible schema

Moved to pp-cpp-comms [docs/projects/group-chat (G001)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g001--invite-authority-owner-only-v1-role-extensible-schema), id unchanged.

---

## G002 — Fork history: fresh start (v1), copy-ready wire

Moved to pp-cpp-comms [docs/projects/group-chat (G002)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g002--fork-history-fresh-start-v1-copy-ready-wire), id unchanged.

---

## G003 — New member history: full backfill on join

Moved to pp-cpp-comms [docs/projects/group-chat (G003)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g003--new-member-history-full-backfill-on-join), id unchanged.

---

## G004 — Group identity: locally generated `group:<uuid>`

Moved to pp-cpp-comms [docs/projects/group-chat (G004)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g004--group-identity-locally-generated-groupuuid), id unchanged.

---

## G005 — Offline invites: outbox queue

Moved to pp-cpp-comms [docs/projects/group-chat (G005)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g005--offline-invites-outbox-queue), id unchanged.

---

## G006 — Membership authority vs message sync

Moved to pp-cpp-comms [docs/projects/group-chat (G006)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g006--membership-authority-vs-message-sync), id unchanged.

---

## G007 — Invite spam controls (three layers)

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G007)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g007--invite-spam-controls-three-layers), id unchanged; what stays here is what the user sees.

**Date:** 2026-07-16  
**Decision:** (1) Per-invite Decline / Block inviter; and the settings screen for (3), the profile setting `group_invite_policy` (`everyone` | `contacts_only` | `nobody`).

---

## G008 — Group wire: N ciphertexts per member (D095)

Moved to pp-cpp-comms [docs/projects/group-chat (G008)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g008--group-wire-n-ciphertexts-per-member-d095), id unchanged.

---

## G009 — Owner leave uses transfer+leave; prune is owner-choice

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G009)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g009--owner-leave-uses-transferleave-prune-is-owner-choice), id unchanged; what stays here is what the user sees.

**Date:** 2026-07-24  
**Decision:** (3) Unreachable owner surfaces a local in-chat advisory (Fork / Message owner / Got it); no automatic second owner.

---

## G010 — A sender that restarts in a group starts a never-used epoch

Moved to pp-cpp-comms [docs/projects/group-chat (G010)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g010--a-sender-that-restarts-in-a-group-starts-a-never-used-epoch), id unchanged.

---

## G011 — Group epoch decoupled from the pair session epoch

Moved to pp-cpp-comms [docs/projects/group-chat (G011)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g011--group-epoch-decoupled-from-the-pair-session-epoch), id unchanged.

---

## G012 — Owner-signed roster statement; any online member can relay it

Moved to pp-cpp-comms [docs/projects/group-chat (G012)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g012--owner-signed-roster-statement-any-online-member-can-relay-it), id unchanged.

---

## G013 — Roster sync after restore: group_roster_request / group_roster_reply

Moved to pp-cpp-comms [docs/projects/group-chat (G013)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g013--roster-sync-after-restore-group_roster_request--group_roster_reply), id unchanged.

---

## G014 — Group size limit 50 and refused accept

Moved to pp-cpp-comms [docs/projects/group-chat (G014)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g014--group-size-limit-50-and-refused-accept), id unchanged.

---

## G015 — Mentions in group messages

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G015)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g015--mentions-in-group-messages), id unchanged; what stays here is what the user sees.

**Date:** 2026-10-30  
**Status:** Accepted (Hongwei, 2026-10-30); **implemented** 2026-10-30 (phases m1–m6, [PHASES](PHASES.md)). The composer also opens the picker after non-ASCII text (a Chinese draft has no space before `@`). — `@everyone` **amended by [G017](#g017--open-groups-roles-and-two-presets)** (implemented 2026-11-05): the owner and admins  
**Decision:**

| Part | Rule |
|---|---|
| Composer | Inserts `@` + the member's **public nickname** (their account card's, or the roster's) — never the sender's private remark for that contact, which every member would see. |
| Local | Stored as `ChatContentType::Text`; the spans ride in `payload_json`. Re-encoded as received for the same chat (unknown kinds included); a copy into another chat (a future forward / quote) drops mention and everyone spans. |
| `@everyone` | Only the group owner may use it: the owner the signed roster names (G012), so a former owner whose handover we hold cannot. |
| Mute | Muting a group gets a choice: mentions still alert (default) or **mute mentions too** (`thread_local_prefs.mute_mentions`, [DATA_LAYOUT](../../docs/contracts/DATA_LAYOUT.md)). |
| Marker | Per message, not per thread: `thread_mentions` rows in `profile.db` for the unread live messages that mention us — the chat list shows "You were mentioned" and opening can jump to the oldest; deleting the message (for everyone or here) drops its row, so a deleted mention leaves no marker. Opening the thread drops them all. |

---

## G016 — The owner dissolves a group for everyone

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G016)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g016--the-owner-dissolves-a-group-for-everyone), id unchanged; what stays here is what the user sees.

**Date:** 2026-10-31
**Status:** Accepted (Kenneth, 2026-10-31); Hongwei may amend; **implemented** 2026-10-31
**Decision:** The wording:

2. **Receiver:** the thread and its messages stay, read-only, with one line: "{owner} dissolved this group". The composer is off; the user removes the thread when they want to.
4. **Owner:** confirm once with plain wording.

---

## G017 — Open groups: roles and two presets

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G017)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g017--open-groups-roles-and-two-presets), id unchanged; what stays here is what the user sees.

**Date:** 2026-11-05
**Status:** Accepted (Hongwei, 2026-11-05) — the preset's switch built with o4 (2026-11-05). Phases [PHASES § O](PHASES.md#o--open-groups-g017g023).
**Decision:** The owner switches the preset in the group's settings: "Who can add people and rename": Everyone / Admins only (Open / Managed); read-only for everyone else.

---

## G018 — Members and admins sign roster changes on top of the owner's statement

Moved to pp-cpp-comms [docs/projects/group-chat (G018)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g018--members-and-admins-sign-roster-changes-on-top-of-the-owners-statement), id unchanged.

---

## G019 — Members invite; the invitee consents; who brought whom is shown

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G019)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g019--members-invite-the-invitee-consents-who-brought-whom-is-shown), id unchanged; what stays here is what the user sees.

**Date:** 2026-11-05
**Status:** Accepted (Hongwei, 2026-11-05) — **implemented 2026-11-05 (o4)**: "Joining shares your profile with N people.", "Alice added Carol" and "Added by" in the member list. Phases [PHASES § O](PHASES.md#o--open-groups-g017g023).
**Decision:**

3. **Before accepting, the invitee sees** the inviter, the group's name and its member count — **not the member list**. Members' cards and names reach only someone who joined; a decline learns no one's keys (as now).
4. **Accept states what joining shares:** "Joining shares your profile with N people."
5. **Accountability.** The chat shows "Alice added Carol"; the member list shows who brought each member. Removing an inviter keeps the people they brought (R3).

**As wired (o4), what the user is told:** an accept the inviter can no longer honour (`not_allowed`) reads "You were not added to the group"; a member's invite of someone on the removed list is refused on the inviter's device (`chat.group.err.invite_removed`).

---

## G020 — Removing a member: order, notice, re-admit

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G020)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g020--removing-a-member-order-notice-re-admit), id unchanged; what stays here is what the user sees.

**Date:** 2026-11-05
**Status:** Accepted (Hongwei, 2026-11-05) — item 3 built with o2 (2026-11-05): the removed chat read-only with "{admin} removed you"; the owner's removal line says who too. **Item 4 and the bulk remedies' menu implemented 2026-11-05 (o4)**: "They keep the messages they already received." in the removal's confirm. Phases [PHASES § O](PHASES.md#o--open-groups-g017g023).
**Decision:**

3. **The removed person is told:** "You were removed by Alice". Their chat stays, read-only (the removed state of G013). The real enforcement is the other members' clients: they stop sending copies, so a removed device that ignores the notice still gets nothing new.
4. **Honest copy.** Removal says "They keep the messages they already received."

**The bulk remedies' menu (o4):** "Remove everyone {name} added…" (owner, admins) and "Re-invite everyone {name} removed…" (owner) on the person's page and the member menu, each asking first.

---

## G021 — Invite links

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G021)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g021--invite-links), id unchanged; what stays here is what the user sees.

**Date:** 2026-11-05
**Status:** Accepted (Hongwei, 2026-11-05) — **implemented 2026-11-05 (o5)**: "Invite link…" with its QR and the live links with Revoke ([SCANNING](../../docs/ui/SCANNING.md)). Phases [PHASES § O](PHASES.md#o--open-groups-g017g023).
**Decision:**

6. **No server.** A link is only bytes between people, shown as text or a QR code (the scan flow, [SCANNING.md](../../docs/ui/SCANNING.md)); the screens are in [DESIGN § UI surfaces](DESIGN.md#ui-surfaces).

**As wired (o5), what the joiner is told:** a request with no answer (the maker offline, or a wrong secret, which gets no reply) is told after 15 s that the maker may be offline or the link mistyped or unknown to them.

---

## G022 — Make a group during a call

The engine rules moved to pp-cpp-comms [docs/projects/group-chat (G022)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g022--make-a-group-during-a-call), id unchanged; what stays here is what the user sees.

**Date:** 2026-11-05
**Status:** Accepted (Hongwei, 2026-11-05) — **o3 implemented 2026-11-05**: "Make a group…" on the call screen, the call's people picked and the banner; phases [PHASES § O](PHASES.md#o--open-groups-g017g023).
**Decision:**

1. **Where:** a call not tied to a group (one that started 1:1 and grew; `origin_group_id` empty), once three or more people are in it. The call screen offers **"Make a group…"**.
2. **Who:** any participant. They become the new group's owner.
3. **How:** the people picker opens with everyone in the call selected (each can be unticked) and a default name from the participants' names; confirming creates the group and invites each selected participant — the existing create-group path ("Add people" from a direct chat), with the call's participants prefilled.
4. **The invitees** see the invite as a banner in the call: "Alice made a group "{name}" with everyone here — Join / Not now". It is the ordinary invite: nobody is added without Join (G019).
6. **The new group starts empty**, with one line in its chat: "Group made during a call". The earlier direct chat between the first two stays between them.

---

## G023 — Privacy in open groups: history from the join; the relay's view comes later

Moved to pp-cpp-comms [docs/projects/group-chat (G023)](https://github.com/people-post/pp-cpp-comms/blob/main/docs/projects/group-chat/DECISIONS.md#g023--privacy-in-open-groups-history-from-the-join-the-relays-view-comes-later), id unchanged.
