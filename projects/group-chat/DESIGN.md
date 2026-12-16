# Group chat — design specification

Maturity tags: unmarked items ship in the first group slice; **`[later]`** next; **`[future]`** deferred.

Cross-project: [chat-storage D076/D089/D095](../chat-storage-and-memory/DECISIONS.md), [e2e E022/E024](https://github.com/people-post/pp-cpp-comms/blob/main/projects/e2e-message-crypto/DECISIONS.md), [WIRE_SCHEMAS](../../docs/contracts/WIRE_SCHEMAS.md).

The engine's design (membership, roles, the wire, ingest, the roster check, open groups) lives in pp-cpp-comms
[docs/projects/group-chat/DESIGN.md](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md). This file keeps what the user sees and the
app's storage behind the engine's stores: the SQLite tables and prefs, the UI surfaces, and the invite card's
Decline / Block inviter.

---

## Resolved product decisions

Moved to pp-cpp-comms [DECISIONS G001–G005](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DECISIONS.md#g001--invite-authority-owner-only-v1-role-extensible-schema).

---

## Architecture overview

Moved to pp-cpp-comms [DESIGN § Architecture overview](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#architecture-overview).

---

## Roles and permissions

Moved to pp-cpp-comms [DESIGN § Roles and permissions](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#roles-and-permissions).

---

## Membership event wire schema

Moved to pp-cpp-comms [DESIGN § Membership event wire schema](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#membership-event-wire-schema).

---

## Invite spam controls

The policy and enforcement layers 1–2 moved to pp-cpp-comms [DESIGN § Invite spam controls](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#invite-spam-controls).
What stays here:

- The profile setting `group_invite_policy` is stored in `ProfilePreferences` (profile `prefs.json`); the app hands it
  to the engine. Its screen: [§ UI surfaces](#ui-surfaces).
- Layer 3, **per-invite UI** — Decline, Block inviter (sets contact `trust=blocked`).

---

## Group wire envelope (D095)

Moved to pp-cpp-comms [DESIGN § Group wire envelope (D095)](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#group-wire-envelope-d095).

---

## Storage

### profile.db additions

**`group_targets`** — seq/epoch per group (parallel to `chat_targets`):

| Column | Notes |
|--------|-------|
| `group_id` | PK |
| `local_thread_id` | FK to threads.id |
| `session_epoch` | default 1 |
| `next_outgoing_seq` | default 1 |

**`group_rosters`** — canonical membership:

| Column | Notes |
|--------|-------|
| `group_id` | PK part |
| `member_identity` | PK part — communicating identity value |
| `contact_id` | local Contact.id (optional) |
| `role` | owner \| admin \| member |
| `joined_at` | unix ms |

**`group_metadata`**:

| Column | Notes |
|--------|-------|
| `group_id` | PK |
| `owner_identity` | current owner communicating identity |
| `title` | Shared group name (owner rename / create). Clients may also keep a local override on `threads.local_title` (not synced). |

### Dual title display

| Priority | Source | Synced? |
|----------|--------|---------|
| 1 | `threads.local_title` | No (device-only nickname) |
| 2 | `group_metadata.title` | Yes (`group_renamed`) |
| 3 | `threads.title` cache / `"Group chat"` | Denormalized |

When a local override is active, UI may show the shared name in the subtitle (`Shared: …`). Owner “Rename for everyone” updates metadata + fans out `group_renamed` DMs; it does not clear peers’ `local_title`.

**`pending_group_invites`**:

| Column | Notes |
|--------|-------|
| `invite_nonce` | PK |
| `group_id`, `inviter_identity`, `invitee_identity` | |
| `status` | pending \| accepted \| … |
| `expires_at`, `created_at` | |

### threads table

Populate `group_id` column when `kind=group`. `Thread.group_id` field in C++ struct.

### sync_state (thread.db)

Group scope: `peer_identity_kind=group`, `peer_identity_value={group_id}` (D076 generalization of 1:1 PK).

### Tables added later

- **`group_changes`** (group_id, change_id, change_json, received_at, line_shown) and `group_rosters.added_by` (o2,
  G018; [DATA_LAYOUT](../../docs/contracts/DATA_LAYOUT.md)). Changes are not in the account locker.
- **`group_pending_sends`**: the sends a dissolve still owes (G016), a row per member (`group_dissolved`) and per
  outstanding invitee (`group_invite_refused`), written in the transaction that ends the group and removed once each
  copy is queued.
- **`group_invite_links`**: an invite link's secret, encrypted under the profile's data key, kept where the link was
  made to show it again (G021, o5).

These implement the engine's `IGroupRosterStore` and `IGroupInviteLinkStore` (pp-cpp-comms [DESIGN § Storage](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#storage)).

---

## Inbound ingest

Moved to pp-cpp-comms [DESIGN § Inbound ingest](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#inbound-ingest).

---

## UI surfaces

| Surface | Location |
|---------|----------|
| Create group | Contacts or inbox action |
| Group roster | Thread menu / working set |
| Invite card | Direct thread bubble (structured actions) |
| Block invites setting | Me → Security or Messaging prefs |
| Fork group | Thread menu → select members |

Also shown:

- **Invite card:** Accept / Decline / Block; after one, the card is resolved in place (actions cleared; status line text).
  A refused invite (G014): the invitee drops the pending local group and shows the refusal.
- **Unreachable owner (G009):** a local advisory card in the chat — Fork / Message owner / Got it.
- **Member check (G013):** "checking members" while the check runs; "you were removed" when it finds us out.
- **Dissolved (G016):** the chat stays read-only with the line "{owner} dissolved this group".
- **Removed (G020):** "You were removed by {signer}"; a newer owner statement that simply no longer lists us shows
  "You were removed from the group", naming no one.
- **Invite link (G021):** group info's "Invite link…" (`GroupLinkSheet`: text, QR, expiry, Revoke link…) and, for the
  owner and admins, the live links with Revoke; a link scanned, pasted or opened goes to `GroupJoinPrompt` (the preview
  sheet, or the refusal in plain words) — [SCANNING](../../docs/ui/SCANNING.md).
- **Made during a call (G022):** an invite with `context: "call"` shows as a banner in that call.

---

## Phasing checklist

Moved to [PHASES.md](PHASES.md) (C4 here; the engine's phases in pp-cpp-comms).

---

## Out of scope (explicit)

Moved to pp-cpp-comms [DESIGN § Out of scope (explicit)](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#out-of-scope-explicit).

---

## Restore and roster sync (proposed, 2026-10-25)

Moved to pp-cpp-comms [DESIGN § Restore and roster sync](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#restore-and-roster-sync-proposed-2026-10-25).

---

## Open groups (G017–G023)

Moved to pp-cpp-comms [DESIGN § Open groups (G017–G023)](https://github.com/people-post/pp-cpp-comms/blob/main/projects/group-chat/DESIGN.md#open-groups-g017g023).
