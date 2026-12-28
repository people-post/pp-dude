# Call screen

What the user sees of a call, in the app: the ring on screen, the call screen and its modes (the phone's page and chip, the desktop's card and picture), the video tiles and the spotlight, the failed page, and the phone's own call screens. Its architecture: [docs/architecture/CALLS.md](../../docs/architecture/CALLS.md); its decisions: [DECISIONS.md](DECISIONS.md) (V018, V031, V059 and V064 kept their numbers when they moved from pp-cpp-comms' p2p-av-calls, 2026-12-09; new ones are `CU…`).

The call itself is pp-cpp-realtime's ([calls and live modules](https://github.com/people-post/pp-cpp-realtime/blob/main/docs/architecture/CALLS.md), [p2p-av-calls](https://github.com/people-post/pp-cpp-realtime/blob/main/projects/p2p-av-calls/README.md), [live-sessions](https://github.com/people-post/pp-cpp-realtime/blob/main/projects/live-sessions/README.md)).
