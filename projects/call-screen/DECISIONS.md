# Call screen — decisions

<!-- V018, V031, V059 and V064 moved from pp-cpp-comms' docs/projects/p2p-av-calls/DECISIONS.md (capability-repos CR025), 2026-12-09, with their numbers; their history is p2p-av-calls'. -->

What the user sees of a call: the screen and its modes, the video on it, the spotlight, the ring over a call. The call's own decisions (sessions, paths, keys, media) are pp-cpp-realtime's [p2p-av-calls](https://github.com/people-post/pp-cpp-realtime/blob/main/projects/p2p-av-calls/DECISIONS.md). New ones here are `CU` + three digits.

## V018 — Video capture / render path in SDL + RmlUi shell

**Date:** 2026-07-28  
**Decision:** a3 video uses this pipeline (1:1 LAN):

```text
SDL3 camera (capture) → YUV/RGBA convert → platform HW H264 encode (V017)
  → libdatachannel video Track + H264RtpPacketizer
  → DTLS-SRTP (existing PC)
  → H264RtpDepacketizer → platform HW decode → RGBA
  → persistent GL texture → shell RML video tiles (layout)
```

### Capture

- Init camera on demand: `SDL_InitSubSystem(SDL_INIT_CAMERA)` (same pattern as audio — do not fail window bring-up).  
- Open device only when user **enables camera** (V009); closing camera on disable.  
- Prefer front-facing when `SDL_GetCameraPosition` reports it.  
- **Orientation:** SDL does not apply sensor orientation. Before encode/preview, rotate via `CameraCaptureOrientation` — Android: `ACAMERA_SENSOR_ORIENTATION` + `Display.getRotation()` (CameraX compensation); iOS: conventional facing angles + interface orientation; desktop: identity. Portrait mobile encodes ~360×640 after rotation; desktop ~640×360. **Mobile UI is portrait-locked** (manifest/plist + `SDL_HINT_ORIENTATIONS`) until free rotation + EGL/live re-orient are hardened — display rotation for capture is effectively fixed while locked.  
- **Render fit:** `CallVideoTileRenderer` letterboxes/pillarboxes into `#call-remote-tile` / `#call-local-tile` (do not stretch).  
- Permissions: OS privacy prompts via SDL; Android `CAMERA` (+ runtime) + link `camera2ndk` for metadata; **iOS** `NSMicrophoneUsageDescription` + `NSCameraUsageDescription` + `AVAudioSession` before capture (V016).

### Peer connection

- Always add **audio + video** tracks in the initial offer/answer (V019) — not only when `media_mode == video`, and not via mid-call renegotiation for camera toggle.  
- When camera off: keep the video m-line; do not send frames; remote UI shows placeholder — not a black full-screen surprise.  
- Signal `video_enabled` on participant media (design entity already has `{ audio_muted, video_enabled }`); reuse roster / lightweight control as needed — no new push type.

### Render in shell (chosen approach)

**Chosen: layout-owned tiles + persistent GL texture updates** (not a free-floating post-Present overlay).

| Approach | Verdict |
|----------|---------|
| **A. Shell RML placeholders** (`data-if` video stage) + **persistent `TextureHandle`** updated with `glTexSubImage2D` / `CallbackTextureInterface::SetTextureHandle` | Optional — Rml `CallbackTexture` release calls `ReleaseTexture`/`glDeleteTextures`, so app-owned handles need careful lifetime transfer |
| **B. Custom `<call-video-tile>` element `OnRender` + app-owned persistent GL tex** (`glTexSubImage2D`, letterbox `RenderGeometry`) | **Adopt** — paints in document stacking (below banner/dialogs); app keeps texture ownership; DirtyCallChrome only |
| **C. OpenGL blit after `Context::Render` / `PresentFrame`** | Reject — breaks stacking (video over banner), hit-testing, safe-area |
| **D. Remount full shell when video / Accept appears** | **Forbidden** — destroys chat panes / broke Samsung Accept hit-test. Layer identity uses `RemountCallChrome` (dedicated mounts only); video stage/PiP inside an already-mounted bar stays `data-if` + `DirtyCallChrome` ([WINDOW_SHELL](../../docs/ui/WINDOW_SHELL.md)) |
| **E. `GenerateTexture` every frame** (full reallocate) | Reject for steady state — GC/alloc cost at 15–30 fps |

**UI composition (1:1 a3; V019 — same in-call for Voice/Video start):**

1. In-call chrome is unified once connected: icon mute / camera / leave + meters / elapsed (allowed on voice-started calls too). Compact layout uses a stacked bar so controls stay on-screen.  
2. When remote (or local) video is active, expand an in-shell **stage** (still overlay, not a new nav tab): large **remote** tile; small **local PiP** when local camera on; placeholder / avatar when remote camera off. Compact bar-only when neither side has video frames.  
3. Camera toggle off → on requests permission + opens SDL camera (encode starts then).  
4. Chrome gate: `CallChromeSync` — **layer identity** → `RemountCallChrome`; **labels / pulse / meters / video flags** → `DirtyCallChrome` without remounting the in-call mount (frame pixels update in place).

**Threading:** decode/upload on media thread → hand RGBA or GPU upload to UI thread before `Context::Render` (same discipline as audio level meters today). Never touch GL from the capture thread without a documented share context (prefer UI-thread upload).

**Rationale:** Reuses SDL camera + GL3 render interface already shipping; avoids Chromium; keeps call chrome in the shell model proven in a2.  
**Alternatives:** Full-screen native video widget (rejected for a3 shell unity); GStreamer pipeline (rejected — V014).

---

## V031 — Call chrome modes (Minimized / Expanded / Immersive)

**Date:** 2026-08-05  
**Status:** Accepted (implementing)  
**Decision:** In-call UI has **three modes** with clear jobs — not arbitrary window sizes.

| Mode | Job | Default |
|------|-----|---------|
| **Expanded** | Top call bar (+ stage when video); multitask under it | 1:1 on join |
| **Immersive** | Call is primary surface; full participant grid (voice avatars now, video tiles later) | Group / `show_roster` on join |
| **Minimized** | Ambient presence while using the app | Explicit collapse only |

### Mode ladder

```text
Immersive  ↔  Expanded  ↔  Minimized
```

One-step transitions only (no Immersive → Minimized in one fling). Restore from Minimized returns to the last non-minimized mode.

### Gestures (top-anchored chrome)

| Mode | Gesture | Result |
|------|---------|--------|
| **Expanded** | **Tap** non-button call chrome (bar / stage) | → Immersive |
| **Expanded** | **Tap** outside call chrome (not on modal overlays) | → Minimized |
| **Immersive** | Swipe / pull **down** on non-button chrome, **or** pull **down** starting in the people list when `scrollTop == 0` | → Expanded |
| **Minimized** | **Tap** chip | Restore last Expanded/Immersive |
| **Minimized** | **Drag** chip | Reposition; snap to corner |
| **Minimized** | Swipe | **None** (avoids fighting drag) |

**Hit-test model (Expanded):** the mount layer is `pointer-events: none` except the visible bar/stage; taps outside chrome reach the shell and dismiss to Minimized (click is consumed — chat controls underneath do not activate). Tap on chrome (not buttons) enters Immersive.

**Hit-test model (Immersive):** button → control; scroll region (when not at top / not pulling down) → scroll; everything else → mode swipe. Same idea as `ShellBottomSheetGesture` (ignore buttons; scroll-at-top handoff).

**Hard rules:** Ring stays modal. No gesture ends the call. Escape/back still does not hang up. Immersive keeps visible expand control mirroring pull-down dismiss. Mode changes remount `#shell-call-in-progress-mount` only (`RemountCallChrome`); re-attach gestures after remount.

**Rationale:** Multitasking needs a true minimize; group voice needs everyone visible — Expanded cannot honestly show 8–16 peers. Three jobs beat three decorative sizes. Pull-down to leave Immersive matches list overscroll-at-top and reuses sheet gesture patterns.

**Alternatives rejected:** Three free-floating resizable windows; pinch-to-mode-change; swipe-to-end; side-pad-only Immersive swipes as v1 layout; OS PiP / post-Present overlay (still V018).

**Cross-link:** V018 (in-shell tiles); V019 (unified in-call); [WINDOW_SHELL.md](../../docs/ui/WINDOW_SHELL.md); [DESIGN.md](https://github.com/people-post/pp-cpp-realtime/blob/main/projects/p2p-av-calls/DESIGN.md) UI sketch.

---

## V059 — Spotlight one person in Immersive

**Date:** 2026-11-04
**Status:** Accepted (Hongwei, 2026-11-04). Implemented: `gui/CallSpotlight.h`, `gui/CallActiveSpeaker.h`, `ShellCallChromeRml`, `CallVideoTileRenderer` (fill). Point 2 amended by CU001 (2026-12-03).

**Context:** Immersive (V031) shows every participant as an equal card. People want one person bigger — the peer in a 1:1 call, the one speaking or the one they care about in a group.

**Decision:**
1. **A tap on a card spotlights that person.** Their card fills the call area; everyone else lines up in a strip of small cards below, and a tap on one of those spotlights them instead. A grid button in the header goes back to the grid. A tap on the spotlight itself does nothing (a double tap toggles fill / fit, and with a remount between taps a tap-to-leave would toggle twice).
2. **Defaults.** A 1:1 call's Immersive spotlights the peer (the self-view is a strip card; a tap swaps them). A group call spotlights its **active speaker** (`CallActiveSpeaker`: a peer whose level, `MediaStreamHealth::peak_level`, stays at or above 0.08 for 0.6 s; the spotlit one keeps it at least 3 s and gives it up only once quiet while someone else speaks; when everyone is quiet the last speaker stays) and shows the grid until someone speaks. The user's choice holds while that person is in the call and wins over the speaker; "back to grid" holds until the next tap; all reset with the call.
3. **Fill or fit.** The spotlit tile covers its area, cropped evenly (`fit="fill"`); a double tap shows the whole frame, letterboxed (`fit`) — for a sender holding the phone the other way. Strip cards fill; grid cards fit, as before.
4. **The chrome remounts on a spotlight change** (who, fill / fit), like a mode change; the spotlit row and the strip's rows are bound arrays of their own (`call_in_progress_spotlight_rows`, `_strip_rows`), not filters over the roster.
5. **No cost on the wire or the battery:** the spotlit tile draws the same decoded stream, larger.

**Later:** pinch to zoom in the spotlight; for a sharper group spotlight, a higher layer from that sender (simulcast). The speaking level (0.08) is a first guess: tune it from phone calls (the lab's probes send silence).

**Alternatives rejected:** A draggable floating self-view in 1:1 (a strip card does the job with one layout); tap-the-spotlight-to-leave (see 1).

## V064 — Call waiting (Hold & Accept): not now

**Date:** 2026-11-07
**Status:** Accepted (Hongwei, 2026-11-07) — **implemented 2026-11-07** (the clearer conflict ring, "Call back", the system screen rule below; the current rule is [CALLS.md](https://github.com/people-post/pp-cpp-realtime/blob/main/docs/architecture/CALLS.md), the Conflict rows and § The phone's own call screen). Answers Kenneth's [PROPOSAL-call-waiting.md](https://github.com/people-post/pp-cpp-realtime/blob/main/projects/p2p-av-calls/PROPOSAL-call-waiting.md) with its alternative. V055 3 (several may ring, one call has media) unchanged.

**Context:** A second PP call ringing during a call offers End & accept / Ignore. Kenneth proposed Hold & Accept with a Switch row (two open 1:1 calls, one with media, the held side shown "On hold" via V060). The client side is days; the calls side is not: two open calls with one running media means about four weeks, because today:

- `LiveMediaClaim::Acquire` force-tears-down the call bound to the seat — a second call takes the seat by ending the first one's media, not by parking it.
- `LiveLinkCoordinator` allows one live bundle per device: an outbound `StartLink` tears the others down, and an inbound hello for another call gets `RejectBusy` (`OtherBundleBusy`).
- `LiveCalls::Active()` assumes one active call; call state, chrome and the presenter read "the" call.
- A held call's path cannot re-anchor: `CallDirectPath` gates on the engine running, so a held call loses its path and resume is a reconnect.
- The peer keeps sending media to the held side: `on_hold` (V060) is a label, nothing pauses the peer's TX.
- The phones are set up for one call: CallKit `maximumCallGroups = 1`, `supportsHolding = NO` (`CallSystemUi_Ios.mm`); Android has one call notification.

**Decision:**

1. **No Hold & Accept for now.** A ring over a call keeps End & accept / Ignore; one open call.
2. **The ring says what accepting does:** "{caller} is calling" and "Accepting ends your call with {name}." (a group's call: "…your call in {group}."; the caller being that call's peer: "…your other call with {caller}."). The app's background alert for it says the same.
3. **A ring over a call never goes to the phone's call screen** (CallKit, Android's call notification). Their Answer would end the call in the app without saying so — it did, silently, with the app in the background. The app rings it; the push's call waiting for it is ended, an Answer given on that push's call is not applied (a Decline is). A call answered on CallKit stays there while the second rings in the app.
4. **"Call {name} back?"** once the call taken in its place is over and no other call is up: Call back calls the ended 1:1 call's chat, voice or video as it was. Not for a group's call (it goes on; its chat's call bar offers Join), nor when the caller was that call's peer.

**Revisit when** call waiting is designed as a decision of its own, covering: a seat that can park a call (hand the media epoch to another call and back without tearing the first down); two bundles per device (a held leg kept, the busy rule per call); the peer pausing its TX on a remote `on_hold` (and resuming); a held call's path policy (kept warm or re-anchored on resume, with a timeout); CallKit holding (`supportsHolding`, two call groups) and Android's two calls.

**Rationale:** The proposal's own alternative gets most of the value — no surprise that a call ends, and an easy way back — at no protocol or media cost; the system screen rule closes the one path where a call ended with no word at all.
**Alternatives:** Hold & Accept now (four weeks, mostly the media stack); words on the system screen's ring (CallKit and Android's call style take a caller name, not a sentence, and Answer stays one tap).

## CU001 — Group calls no longer spotlight the active speaker by themselves

**Date:** 2026-12-02 (amends V059)
**Status:** Accepted (Hongwei, 2026-12-03). Implemented: `gui/CallSpotlight.h` (the user's tap only), `CallController::NoteActiveSpeaker` (`CallActiveSpeaker::Update` still runs each tick: the speaking ring reads what it heard), `ShellCallChromeRml` (the phone tiles and the desktop's group grid and roster cards carry `row.speaking`), `ShellHost::HandleDismiss` (Escape / back returns to the grid after an open dialog, layer or pushed page).

**Context:** V059 2 made a group call spotlight its active speaker. Testers found the picture jumping to whoever talks distracting, and wanted to pick who is big themselves.

**Decision:**
1. **A group call shows the grid until the user taps someone** (phone and desktop). Only the user's tap spotlights; a spotlight stays until the user taps another person or goes back to the grid. 1:1 calls are unchanged (the peer is big by default).
2. **The speaking highlight stays.** Whoever is heard has the lit border (`row.speaking`, from `CallActiveSpeaker::Speaking`), on the phone tiles and on the desktop cards too. `CallActiveSpeaker`'s debounce is kept for it; its `Current()` no longer decides anything on screen.
3. **Leaving the spotlight (group calls):** a tap on the big tile, the grid button, and Escape / system back (after an open dialog, layer or pushed page, before the platform's own back) all return to the grid. Fill / fit moves from a double tap to a small corner button on the big tile, because the engine sends a click for the first tap of a double tap, so one tile cannot have both. 1:1 calls keep their double tap.
4. **Media is unaffected.** V059 5 stands: the spotlight is a UI field; subscriptions, quality and decode counts do not read it.

**Alternatives rejected:** a setting to turn auto-spotlight on (one more switch for something nobody asked to keep); a delayed single tap to keep the double tap (adds a lag to every tap).
