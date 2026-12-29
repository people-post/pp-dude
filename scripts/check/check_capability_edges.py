#!/usr/bin/env python3
"""Capability edges gate (projects/capability-repos P0; docs/architecture/SRC_LAYOUT.md § Capabilities).

Groups src/ by capability, counts `#include "…"` sites from one capability into another, and fails on any
edge the capability order does not allow unless it is in the allowlist with exactly that count. The
allowlist holds the edges still to be cut: a new one, or one that grows, fails; one that shrinks fails too,
with the line to lower, so the list stays true as edges are cut.

Links count too (CR016): every pp-browser target a src/ CMakeLists.txt names (PUBLIC_LIBS, LINK_LIBS,
target_link_libraries) is a link from that folder's capability to the target's, held to the same order;
the allowlist names those as "link from -> to count".

The standalone build's table for this tree's capability folders (cmake/PpBrowserCapabilities.cmake, CR023 step 4: what
each builds on) must match the order here. pp-cpp-core's capabilities (base, product, people, payment, net; CR027) and
pp-node's (node, its folder hosting since pp-cpp-core v3.0.0, CR031; relay, mailbox, ledger) are not in this tree: their
own gates hold them, and includes of their paths from here are classified by GROUPS as before.

Usage: scripts/check/check_capability_edges.py [--list | --lib-edges]
  --list       prints every cross-capability edge (includes, then links)
  --lib-edges  prints the src/lib module pairs one may include from the other ("from->to"): different
               capabilities, in the order (CR013) — what check_base_includes.sh lets lib peers include
"""

from __future__ import annotations

import os
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "src"
# Capabilities moved out of src/ (CR022): capabilities/<name>/src mirrors the tree, so paths under it read as
# they did under src/.
CAPABILITIES = ROOT / "capabilities"
# Apps with a folder of their own (pp-node, CR028): apps/<name>/src mirrors the tree too, outside every capability.
APPS = ROOT / "apps"
# This repository's modules (modules/<name>/, cpp-source-layout CS006; docs/architecture/SRC_LAYOUT.md): one include
# root, modules/, so a module's paths read "<name>/…" and each module's group is its own name.
MODULES = ROOT / "modules"
# pp-cpp-comms' modules (CR030) are not in this tree: its own gate holds them, and includes of their paths ("<name>/…")
# from here are classified by GROUPS as before.


def source_roots() -> list[tuple[Path, str | None]]:
    """(root, the capability its folder is) for src/, every apps/<name>/src (an app of its own, CR028) and every
    capabilities/<name>/src."""
    roots: list[tuple[Path, str | None]] = [(SRC, None)]
    if APPS.is_dir():
        for folder in sorted(APPS.iterdir()):
            if (folder / "src").is_dir():
                roots.append((folder / "src", None))
    if CAPABILITIES.is_dir():
        for folder in sorted(CAPABILITIES.iterdir()):
            if (folder / "src").is_dir():
                roots.append((folder / "src", folder.name))
    if MODULES.is_dir():
        roots.append((MODULES, None))
    return roots
ALLOWLIST = Path(__file__).with_name("capability_edges_allowlist.txt")

