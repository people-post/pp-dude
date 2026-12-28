#!/usr/bin/env python3
"""The modules' interface to the app (capability-repos CR030): what pp-dude may include of each module.

The records' modules (content, delivery, peer_rpc, pricing, conversation, account, messaging, net_binding) are
pp-cpp-comms' (CR030), live and calls pp-cpp-realtime's (pp-specs DG014), and media is pp-cpp-media's (src/media,
DG013), each read here at its pin. The joins between them, calls_binding and voice_binding, are this tree's
(modules/, DG014). What the app reaches of a module must be its interface, so a pin bump is not a rewrite. A module's
public headers are its `types/` (vocabulary and ports), its `testing/` (from tests only) and what its `interface.txt`
names: under `[app]`, for any of the app's code; under `[composition]`, for the app's composition root only
(COMPOSITION: the session that builds and owns the hub, the app's start and its probes) and for a join, of the modules
it joins (JOINS: it binds their ports to each other); under `[testing]`, for tests only, as `testing/`. Anything else
the app includes is a leak. Today's leaks are in module_interface_allowlist.txt with their include sites; the list only
shrinks: a new leak, or one that grows, fails; one that shrinks fails too, with the line to lower, so the list stays
true as leaks are cut. A join is held to what its docs/README.md says it holds (JOIN_LIMITS): calls_binding uses calls'
vocabulary and ports, never calls/hub/; voice_binding includes of messaging its voice/ alone, with types/ and testing/.

The app here is this whole tree; a join's own files may include all of it.

Usage: scripts/check/check_module_interface.py [--write]   (--write: rewrite the allowlist from the tree; review it)
"""

from __future__ import annotations

import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

from pinned_checkout import pinned_checkout

ROOT = Path(__file__).resolve().parents[2]
# The modules at their repositories' pins (cmake/PpPins.cmake; $PP_CPP_COMMS_DIR, $PP_CPP_REALTIME_DIR,
# $PP_CPP_MEDIA_DIR for a checkout): pp-cpp-comms' and pp-cpp-realtime's modules/<name>, and media, which is
# pp-cpp-media's src/media; and this tree's joins.
COMMS = "pp-cpp-comms"
REALTIME = "pp-cpp-realtime"
MEDIA = "pp-cpp-media"
REALTIME_MODULES = ("live", "calls")
# This tree's joins (modules/<name>/, pp-specs DG014) and the modules each joins: of those it may include
# `[composition]`.
JOINS = {"calls_binding": ("calls", "delivery", "pricing", "conversation"), "voice_binding": ("messaging", "media")}
# (join, module) → (what the join may include of it, or None for anything its interface allows; what it never may).
JOIN_LIMITS = {
    ("calls_binding", "calls"): (None, ("hub/",)),
    ("voice_binding", "messaging"): (("voice/", "types/", "testing/"), ()),
}
ALLOWLIST = Path(__file__).with_name("module_interface_allowlist.txt")
# The app's composition root: what builds and owns the modules' runtimes.
COMPOSITION = ("src/app/", "src/product/")
SOURCE = (".h", ".hpp", ".cpp", ".cc", ".mm")
INCLUDE = re.compile(r'^\s*#\s*(?:include|import)\s+"([a-z_]+)/([^"]+)"', re.M)


def module_folders() -> dict[str, Path]:
    """Each module's name and folder: pp-cpp-comms' and pp-cpp-realtime's modules, pp-cpp-media's media, the joins."""
    comms = pinned_checkout(COMMS) / "modules"
    folders = {p.name: p for p in comms.iterdir() if (p / "CMakeLists.txt").is_file()} if comms.is_dir() else {}
    if not folders:
        sys.exit(f"{comms}: no modules ({COMMS}' checkout)")
    for name in ("media", *REALTIME_MODULES, *JOINS):
        if name in folders:
            sys.exit(f"{comms}: still has {name}, which is no longer {COMMS}'s: pin a {COMMS} without it")
    realtime = pinned_checkout(REALTIME) / "modules"
    for name in REALTIME_MODULES:
        if not (realtime / name / "interface.txt").is_file():
            sys.exit(f"{realtime / name}: no interface.txt ({REALTIME}'s checkout)")
        folders[name] = realtime / name
    for name in JOINS:
        folders[name] = ROOT / "modules" / name
    media = pinned_checkout(MEDIA) / "src" / "media"
    if not (media / "interface.txt").is_file():
        sys.exit(f"{media}: no interface.txt ({MEDIA}'s checkout)")
    folders["media"] = media
    return folders


