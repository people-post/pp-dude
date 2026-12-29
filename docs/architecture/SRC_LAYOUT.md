# Source layout

**Tier:** architecture

This repository follows pp-specs [cpp-source-layout](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/README.md)
for an application repository:

- `modules/` holds headless modules that leave for a library repository later.
- `src/` holds this app's own modules.
- Every folder is a module. There are no tier folders.

> **Status:** this is the target. The moves to it are under way ([§ Moving there](#moving-there)); until they finish,
> the tree still has `src/{lib,domain}/`, `src/gui/` (the mascot look pack only), `compat/` and `namespace pbr`. A
> difference between this page and the code is the code's to close (pp-specs repo-docs RD003).

## The tree

```text
pp-dude/
  modules/                 # headless, leave for a library repository later; never include src/
    broadcast/             # live broadcast: tickets, the announce feed, relay media, hub/ (BroadcastHub, workflows)
    social/                # public posts: entries, heads, bodies, IPostStore, PostAuthor
  src/                     # this app's modules
    platform/              # OS adapters, paths, assets, credentials, notifications, product branding, the window host
    config/                # the app's config, preferences, profiles, session state, secrets
    i18n/                  # the text catalogs and the localization service
    storage/               # the database: SQLite schemas, migrations, every store the libraries' ports ask for
    scan/                  # QR scanning: one camera scan at a time and the decoder
    ai/                    # the LLM client, turn planning and running, tools, MCP; hub/ (AgentSessions, AiTurnPool)
    product/               # the headless product: ProductStack, the profile session, the mesh, the participants
    view/                  # the pure UI library: documents, widgets, theme, gestures, view models, view ports
    present/               # fills the view from the product: presenters, settings commands, the controllers' wiring
    app/                   # the composition root: main, Application, Bootstrap, probes/
  tests/                   # cross-module tests
```

Each module keeps its tests in `<module>/tests/` and its test doubles in `<module>/testing/`. A module that owns
lifecycles keeps them in `<module>/hub/`, and its pure vocabulary and ports in `<module>/types/` (pp-specs CS003).

## Names

| Folder | Include prefix | Namespace | CMake targets |
|--------|----------------|-----------|---------------|
| `modules/broadcast/` | `"broadcast/…"` | `pp::broadcast` | `pp_broadcast`, `pp_broadcast_*` |
| `modules/social/` | `"social/…"` | `pp::social` | `pp_social` |
| `modules/calls_binding/` | `"calls_binding/…"` | `pp::calls_binding` | `pp_calls_binding` |
| `modules/voice_binding/` | `"voice_binding/…"` | `pp::voice_binding` | `pp_voice_binding` |
| `src/<module>/` | `"<module>/…"` | `pp::dude::<module>` | `pp_dude_<module>` |
| `src/app/` | `"app/…"` | `pp::dude::app` | `pp_dude_app`, the `pp-dude` executable |

A namespace belongs to one module (pp-specs CS001). `modules/` keep their own namespaces, so leaving this repository
changes no include and no namespace. Test executables are `pp_dude_<module>_test` (`pp_<module>_test` in
`modules/`). A module in `modules/` keeps pp-cpp-core's test helper names: CTest label `capability:<name>`, target
`pp_capability_<name>_tests`.

`pbr` and the `pp_browser_*` CMake names retire with the moves. The old names that are wire or data stay as they are,
because released apps read them:

- signed and domain strings (`"pp-browser-contact-v1:"`, `"pp-browser-link-offer:"`, `"pp-browser:peer-announce-tip"`, …);
- the `ppbrowser://` link scheme;
- file names on disk (`pp-browser.log`, the data folders);
- the runtime environment variables (`PP_BROWSER_ORIGIN`, `PP_BROWSER_PIN`, `PP_BROWSER_CONFIG`; pp-specs CS011);
- bundle and package ids.

## Dependency order

A module includes and links only modules in rows above its own, and the libraries it names:

```text
view                            pp-cpp-ui, pp-cpp-common
platform                        pp-cpp-core, pp-cpp-sdl, pp-cpp-ui
i18n, config                    platform
storage, scan, ai               config, i18n, platform; storage also the libraries whose store ports it fills
modules/broadcast, social       pp-cpp-core, pp-cpp-comms, pp-cpp-realtime, pp-cpp-mesh (never src/)
modules/calls_binding,          pp-cpp-comms, pp-cpp-realtime, pp-cpp-media (never src/): the joins
  voice_binding
product                         every row above except view; pp-node's hosting library
present                         product, view and everything product may use
app                             everything
```

- Only `present` and `app` include `view`, and only `app` includes `present`. `product`, `storage`, `scan`, `ai`
  and `modules/` include neither: the product runs headless.
- `modules/` never include `src/`. A module reaches the database only through its own store ports; `storage` fills
  them ([CR024](../../projects/capability-repos/DECISIONS.md#cr024--capabilities-own-ideas-the-app-owns-the-database)).
  An in-memory store and its SQLite one pass the same contract test (`storage/tests/*_contract_test`).
- Two modules in one row do not include each other. Share a type through the lower row, or wire them in `product` or
  `app`.
- `scripts/check/check_module_deps.py` holds the order and checks includes and CMake links. It replaces
  `check_base_includes.sh`, `check_domain_includes.sh`, `check_feature_includes.sh` and `check_capability_edges.py`.
  A target sees only the include roots of what it links, so the compiler holds the order too. The same check fails
  when a `src/` or `modules/` prefix equals an include prefix a pinned library exposes.

## The view library

`src/view/` is the app's pure UI: the RmlUi documents' code, widgets, the theme, the shell's layout, gestures, the view
models and the view ports. RmlUi is pp-cpp-ui's and belongs to the view side: the view holds the documents, their data
models and their event listeners.

**The fence** (`scripts/check/check_view_includes.py`, a lint step and a ctest):

- **Allowed includes.** A file under `src/view/` includes only:
  - `src/view/` itself;
  - pp-cpp-ui's headers (`"ui/…"`, `<RmlUi/…>`);
  - pp-cpp-common's headers (`"common/…"`);
  - the C++ standard library;
  - third-party libraries of pure computation (no I/O, no threads, no system access), each named in the check's
    list with one line of why. qrcodegen (the on-screen QR code: drawing, not product logic) is the only one; a new
    entry is a decision, not a lint fix. If another app needs the same widget, `QrSvg` belongs in pp-cpp-ui and the
    entry goes away.
- **Split.** Every screen is split: a file that needs the app is `present`'s. The check also holds a list of files
  under `src/view/` not split yet; it may only shrink, and it is empty.
- **Not allowed:** SDL, pp-cpp-core, pp-cpp-comms, pp-node, pp-cpp-mesh, pp-cpp-amp, pp-cpp-crypto, and every other
  `src/` module (including `platform` and `i18n`).
- **Links.** `pp_dude_view` links only pp-cpp-ui's and pp-cpp-common's targets, the pure libraries above, and
  `pp_dude_view_system` (its system ports, below).
- **Tests.** The view's tests build without the rest of the app (`pp_dude_view_test`).

**How the view meets the app:**

- **View models.** These are plain structs in `view/<screen>/`. `present` fills them and hands them over on the UI
  thread; the view never reads a library's state.
- **View ports.** A screen declares what the user can do there as an interface in `view/<screen>/` (`<Screen>Actions`).
  `present` implements it. The view calls nothing else.
- **What the view needs from the system** has a port the view declares (`view/ViewSystem.h`): text by key, haptics,
  assets, the system theme and window chrome; the clock is pp-cpp-common's civil time. The view defines none of
  them: it links `pp_dude_view_system`, which gives the app's definitions from `i18n` and `platform` and the view's
  own tests a fake. The window has its own port the same way (`view/ViewWindow.h`): the next frame and the frame
  pacing's interval, the safe area and the on-screen keyboard, the app in the foreground, and the desktop window's
  chrome and closing.
- **What only the page knows** stays in the view. An event's position, the pressed button, the pointer and the text
  of a field reach `present` as plain values (`view/chat/ChatActions.h`); what `present` asks of the page (a list's
  scroll, the focus, the composer's text) is a view type it holds (`view/chat/ChatPage`, `view/chat/DraftInput`).
- **Text keys** are the catalogs' keys, passed as plain strings through the text port. There is one key list, the
  catalogs', and the catalog check covers the keys the view uses; the view keeps no second list of keys. A catalog
  value may name another entry as markup does, `{{i18n:key}}`, so a word many strings repeat is written once: an in-app
  path starts at the Me tab as `{{i18n:nav.me}} → …`. The references expand once, at load, per language, one level
  (`i18n/LocalizationService`).

**What `present` does:**

- It subscribes to the product's state and turns it into view models.
- It turns the view's actions into the product's commands.
- It owns no product state; a decision about the product belongs to `product` or a library.
- It builds no markup. The look is the view's: `present` fills row view models (plain structs) and the view turns them
  into markup (the transcript: `present/chat/TranscriptRml` maps each message to a row, `view/chat/TranscriptMarkup`
  draws it). `scripts/check/check_present_markup.py` (a lint step) fails on markup in `src/present/`.
- Presenters that need no RmlUi (`ChatPresenter`, `CallPresenter`, the settings commands) stay testable without the
  view.

## The joins

`modules/calls_binding` and `modules/voice_binding` came from pp-cpp-comms v0.95.0 (pp-specs DG014): calls' ports bound
to the records, and messaging's voice ports bound to media's devices. They bind the libraries' ports for the product
(DG001), so the include check (`scripts/check/check_module_interface.py`) lets them include what the libraries name for
composition. pp-cpp-comms' owner reviews every change to them. Their tests (labels `capability:calls_binding`,
`capability:voice_binding`) run in every build here; `.github/workflows/joins.yml` runs them by hand against named
commits of pp-cpp-comms and pp-cpp-realtime, and nightly against both libraries' main.

## Modules leaving later

`modules/broadcast` and `modules/social` stay separate from the app so that each can leave in one move: a
`git subtree split` of its folder. `cmake -S modules -DPP_CAPABILITIES=broadcast` configures a module and what it builds
on, without the app (the variable is pp-cpp-core's standalone helper's); CI's `modules` job builds and tests them that
way. A PR skips a module's tests (`ctest -LE`) when
neither the module nor anything below it changed.

## Includes

Use the module's prefix, the same from every module:

```cpp
#include "config/Config.h"
#include "storage/SqliteThreadStore.h"
#include "view/chat/TranscriptModel.h"
#include "present/chat/ChatPresenter.h"
#include "broadcast/hub/BroadcastHub.h"
```

Libraries keep their own prefixes (`"core/…"`, `"messaging/…"`, `"mesh/…"`, `"ui/…"`, `"common/…"`). A module's prefix
is never one a pinned library uses.

### Prefer include over forward declaration

When a type is on an allowed edge, `#include` its header rather than forward-declaring it. A forward declaration is for
breaking a cycle or an edge the order forbids, not for keeping a header lean. Keep headers focused all the same: include
the small `*Types.h` or ports header when one exists.

### Type names by role

Prefer a role suffix that matches the type's job. Do not add a new `*Service` unless it is a long-lived kernel
capability with no better word (`LocalizationService` is an existing exception).

| Role | Suffix | Examples |
|------|--------|----------|
| Assembles a product part, owns its lifetime | `*Hub` | `BroadcastHub` |
| Durable state | `*Store` | `SqliteThreadStore` |
| Outbound I/O port | `*Client` | the LLM client |
| Multi-step product flow | `*Workflow` | `BroadcasterWorkflow` |
| Session state machine | `*Coordinator` / `*Manager` | |
| What a screen shows | `*Model` (in `view/`) | `TranscriptModel` |
| What a screen lets the user do | `*Actions` (declared in `view/`, implemented in `present/`) | `ChatActions` |
| Fills a screen from the product | `*Presenter` (in `present/`) | `ChatPresenter` |
| An edge the app wires | `*Ports` / `*Commands` | `SettingsCommands` |

Match the vocabulary of the module you are in; do not invent aliases. Docs name paths rather than restate signatures.

### Free-function module names

Prefer a topic filename (`AttachmentFetch`, `ShellLayout`, `BlobQuota`) over `*Util` / `*Helper` grab-bags. One file
is about one topic. Keep `*Codec` / `*Json` / `*Cache` when that is the job.

### Function and file size

- Keep functions shallow, one job each. As a rule of thumb, don't grow one past 80–100 lines; orchestrators call
  named helpers.
- Don't split one class across `.cpp` files for size. Use named helpers in the same file, or a new type with a clear
  role.

## Tests

- A module's unit tests live in its `tests/` and link only what the module may link.
- A test that spans modules lives in the top-level `tests/` (or `app/tests/`). The screens' tests are there
  (`pp_dude_screens_test`): each builds a screen's view, its presenter and the product together.
- Fork-level RmlUi tests are pp-cpp-ui's; mesh tests are pp-cpp-mesh's. This repository runs only its own tests.
- Test folders come in only through `pp_add_test_subdirectory` (pp-specs CS008).

## Moving there

The order is below. Each step is a commit made by a script, with no hand edits mixed in. A module's move, its include
prefix and its namespace change in the same commit, so each file is touched once. Each step's commit goes into
`.git-blame-ignore-revs`.

1. **`modules/`:**
   - `capabilities/broadcast` → `modules/broadcast`, `pp::broadcast`;
   - `capabilities/social/src/lib/posts` → `modules/social`, `pp::social`;
   - the `capabilities` CI job becomes `modules`.
2. **The base:**
   - `foundation/platform` and `foundation/product` → `platform`;
   - `foundation/data` → `config`;
   - `foundation/i18n` → `i18n`.

   `platform` stops including `i18n`: the notifiers and the profile icon take ready text.
3. **The engines:**
   - `lib/storage` → `storage`;
   - `lib/scan` → `scan`;
   - `lib/ai` and `feature/ai` → `ai`, with its lifecycle owners in `ai/hub/`.

   The AI working-set types move from `common/ui` into `ai`.
4. **The product:** `feature/product` → `product`.
5. **The UI:**
   - `lib/ui`, `common/ui` and today's `pp_gui_view` sources → `view`;
   - `feature/presenters` and `feature/settings` → `present`;
   - the view fence's check starts. Before the move, `lib/ui`'s calls for text, assets, haptics, the clock and window
     chrome go through view ports.

   `gui/` keeps the controllers not yet split.
6. **The GUI split, one screen at a time:** shell, scan, avatar, onboarding, the settings pages, contacts, then the
   pickers, pin and QR, then calls, then chat. For each screen:
   - its view models and actions go into `view/<screen>/`;
   - its markup and RmlUi code go into `view/`;
   - the rest goes into `present/<screen>/`.

   **Done** for every screen. `gui/` keeps only the mascot look pack (`pp_gui`) and its own test.
7. **The rest:**
   - `compat/` (`PbrCompat.h`, `MeshAlias.h`), the `pp_browser_*` CMake helper names and the test names retire;
   - `check_module_deps.py` replaces the tier checks;
   - the architecture docs that name the old folders say the new ones.

Steps 1–5 land together as one PR that merges soon. Each is a pure move, and the few fixes a move needs come as their
own commits before it: platform's text, the working-set types, and the view ports. Open GUI PRs rebase once onto the
new tree.

The GUI split (step 6) came after them in two PRs: most screens, then the chat screen's controller, the shell host
and the screens' tests. A move there is a scripted commit too; what a screen did on the page moved into the view first, in
its own commit. Smaller controllers are separate work: the chat controller (about 9k lines) and the shell (about 5k)
moved whole.

## Related

- [OWNERSHIP.md](OWNERSHIP.md): who may destroy whom; lifetimes are separate from the include order.
- [THREADING.md](THREADING.md): the threads and what runs on each.
- [UI_FUNCTIONAL_BOUNDARY.md](UI_FUNCTIONAL_BOUNDARY.md): how the UI and the product meet.
- [TESTING.md](TESTING.md): test tiers.