# Capability → its paths under src/ (the longest matching prefix wins). DESIGN § Capabilities in the tree.
GROUPS: dict[str, list[str]] = {
    # Mechanisms every capability uses (runtime core and crypto leave for pp-cpp-common / pp-cpp-crypto, P2).
    "base": ["common", "foundation", "core/base", "core/types", "core/error", "core/runtime", "core/diagnostics", "core/sockets", "core/tls", "core/crypto"],
    # The product's own base (rule 1, CR015): config and its file format, data paths, platform hooks, user-facing
    # text. The apps read it and pass capabilities values and ports.
    "product": ["config", "platform", "i18n", "core/product"],
    # Identity (CR008): keys, cards, contacts, devices, the locker format; the people directory's words and codecs
    # (pp-cpp-core's core/directory, pp-specs DG008).
    "people": ["lib/people", "domain/peers", "common/directory", "core/people", "core/directory"],
    # The Brief backend client (CR008): registration, directory, blobs, push. Deployment-specific.
    "net": ["lib/net", "domain/registration", "core/net"],
    # Payment promises every paid service uses (pp-cpp-core's core/payment, over people).
    "payment": ["core/payment"],
    # The records plane's content (CR029): the file reference messages and posts carry, the content store, the
    # attachment cipher and the relay-file transfer. Below delivery, messaging and posts alike.
    "content": ["content"],
    # Public posts (CR009, amended by CR029). Never above messaging.
    "social": ["social"],
    # Secure delivery (CR020): sessions, envelopes and their codecs, the control lane, the outbox, the relay's
    # message client, and the records they carry (messages, channels, a direct chat's target) with the narrow ports
    # it keeps them through; its feature level (CR029 move 2b): the records plane's runtime messaging's hub composed
    # (our relays).
    "delivery": ["delivery"],
    # A protocol on a node's port and one request and one answer on it (pp-cpp-comms v0.53.0): what comms' records
    # transports ride, and broadcast's own protocol. Delivery's names, Amp and the mesh; nothing of the records above.
    "peer_rpc": ["peer_rpc"],
    # Initiation pricing: what contacting someone costs, for messages and calls alike, and the control families
    # payment promises ride (the promise itself is payment's).
    "pricing": ["pricing"],
    # The conversation messaging and calls share (CR029 move 3): the thread model and its store ports (step 3a), its
    # store in memory, and the groups' membership with its workflows (step 3b). Above delivery and pricing, below
    # messaging and calls.
    "conversation": ["conversation"],
    # The identity and account workflows over people's data that need net and delivery (CR029 move 2c): the account
    # locker, contact refresh, card exchange, profile icons, people search, the account-card locator. Below messaging.
    "account": ["account"],
    # Devices, hardware codecs and the media engine every realtime feature runs on (CR023 step 2, L016).
    "media": ["media"],
    # The live plane's media session calls and broadcast share (CR029 move 4): one vocabulary and seat, each
    # product's workflow on top (media-client-layers L001, L002): its types (the leg's health and wire names, the relay
    # stream, the media sessions' owner), the pure session logic, the media legs on the mesh (live/transport) and the
    # live-session engine the products compose (live/hub, LS001). Above media, below calls and broadcast; never the
    # conversation.
    "live": ["live"],
    # Chat on top of delivery (CR008, CR020): the stores, inbox, groups, attachments, history, the hub; voice messages.
    "messaging": ["messaging"],
    "calls": ["calls"],
    # The joins (pp-specs DG014): calls' ports bound to the records, messaging's voice ports bound to media's devices.
    # This tree's modules, each knowing the two sides it joins.
    "calls_binding": ["calls_binding"],
    "voice_binding": ["voice_binding"],
    "broadcast": ["broadcast"],
    # What a node hosts for the mesh: pp-node's (node/hosting, pp_node_hosting) since pp-cpp-core v3.0.0 (CR031).
    "node": ["domain/node", "node/hosting"],
    # The message relay, an add-on only pp-node-plus links (node-relay NR001).
    "relay": ["domain/relay", "node/relay"],
    # The mailbox, a service the relay role serves (pp-node node-services SV007).
    "mailbox": ["domain/mailbox", "node/mailbox"],
    # pp-node's ledger role, a node service only pp-node links (CR027).
    "ledger": ["domain/ledger", "node/ledger"],
    # pp-node, the headless app (CR017): an app, so it reads the product's base; it picks people, net and node, and
    # pp-node-plus the add-ons (relay) too.
    "node_app": ["app/node"],
    # The app: shell, GUI, composition — and AI, the shell's planner rather than a capability (CR007).
    "app": ["app", "gui", "product", "present", "view", "ai", "storage", "scan"],
}

