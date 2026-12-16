# PP

**PP** is an AI-centric browsing shell (repo: `pp-dude`) built with **SDL3** and a **hard-forked [RmlUi](https://github.com/mikke89/RmlUi)** (RML/RCSS UI).

Product tagline: *The internet, rendered for you.*

Branding and the PP vs pp-dude naming rule: [docs/ui/PRODUCT_BRANDING.md](docs/ui/PRODUCT_BRANDING.md).

## Features

- Cross-platform native window (Linux, Windows, macOS)
- RmlUi hard fork via sibling / FetchContent [`pp-cpp-ui`](https://github.com/people-post/pp-cpp-ui)
- MCP-oriented action routing and LLM UI generation scaffolding

## Build

See [docs/ops/BUILD.md](docs/ops/BUILD.md). Documentation map: [docs/README.md](docs/README.md); which repository holds which doc: [§ Where docs live](docs/README.md#where-docs-live).

## Third-party notices

The third-party code and assets in this repository (fonts, icons, the vendored `third_party/`, the SDL Java glue, and
the app's window host, derived from RmlUi's backend and changed by pp) are listed with their licences in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) (pp-specs cpp-source-layout CS023). The UI engine is a hard fork
of RmlUi 6.2 (MIT), changed by pp in `pp-cpp-ui`, which lists it in its own notices. The app ships this file joined with
every pinned library's and shows it under Help → Open-source licences.
