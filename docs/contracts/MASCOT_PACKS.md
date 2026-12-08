# Mascot look packs

**Tier:** contract

**Status:** Built (mascot look packs, steps P2/P3), not yet live: the root keys and the API
paths are placeholders (§ Open items), so the app neither fetches nor takes a pack yet. Format 1 never shipped before
this shape (no compatibility with any earlier draft).
**Related:** [SIGNED_EXTENSIONS.md](SIGNED_EXTENSIONS.md) (signed bytes, typed blobs, the receiver's order),
[DATA_LAYOUT.md](DATA_LAYOUT.md) (`{data_dir}/mascot/<authority>/`, `ai_dot_look`), [COMPATIBILITY.md](COMPATIBILITY.md),
[SERVICE_ENDPOINTS § Service categories](SERVICE_ENDPOINTS.md#service-categories) (multi-relay MR009: authority and
carriage are separate), release-compatibility INVENTORY S5–S6.

The assistant mascot's looks can change without an app release: the app fetches two public, signed JSON files from a
source at most once a day — today the home provider's HTTP address, a mirror (§ Sources) — a key list signed by a root
key compiled into the app, and a pack signed by a key of that list; it checks all of it, and joins the pack's looks to the built-in ones (a–g everyday, h Christmas). A pack can add
looks, replace an everyday look's drawing, and show a look on given dates (holidays) to users whose look setting is
Automatic. A pack holds only pictures (SVG) and style rules (a checked subset of RCSS): no code.

Code: `src/gui/shell/MascotPackFile.{h,cpp}` (format, constants, reading), `MascotPackRules.{h,cpp}` (the content
rules), `MascotPackCache.{h,cpp}` (disk), `MascotPack.{h,cpp}` (joining, the looks in use), `src/gui/MascotPackController.{h,cpp}`
(the sources in order, apply, crash guard, preview), `src/gui/MascotPackHttpSource.{h,cpp}` (the home provider's HTTP
source; built in `src/app/Application.cpp`), `src/gui/tools/MascotPackCheckMain.cpp` (the rules as a command),
`scripts/mascot/pack_mascot.py` (key lists, packs, preview).

## Where

| Constant (the only place each is set) | Value |
|---|---|
| `kMascotRootKeysB64` (`MascotPackFile.h`) | two slots, primary and backup, both `""` — **placeholders**: no root, so nothing is cached, fetched or taken |
| `kMascotPackMinVersion` (`MascotPackFile.h`) | `1` — raised to the published pack version at each app release |
| `kMascotPackMaxVersion` (`MascotPackFile.h`) | `1000000000` — the ceiling for pack and key-list versions |
| `kMascotKeysPath` (`MascotPackHttpSource.h`) | `/v1/mascot/keys` — the home provider's HTTP source only; **placeholder**, to be confirmed by the API owner |
| `kMascotPackPath` (`MascotPackHttpSource.h`) | `/v1/mascot/packs` — the same |

## Sources

Who signs and who carries are separate ([MR009](../../projects/multi-relay/DECISIONS.md#mr009--every-connection-has-a-category-signed-content-is-carried-by-any-of-them)
points 3 and 6). The files are **software data**, signed by the software's publisher: the roots compiled into the build
(our org for our builds). Any source may carry them; a source is trusted for availability only, never for content.

- The app asks an **ordered list of sources** (`MascotPackController::Ports::sources`). Each source answers two
  questions over its own transport — "the newest key list" and "the current pack" — with bytes; the controller knows
  a source only by its name (for the log) and never sees an address.
- Each file is taken from the **first source whose answer verifies** (§ Validation): a source with nothing, or with a
  file that does not verify or is older than the one stored, passes to the next. The key list and the pack are asked
  separately, so they may come from different sources.
- **Today there is one source**, `home-http`: the home provider's HTTP address, a mirror. It is built in the app layer
  (`MascotPackHttpSource`) from the selected backend table's client-compat address (`BackendTable::client_compat_url`;
  for `prod`, `staging`, `dev` and `PP_BROWSER_ORIGIN` that is `https://<origin>/api/relay`, the org relay's base; a
  custom backend names its own): `GET <base>/v1/mascot/keys` and `GET <base>/v1/mascot/packs`. A backend without that
  address gives no source, so no packs. The UI demo has no backend and never fetches.
- Sources to add later without changing the controller, the cache or this format: a relay's file service, content by
  id from mesh nodes, a small signed pointer with the body fetched by its hash (MR009 3). None is built.

## What the home provider's HTTP source must do (API owner)

What this one source must do; any later source serves the same files under its own transport.

- `GET <base>/v1/mascot/keys` → `200` with the current key list file (§ The key list), `Content-Type:
  application/json`, at most 64 KB. `GET <base>/v1/mascot/packs` → `200` with the current pack file (§ The pack), at
  most 512 KB. Anything else (404 while nothing is published, 5xx) is "nothing new" from this source; the app tries
  again the next day.
- Both are **anonymous**: no auth, no cookies, nothing per user. The source serves the files as they were uploaded
  (the signatures cover their bytes); it never edits them. They come from a bucket of the API owner's; how they are
  uploaded is theirs to define (publishing: [ops/MASCOT_PACKS_PUBLISHING.md](../ops/MASCOT_PACKS_PUBLISHING.md)).
- Caching: any CDN cache time up to a few hours is fine (devices fetch at most daily). A republished file must replace
  the old one at the same path; no redirects (the app does not follow them).
- It serves the publisher's files as they are: a pack signed under the build's roots is the same pack whichever source
  or backend carried it (§ Cache).

## The key list (format 1)

```json
{"format_version": 1, "payload_b64": "<payload bytes>", "sig_b64": "<typed ML-DSA-65 signature by a root key>"}
```

Payload: `{"list_version": 3, "keys": [{"key_id": "sign-2026a", "public_key_b64": "<typed key>", "not_before":
1767225600, "not_after": 1924991999}]}` — at most 8 keys; ids `[a-z0-9-]{1,32}`, unique; times Unix seconds, both ends
included. Signed bytes: `"pp-browser:mascot-keys" 00 ‖ u8 1 ‖ LenBytes(payload) ‖ ext area (u64 0)`. Accepted when
signed by **either** compiled root and `list_version` (1…10^9) is not below the list stored for these roots; the app
stores the verified file and checks it against the roots again at every load. Taking a key out of a newer list revokes
it on every device at its next list fetch; a key past `not_after` (device clock) is not used.

## The pack (format 1)

```json
{
  "format_version": 1,
  "key_id": "sign-2026a",
  "payload_b64": "<standard base64 of the payload's exact UTF-8 bytes>",
  "sig_b64": "<typed ML-DSA-65 signature, standard base64: 0x01 ‖ 3309 bytes>"
}
```

Signed bytes (SIGNED_EXTENSIONS § Signed bytes; the `u8` is `format_version`, read outside):

```
"pp-browser:mascot-pack" 00 ‖ u8 1 ‖ LenUtf8(key_id) ‖ LenBytes(payload) ‖ ext area (u64 0: format 1 has no entries)
```

The signature covers the key id and the payload bytes as they are (no JSON canonicalisation). It verifies with the
key `key_id` names in the stored key list, valid now. Unknown outer fields are ignored (the tool's preview file has no
`key_id` or `sig_b64` and `"preview": true`).

The payload:

```json
{
  "version": 12,
  "looks": [
    {
      "id": "snow-2026",
      "names": {"en": "Snowy", "zh-Hans": "雪人"},
      "icon": "<svg …>…</svg>",
      "layers": [
        {"part": 0, "classes": "", "svg": "<svg …>…</svg>"},
        {"part": 1, "classes": "ai-dot-eyes-front ai-dot-open", "group": "", "svg": "<svg …>…</svg>"}
      ],
      "rcss": ".ai-dot--pack-snow-2026.ai-dot--blink .ai-dot-eyes-front { animation: 1.2s cubic-in-out pack-snow-2026-bob; } @keyframes pack-snow-2026-bob { from { transform: translateY(0%); } 50% { transform: translateY(-8%) scale(1.05); } to { transform: translateY(0%); } }",
      "motion": {"tempo": "normal", "idle": ["blink", "sway"]},
      "act": "xmas-sleigh"
    }
  ],
  "schedule": [{"look": "snow-2026", "from": "2026-12-27", "to": "2026-12-31"}],
  "replace": {"d": "plain-blue"}
}
```

| Field | Meaning |
|---|---|
| `version` | Integer 1…10^9, one more than the published pack each time (the tool enforces it) |
| `looks[].id` | `[a-z0-9-]{1,32}`, unique, not a built-in id (`a`–`h`) nor a word the pref uses (`auto`, `none`, `default`) |
| `names` | Settings button text by language tag (exact tag, then primary subtag, then `en`) |
| `icon` | Optional SVG for the Settings button (else the default look's picture) |
| `layers[]` | 1–24 SVG layers in drawing order: `part` 0 back bubble, 1 front, 2 over both; `classes` / `group` from the built-in looks' classes, so the built-in idle keyframes move them |
| `rcss` | Optional style rules scoped to `.ai-dot--pack-<id>` (§ Rules) |
| `motion` | `tempo` `normal` / `calm` / `slow`; `idle`: the built-in idle actions the look rotates through (unknown names are dropped; none known or none given: the default look's rotation) |
| `act` | Optional act played **only on a tap** (`xmas-sleigh` today; an unknown name: the usual poke). The format has no field that plays anything by itself |
| `schedule[]` | Automatic shows `look` from `from` to `to` (both included, real dates with their year: no yearly rule) |
| `replace{}` | An everyday built-in look (`a`–`g`) drawn with a pack look instead; it keeps its id, weekday and Settings place |

Precedence: the date table is read before the weekday, so a scheduled day wins over `replace`; on a day both the
pack's table and the built-in Christmas days (12-20…12-26) hold, the pack's look wins; the built-in Christmas look
stays the fallback for days the pack does not cover. Holiday looks show only under Automatic (Kenneth 2026-12-02).

## Validation

In the receiver's order (SIGNED_EXTENSIONS § The receiver's order); any failure refuses the **whole** file:

1. Size (pack ≤ 512 KB, key list ≤ 64 KB); outer JSON; `format_version` = 1.
2. `payload_b64` base64; `sig_b64` a typed signature; the pack's `key_id` plain.
3. The key list: a root's signature, `list_version` ≥ the stored one. The pack: its key in the stored list and valid
   now, then `VerifyTyped` over the rebuilt signed bytes.
4. `version` between the higher of `kMascotPackMinVersion` and the cached version, and 10^9; not on the device's
   blacklist.
5. Limits: ≤ 16 looks, ≤ 24 layers each, SVG ≤ 64 KB, RCSS ≤ 32 KB, ≤ 32 date entries, names ≤ 64 bytes of
   well-formed UTF-8 plain text (no `< > & { } "`, control characters or bidirectional controls U+200E/200F,
   U+202A–202E, U+2066–2069), dates `YYYY-MM-DD` in order, tables naming only looks in the pack.

### Rules (`MascotPackRules.h`)

- **Layer classes and groups**: only the built-in looks' own `ai-dot-…` classes (computed from the built-in pack).
- **SVG** (layers and icon): one well-formed `<svg>` root (XML declaration and comments allowed before it); at most
  2000 elements nested at most 32 deep; no DOCTYPE, ENTITY or CDATA, no `script`, `style`, `image`, `foreignObject`,
  `iframe`, `a`, `filter`, `fe…`, `mask`, `pattern`, no event attributes (`on…=`), no `javascript:` or `data:`;
  `href` / `xlink:href` and `url(` only to `#id` inside the picture; at most 16 `<use>`, each of an element that holds
  no `<use>` (no chains: the built-in reindeer use `<use>` this way). PNG is not accepted in format 1.
- **RCSS**: comments become spaces, and that text is what is checked and what is put into the document; no strings,
  escapes, `!important`, `url(` or control characters but tab, line feed and carriage return; only rules and
  `@keyframes` (every other at-rule refused: `@import`, `@media`, `@decorator`, `@spritesheet`, `@font-face`, …).
  Every selector of a comma group starts `.ai-dot--pack-<id>`, may add state classes on that element
  (`ai-dot--<idle action>`, `ai-dot--shown`, `ai-dot--pack`), then needs at least one descendant (space) or child
  (`>`) step of whitelisted layer / figure classes: no `~`, `+`, ids, tags, attributes, pseudo-classes or `*`, and no
  rule on the mascot's own element (it carries the dot's placement). `@keyframes` names start `pack-<id>-`; stops are
  `from`, `to` or 0–100%. Properties: `transform` (only `rotate`, `scale` 0.5–1.5, `translate` in percent ≤ 50, the
  same inside keyframes), `transform-origin` (keywords or 0–100%), `opacity` 0–1, `visibility`, `animation*` (names
  `pack-<id>-…`), `transition*`; every animation or transition duration at least 100 ms. Per look at most 64 rules,
  16 `@keyframes` (32 stops each) and 32 animation / transition declarations. The host gives a pack look's element
  `overflow: hidden` (`.ai-dot--pack`).

So the worst a signed pack can do is draw the mascot wrong: it cannot cover, hide or take taps from the rest of the
screen, and makes the app load nothing from anywhere.

## Client behaviour

- **Fetch**: 30 s plus a random part of up to 2 min after the first frame, and when the app comes to the front, once
  the run's interval has passed since the last try: 24 h plus a random 0–3 h chosen per run, so there is no fixed daily
  rhythm. A failed fetch counts as the try. Each fetch asks for the key list first, then the pack, each from the sources
  in order (§ Sources). Headers the home HTTP source sends: `Accept: application/json` only — no auth token, cookie,
  account or device id, `X-PP-Client` or User-Agent (pp-cpp-core's `HttpClient` sets no User-Agent; libcurl adds only
  `Host`). Public HTTPS only, size caps, no redirects, off the UI thread. Nothing is fetched while the build has no
  root key or there is no source.
- **Store**: a key list that passes and is newer than the stored one is stored (`keys.json`); a pack that passes is
  written whole to `{data_dir}/mascot/<authority>/<version>/` (§ Cache); neither is applied then: the next start, or the
  next return to the front with no act playing, loads again. The same pack version is skipped only when the stored
  copy still loads whole; a damaged copy is replaced by the same version.
- **Load**: the stored key list is checked against the roots, the pack against that list (its key present and valid
  now), the minimum and every rule, and each picture file must equal its payload text; anything failing gives the
  built-in looks — also for a pack that was in use (its key revoked or expired). Style rules the engine refuses give
  the built-in looks and blacklist that version.
- **Crash guard** (`guard.json`): armed from applying a pack to the first frame drawn after it, and from a pack look's
  first drawing in a run to the next frame; in the frame after a pack is applied the shell lays out and draws every
  picture of it once off screen, its Settings icons included, so those are loaded under the guard too. A normal move
  to the background or quit clears it. A start that finds it armed counts an unclean run for that version; **two in a
  row** put it on `blacklist.json` (never applied or taken again on this device), with the Diag line `mascot.pack
  what=blacklisted version=N`; a clean pass in between starts the count again, so one unrelated crash or a kill does
  not cost a good pack.
- **No reminders**: no notice, badge, prompt or setting about new looks (a product decision: new looks are a surprise).

## Cache

`{data_dir}/mascot/<authority>/`, one folder per **signing authority**, not per source or backend: `<authority>` is
`MascotPackAuthority` of the build's roots, the first 16 hex digits (lowercase) of BLAKE2b-256 over the root keys
(standard base64 as compiled), sorted, each once, each followed by a line feed. A pack signed under those roots is the
same pack whichever source carried it, so it is stored once; switching backends (prod, staging, a custom one) keeps
it, and a key list or pack version only rises across them. A build whose roots changed gets another folder and reads
nothing of the old one (it is fetched again). **No roots** (today's builds): no folder; nothing is read, written or
fetched. In it:

| File | What |
|---|---|
| `keys.json` | the key list as fetched (checked against the roots at every load) |
| `current.json` | `{"version": V}`: the newest pack stored |
| `<V>/pack.json` | the signed pack as fetched |
| `<V>/<look index>-<layer index>.svg`, `<V>/<look index>-icon.svg` | its pictures, names made by the app, never by the pack |
| `attempt.json` | `{"last_attempt_unix": T}` |
| `guard.json` | `{"armed": V, "unclean_version": V, "unclean_runs": n}` |
| `blacklist.json` | `{"versions": [V, …]}` |

A pack is written into `tmp-…/`, renamed to `<V>/`, then `current.json` is replaced atomically. Only the new version
and the one in use stay (the folder whose pictures are on screen is never removed). It is a cache: removing it costs a
fetch.

### The look pref

`ai_dot_look` (`preferences.json`) holds `auto`, `a`–`g`, or any `[a-z0-9-]{1,32}` id; an id no look in use names is
**kept** (prefs are read before any pack loads) and auto's look is drawn; Settings then lights "Automatic" without
changing the pref; only the user's own choice replaces it. Anything else reads back as `auto`.

**An older app** (before this change; `origin/main` `ConfigJson.cpp`, `ProfilePrefsFromObject`) reads any value other
than `auto` and `a`–`g` back as `auto` and writes `auto` the next time it saves the profile's preferences. So going
back to an older build loses a picked pack look (the mascot shows Automatic); nothing crashes and nothing else is
touched. It never reads `{data_dir}/mascot/`.

## Preview (test builds only)

`config.json` `dev_mascot_pack` (a file path; CMake `PP_DEV_MASCOT_PACK` bakes one in) makes the app load that local
file instead of the downloaded packs: no signature or key list is checked, every other rule is; its pictures go to
`{data_dir}/mascot-preview/` (refused without an absolute data folder); nothing is fetched or cached. Honoured only where the date override is
(`MascotPackPreviewPath`: a developer build, or a build with `PP_DEV_MASCOT_DATE` / `PP_DEV_MASCOT_PACK` baked in,
which CMake refuses for release builds). With `dev_mascot_date` it shows a holiday look on its day.
`pack_mascot.py preview` writes such a file without a key.

## Versioning and withdrawal

- A new pack is always the published version + 1 (`pack_mascot.py build --previous`), and the app takes no version
  above 10^9, so a mistyped huge number cannot lock devices out of later packs. The same for key lists.
- A republished pack with the **same** version is ignored by devices that hold a whole copy of it (nothing new to
  apply); a device whose stored copy is damaged replaces it with the same version. To change anything, publish a
  higher version.
- To withdraw or fix a look, publish a higher version without it (or fixed). Devices take it within a day or so.
- Each app release raises `kMascotPackMinVersion` to the published version, so an older pack still on the CDN cannot
  come back on a fresh install.
- A format change is a new `format_version` (and new paths); format 1 readers refuse it.

## Keys: rotation and revocation

- **Rotate the signing key** (routine): make a new signing key, publish a key list (version + 1) naming the new key
  (keep the old one listed until the new pack is out), publish packs signed by the new key under its `key_id`, then a
  key list without the old key.
- **Emergency revoke** (a signing key leaked): publish a key list without it (version + 1), signed by a root. Every
  device stops using packs signed by it at its next list fetch (within about a day), even a pack it was showing.
- **A root key**: changing the compiled roots needs an app update. The backup slot lets the owners keep signing key
  lists with the backup root if the primary is lost or must be retired, without an update; the next release then puts
  a new pair in the build.
- Roots are kept offline and sign only key lists; signing keys sign only packs.

## Privacy

Every device gets the same files; the requests carry no account, device, token or cookie, so a source learns only that
an address fetched the public files at some time (no fixed time of day, § Client behaviour). Today's one source is the
home provider's, listed in [privacy T2](../../projects/privacy/DESIGN.md#t2--what-the-home-providers-servers-see) with
the proposed privacy-policy sentence. Whether the API, its bucket and CDN keep access logs, and for how long, is the API
owner's to confirm (§ Open items); until then nothing may say "we keep no logs".

## How to publish a pack

Steps and commands (input folder, local preview, build and sign, upload, withdraw or replace):
[ops/MASCOT_PACKS_PUBLISHING.md](../ops/MASCOT_PACKS_PUBLISHING.md). `scripts/mascot/pack_mascot.py` takes any input
folder path; nothing in this repository assumes where the art is kept.

## Open items

- **Root keys**: who keeps the two root private halves and where (offline, apart), decided by the owner with the
  security owner; then `kMascotRootKeysB64` is set. Until then nothing is fetched or taken. A root change needs an app
  update (the backup slot covers losing one root).
- **The home HTTP source**: the two paths and the service address they go under (today the backend table's
  client-compat base, which for the built-in backends is the org relay's `/api/relay`; if the paths stay there they
  are relay routes and need a pp-relay-apis `SPECS.md` entry, AGENTS.md; where they are hosted is the owners' call),
  the bucket, the upload procedure, the cache time; whether access logs are kept and for how long.
- A pp-specs vector file for both signed byte layouts (SIGNED_EXTENSIONS § Vector files); today they are frozen by
  `MascotPackFileTest.TheSignedBytesAreFrozen`.
- Key validity uses the device clock: a device with a badly wrong clock may refuse a valid key until it is corrected.