# What each capability may include besides itself. DESIGN § Target.
ALLOWED: dict[str, set[str]] = {
    "base": set(),
    "people": {"base"},
    "payment": {"base", "people"},
    "net": {"base", "people"},
    "content": {"base", "people", "net"},
    "social": {"base", "people"},
    "delivery": {"base", "people", "net", "content"},
    "peer_rpc": {"base", "people", "net", "content", "delivery"},
    "pricing": {"base", "people", "payment", "net", "content", "delivery"},
    "conversation": {"base", "people", "payment", "net", "content", "delivery", "pricing"},
    "account": {"base", "people", "net", "content", "delivery"},
    "media": {"base"},
    "live": {"base", "people", "net", "media"},
    "messaging": {"base", "people", "payment", "net", "content", "delivery", "pricing", "conversation", "account", "media"},
    # Realtime rides delivery, not chat (CR020): call history reaches the conversation's thread ports (CR029 move 3).
    "calls": {"base", "people", "payment", "net", "content", "delivery", "pricing", "conversation", "media", "live"},
    # The joins reach both sides they join, and what those sides build on (DG014).
    "calls_binding": {"base", "people", "payment", "net", "content", "delivery", "pricing", "conversation", "media",
                      "live", "calls"},
    "voice_binding": {"base", "people", "payment", "net", "content", "delivery", "pricing", "conversation", "account",
                      "media", "messaging"},
    # Broadcast shares the live session with calls, not calls itself (CR029 move 4). Payment: core's net builds on its
    # codec (pp-cpp-core v7.6.0), so a build of broadcast alone needs it. Its protocol rides the peer RPC, below
    # messaging (pp-cpp-comms v0.53.0).
    "broadcast": {"base", "people", "payment", "net", "content", "delivery", "peer_rpc", "media", "live"},
    "node": {"base", "people", "net"},
    "relay": {"base", "people", "net"},
    "mailbox": {"base", "people", "net", "relay"},
    "ledger": {"base"},
    "product": {"base"},
    # pp-node-plus is built from the same sources; the default pp-node links no add-on (apps/node/).
    "node_app": {"base", "product", "people", "net", "node", "relay", "mailbox", "ledger"},
    "app": set(GROUPS),
}

# Paths no capability owns: tools beside the node (probes, linked on their own).
IGNORED = ["app/node/tools"]

# Directories under these roots must each belong to a capability, so a new one cannot bypass the gate.
MAPPED_ROOTS = ["lib", "domain"]

SOURCE_SUFFIXES = (".h", ".hpp", ".c", ".cc", ".cpp", ".cxx", ".mm")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')


def capability_of(rel: str) -> str | None:
    if any(rel == p or rel.startswith(p + "/") for p in IGNORED):
        return None
    best: tuple[str, int] | None = None
    for group, prefixes in GROUPS.items():
        for prefix in prefixes:
            if (rel == prefix or rel.startswith(prefix + "/")) and (best is None or len(prefix) > best[1]):
                best = (group, len(prefix))
    return best[0] if best else None


def unmapped_dirs() -> list[str]:
    missing = []
    for base, _folder in source_roots():
        for root in MAPPED_ROOTS:
            if not (base / root).is_dir():
                continue
            for child in sorted((base / root).iterdir()):
                rel = f"{root}/{child.name}"
                if child.is_dir() and capability_of(rel) is None and rel not in IGNORED:
                    missing.append(rel)
    return missing


def misplaced_files() -> list[str]:
    """Files in capabilities/<name>/src whose path belongs to another capability (or to none)."""
    wrong = []
    for base, folder in source_roots():
        if folder is None:
            continue
        for path in sorted(base.rglob("*")):
            if path.is_file():
                rel = path.relative_to(base).as_posix()
                owner = capability_of(rel)
                if owner != folder:
                    wrong.append(f"{path.relative_to(ROOT).as_posix()} belongs to {owner or 'no capability'}")
    if MODULES.is_dir():
        for path in sorted(p for p in MODULES.rglob("*") if p.is_file()):
            rel = path.relative_to(MODULES).as_posix()
            if "/" not in rel:
                continue  # modules/CMakeLists.txt: the standalone root
            owner = capability_of(rel)
            if owner != rel.split("/", 1)[0]:
                wrong.append(f"{path.relative_to(ROOT).as_posix()} belongs to {owner or 'no capability'}")
    return wrong


def count_edges() -> tuple[Counter, dict[tuple[str, str], list[str]]]:
    edges: Counter = Counter()
    sites: dict[tuple[str, str], list[str]] = {}
    for base, _folder in source_roots():
        count_edges_under(base, edges, sites)
    return edges, sites