SECTIONS = ("[app]", "[composition]", "[testing]")


def interface(folders: dict[str, Path]) -> dict[str, set[str]]:
    """Each section's headers (SECTIONS: any app code, its composition root, its tests), from each interface.txt."""
    headers: dict[str, set[str]] = {section: set() for section in SECTIONS}
    for name, folder in sorted(folders.items()):
        path = folder / "interface.txt"
        if not path.is_file():
            continue
        section = None
        for raw in path.read_text(encoding="utf-8").splitlines():
            line = raw.split("#", 1)[0].strip()
            if line.startswith("["):
                if line not in SECTIONS:
                    sys.exit(f"{path}: {line} is no section this check knows ({', '.join(SECTIONS)})")
                section = line
            elif line:
                if section is None:
                    sys.exit(f"{path}: {line} is in no section")
                if not (folder / line).is_file():
                    sys.exit(f"{path}: {line} is no header of {name}")
                headers[section].add(f"{name}/{line}")
    return headers


def is_test(path: str) -> bool:
    parts = path.split("/")
    return "tests" in parts or "testing" in parts or path.endswith("_test.cpp")


def leaks() -> tuple[Counter, list[str]]:
    """(include sites per leaked header, test-only headers (testing/, [testing]) included from code that is no test)."""
    folders = module_folders()
    names = set(folders)
    headers = interface(folders)
    public, composition, testing = headers["[app]"], headers["[composition]"], headers["[testing]"]
    files = subprocess.run(["git", "ls-files"], cwd=ROOT, check=True, capture_output=True, text=True).stdout.split()
    sites: Counter = Counter()
    wrong: list[str] = []
    for rel in files:
        if not rel.endswith(SOURCE):
            continue
        text = (ROOT / rel).read_text(encoding="utf-8", errors="ignore")
        for match in INCLUDE.finditer(text):
            module, rest = match.group(1), match.group(2)
            if module not in names or rel.startswith(f"modules/{module}/"):
                continue
            header = f"{module}/{rest}"
            join = next((j for j in JOINS if rel.startswith(f"modules/{j}/")), None)
            if join:
                only, never = JOIN_LIMITS.get((join, module), (None, ()))
                if (only is not None and not rest.startswith(only)) or rest.startswith(never):
                    wrong.append(f"{rel}: {header} ({join} does not reach that of {module}: modules/{join}/docs)")
                    continue
            if rest.startswith("types/") or header in public:
                continue
            if header in composition and (rel.startswith(COMPOSITION) or (join and module in JOINS[join])):
                continue
            if rest.startswith("testing/") or header in testing:
                if not is_test(rel):
                    why = "testing/" if rest.startswith("testing/") else "its interface's [testing]"
                    wrong.append(f"{rel}: {header} ({why} is for tests)")
                continue
            sites[header] += 1
    return sites, wrong


def read_allowlist() -> Counter:
    allowed: Counter = Counter()
    if ALLOWLIST.exists():
        for raw in ALLOWLIST.read_text(encoding="utf-8").splitlines():
            line = raw.split("#", 1)[0].strip()
            if line:
                header, count = line.rsplit(None, 1)
                allowed[header] = int(count)
    return allowed


def main(argv: list[str]) -> int:
    sites, wrong = leaks()
    if "--write" in argv:
        header = (
            "# The app's includes of a module's insides, with their include sites (check_module_interface.py,\n"
            "# capability-repos CR030): leaks still to cut. This list only shrinks.\n"
        )
        ALLOWLIST.write_text(header + "".join(f"{h} {n}\n" for h, n in sorted(sites.items())), encoding="utf-8")
        print(f"{ALLOWLIST.name}: {len(sites)} headers, {sum(sites.values())} include sites")
        return 0
    allowed = read_allowlist()
    failed = False
    for line in wrong:
        print(f"FAIL: {line}")
        failed = True
    for header, n in sorted(sites.items()):
        if n > allowed.get(header, 0):
            failed = True
            print(f"FAIL: the app includes {header} at {n} sites, {allowed.get(header, 0)} allowed: use the module's "
                  "interface (types/, the facade) or raise it (CR030)")
    for header, n in sorted(allowed.items()):
        if sites.get(header, 0) < n:
            failed = True
            print(f"FAIL: {header} is down to {sites.get(header, 0)} (allowlist says {n}); lower it in {ALLOWLIST.name}")
    if not failed:
        print(f"module interface: ok ({sum(sites.values())} include sites of {len(sites)} headers left to cut)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
