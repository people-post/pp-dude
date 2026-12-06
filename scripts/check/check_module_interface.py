#!/usr/bin/env python3
"""The comms modules' interface to the app (capability-repos CR030): what pp-dude may include of modules/<name>.

The modules (content, delivery, pricing, conversation, account, messaging) are on their way to their own repository.
What the app reaches of them must be their interface, so the move is a pin and not a rewrite. A module's public
headers are its `types/` (vocabulary and ports), its `testing/` (from tests only) and what its `interface.txt` names:
under `[app]`, for any of the app's code; under `[composition]`, for the app's composition root only (COMPOSITION:
the session that builds and owns the hub, the app's start and its probes). Anything else the app includes is a leak. Today's leaks are in module_interface_allowlist.txt with their include sites; the list
only shrinks: a new leak, or one that grows, fails; one that shrinks fails too, with the line to lower, so the list
stays true as leaks are cut.

The app here is everything outside modules/ but the capabilities that go to the same repository later (media, live,
calls: the realtime plane, CR030 step 3), which may read the modules' insides as a module of that repository would.

Usage: scripts/check/check_module_interface.py [--write]   (--write: rewrite the allowlist from the tree; review it)
"""

from __future__ import annotations

import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODULES = ROOT / "modules"
ALLOWLIST = Path(__file__).with_name("module_interface_allowlist.txt")
# Folders whose code goes to the same repository as the modules (the realtime plane, CR030): not the app.
SAME_REPO = ("capabilities/media/", "capabilities/live/", "capabilities/calls/")
# The app's composition root: what builds and owns the modules' runtimes.
COMPOSITION = ("src/app/", "src/feature/product/")
SOURCE = (".h", ".hpp", ".cpp", ".cc", ".mm")
INCLUDE = re.compile(r'^\s*#\s*(?:include|import)\s+"([a-z_]+)/([^"]+)"', re.M)


def module_names() -> set[str]:
    return {p.name for p in MODULES.iterdir() if (p / "CMakeLists.txt").is_file()} if MODULES.is_dir() else set()


def interface() -> tuple[set[str], set[str]]:
    """(headers any app code may include, headers its composition root may) from each module's interface.txt."""
    app: set[str] = set()
    composition: set[str] = set()
    for name in sorted(module_names()):
        path = MODULES / name / "interface.txt"
        if not path.is_file():
            continue
        section = None
        for raw in path.read_text(encoding="utf-8").splitlines():
            line = raw.split("#", 1)[0].strip()
            if line in ("[app]", "[composition]"):
                section = line
            elif line:
                if not (MODULES / name / line).is_file():
                    sys.exit(f"modules/{name}/interface.txt: {line} is no header of {name}")
                (app if section == "[app]" else composition).add(f"{name}/{line}")
    return app, composition


def is_test(path: str) -> bool:
    parts = path.split("/")
    return "tests" in parts or "testing" in parts or path.endswith("_test.cpp")


def leaks() -> tuple[Counter, list[str]]:
    """(include sites per leaked header, testing/ headers included from code that is no test)."""
    names = module_names()
    public, composition = interface()
    files = subprocess.run(["git", "ls-files"], cwd=ROOT, check=True, capture_output=True, text=True).stdout.split()
    sites: Counter = Counter()
    wrong: list[str] = []
    for rel in files:
        if not rel.endswith(SOURCE) or rel.startswith("modules/") or rel.startswith(SAME_REPO):
            continue
        text = (ROOT / rel).read_text(encoding="utf-8", errors="ignore")
        for match in INCLUDE.finditer(text):
            module, rest = match.group(1), match.group(2)
            if module not in names:
                continue
            header = f"{module}/{rest}"
            if rest.startswith("types/") or header in public:
                continue
            if header in composition and rel.startswith(COMPOSITION):
                continue
            if rest.startswith("testing/"):
                if not is_test(rel):
                    wrong.append(f"{rel}: {header} (testing/ is for tests)")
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
            "# The app's includes of a comms module's insides, with their include sites (check_module_interface.py,\n"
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