def count_edges_under(base: Path, edges: Counter, sites: dict[tuple[str, str], list[str]]) -> None:
    for dirpath, _dirs, files in os.walk(base):
        for name in files:
            if not name.endswith(SOURCE_SUFFIXES):
                continue
            path = Path(dirpath) / name
            rel = path.relative_to(base).as_posix()
            source = capability_of(rel)
            if source is None:
                continue
            for number, line in enumerate(path.read_text(errors="ignore").splitlines(), 1):
                match = INCLUDE.match(line)
                if not match:
                    continue
                target = capability_of(match.group(1))
                if target is None or target == source:
                    continue
                edges[(source, target)] += 1
                where = path.relative_to(ROOT).as_posix()
                sites.setdefault((source, target), []).append(f"{where}:{number}: {match.group(1)}")


TARGET_DEF = re.compile(
    r"\b(?:pp_browser_add_\w+_library|add_library|add_executable)\(\s*([A-Za-z0-9_\-]+)")
TARGET_NAME = re.compile(r"\b(pp[_-][A-Za-z0-9_\-]+)")
QUOTED = re.compile(r'"[^"]*"')
# Convenience bundles (src/CMakeLists.txt, src/lib/CMakeLists.txt): everything below the app, so the app's.
BUNDLES = {"pp_foundation", "pp_lib", "pp_base"}


def cmake_text(path: Path) -> str:
    lines = (line.split("#", 1)[0] for line in path.read_text(errors="ignore").splitlines())
    return "\n".join(QUOTED.sub('""', line) for line in lines)


def cmake_files() -> list[tuple[str, str, str]]:
    """(where, capability, text without comments) for every CMakeLists.txt a capability owns."""
    files = []
    for base, folder in source_roots():
        for path in sorted(base.rglob("CMakeLists.txt")):
            rel = path.relative_to(base).as_posix()
            if capability_of(rel) is None:
                continue
            files.append((path.relative_to(ROOT).as_posix(), capability_of(rel), cmake_text(path)))
        if folder is not None and (base.parent / "CMakeLists.txt").is_file():
            # The folder's own CMakeLists.txt (its common layer, the include root) is the capability's.
            top = base.parent / "CMakeLists.txt"
            files.append((top.relative_to(ROOT).as_posix(), folder, cmake_text(top)))
    return files


def count_links() -> tuple[Counter, dict[tuple[str, str], list[str]]]:
    """Links between capabilities: a target named in one capability's CMake that another capability defines."""
    files = cmake_files()
    owner: dict[str, str] = {name: "app" for name in BUNDLES}
    for _where, capability, text in files:
        for name in TARGET_DEF.findall(text):
            owner[name] = capability
    edges: Counter = Counter()
    sites: dict[tuple[str, str], list[str]] = {}
    for where, source, text in files:
        defined = set(TARGET_DEF.findall(text))
        for name in sorted(set(TARGET_NAME.findall(text)) - defined):
            target = owner.get(name)
            if target is None or target == source:
                continue
            edges[(source, target)] += 1
            sites.setdefault((source, target), []).append(f"{where}: {name}")
    return edges, sites


def read_allowlist() -> tuple[Counter, Counter]:
    """(include sites, link sites) still allowed per edge."""
    includes: Counter = Counter()
    links: Counter = Counter()
    for raw in ALLOWLIST.read_text().splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        match = re.fullmatch(r"(link\s+)?(\w+)\s*->\s*(\w+)\s+(\d+)", line)
        if not match:
            sys.exit(f"{ALLOWLIST.name}: cannot read '{raw}' (want: [link] from -> to count)")
        (links if match.group(1) else includes)[(match.group(2), match.group(3))] = int(match.group(4))
    return includes, links


def check_against(kind: str, edges: Counter, sites: dict, allowlist: Counter) -> bool:
    """Fails on an edge against the order beyond its allowance, and on an allowance that is stale."""
    prefix = "link " if kind == "link" else ""
    failed = False
    for (source, target), n in sorted(edges.items()):
        if target in ALLOWED[source]:
            continue
        allowed = allowlist.get((source, target), 0)
        if n > allowed:
            failed = True
            print(f"FAIL: {prefix}{source} -> {target}: {n} {kind} sites, {allowed} allowed. "
                  "Capabilities use only those below them (projects/capability-repos DESIGN § Target):")
            for site in sites[(source, target)]:
                print(f"  {site}")
    for (source, target), allowed in sorted(allowlist.items()):
        n = edges.get((source, target), 0)
        if target in ALLOWED.get(source, set()):
            failed = True
            print(f"FAIL: {prefix}{source} -> {target} is allowed by the order; drop it from {ALLOWLIST.name}")
        elif n < allowed:
            failed = True
            print(f"FAIL: {prefix}{source} -> {target} is down to {n} (allowlist says {allowed}); "
                  f"set it to {n} in {ALLOWLIST.name}" + (" — or drop the line" if n == 0 else ""))
    return failed


# pp-cpp-core's lib peers (CR027): not in this tree, but this tree's lib peers include them.
CORE_LIB_MODULES = {"people", "net"}


def allowed_lib_edges() -> list[str]:
    """lib/<a> may include lib/<b> when they are different capabilities and the order allows it (CR013)."""
    modules = sorted(CORE_LIB_MODULES | {child.name for base, _folder in source_roots() if (base / "lib").is_dir()
                                         for child in (base / "lib").iterdir() if child.is_dir()})
    pairs = []
    for source in modules:
        for target in modules:
            a, b = capability_of(f"lib/{source}"), capability_of(f"lib/{target}")
            if source != target and a and b and a != b and b in ALLOWED[a]:
                pairs.append(f"{source}->{target}")
    return pairs


STANDALONE = ROOT / "cmake" / "PpBrowserCapabilities.cmake"  # this tree's capabilities, for capabilities/ and apps/node
STANDALONE_BELOW = re.compile(r"^set\(PP_CAPABILITY_BELOW_(\w+)([^)]*)\)", re.M)


def standalone_mismatches() -> list[str]:
    """capabilities/CMakeLists.txt (the standalone build, CR023 step 4) builds each capability with what is below it:
    its table must be ALLOWED, for every capability folder."""
    if not STANDALONE.is_file():
        return []
    table = {m.group(1): set(m.group(2).replace('""', "").split())
             for m in STANDALONE_BELOW.finditer(STANDALONE.read_text())}
    out = []
    folders = sorted(folder.name for folder in CAPABILITIES.iterdir() if (folder / "src").is_dir()) \
        if CAPABILITIES.is_dir() else []
    if MODULES.is_dir():  # a module (modules/<name>) is a folder of the standalone build too
        folders = sorted(set(folders) | {f.name for f in MODULES.iterdir() if (f / "CMakeLists.txt").is_file()})
    for name in folders:
        if name not in table:
            out.append(f"{name}: no PP_CAPABILITY_BELOW_{name}")
        elif table[name] != ALLOWED[name]:
            out.append(f"{name}: builds on {' '.join(sorted(table[name])) or '(nothing)'}, "
                       f"the order says {' '.join(sorted(ALLOWED[name])) or '(nothing)'}")
    out += [f"{name}: not a capability folder" for name in sorted(set(table) - set(folders))]
    return out


def main() -> int:
    if "--lib-edges" in sys.argv:
        print("\n".join(allowed_lib_edges()))
        return 0
    missing = unmapped_dirs()
    if missing:
        for rel in missing:
            print(f"FAIL: {rel} belongs to no capability; add it to GROUPS in {Path(__file__).name}")
        return 1
    misplaced = misplaced_files()
    if misplaced:
        for line in misplaced:
            print(f"FAIL: {line}: a capability folder holds only its own paths (CR022)")
        return 1

    drift = standalone_mismatches()
    if drift:
        for line in drift:
            print(f"FAIL: {STANDALONE.relative_to(ROOT)}: {line} (keep its table to ALLOWED)")
        return 1

    edges, sites = count_edges()
    links, link_sites = count_links()
    if "--list" in sys.argv:
        for kind, found in (("", edges), ("link ", links)):
            for (source, target), n in sorted(found.items(), key=lambda item: -item[1]):
                mark = "" if target in ALLOWED[source] else "   (against the order)"
                print(f"{kind}{source} -> {target} {n}{mark}")
        return 0

    allowed_includes, allowed_links = read_allowlist()
    failed = check_against("include", edges, sites, allowed_includes)
    failed = check_against("link", links, link_sites, allowed_links) or failed
    if failed:
        return 1
    print(f"capability edges: ok ({sum(allowed_includes.values())} include sites, "
          f"{sum(allowed_links.values())} link sites left to cut)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
