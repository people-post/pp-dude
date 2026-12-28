#!/usr/bin/env python3
"""Each capability's text keys are declared (capability-repos CR015, CR030 step 2).

A capability names user-facing text by catalog key; the app's catalogs (assets/locales) hold the words, through core's
Localized() and the translator the app installs. A library that leaves this repo takes the list of keys it names
(modules/<name>/text_keys.txt): what any app built on it must word. pp-cpp-comms' modules (CR030) and
pp-cpp-realtime's (pp-specs DG014) are read at their pins ($PP_CPP_COMMS_DIR, $PP_CPP_REALTIME_DIR for a checkout):
each checks its lists against its code, this the half it cannot, against this app's catalog. This fails when a capability's code names a
catalog key its list does not declare (passed to Localized() or returned for the app to word), passes Localized() a
key-shaped literal its list does not declare, or declares a key the English catalog lacks. A declared `prefix.*` stands
for keys built at run time (`"call.summary." + kind`): at least one catalog key must start with the prefix.

Usage: scripts/check/check_text_keys.py [--write <capability>]
  --write  rewrites that capability's list from what its code names (then review the diff)
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

from pinned_checkout import pinned_checkout

ROOT = Path(__file__).resolve().parents[2]
OWN_MODULES = ROOT / "modules"  # this repository's modules (docs/architecture/SRC_LAYOUT.md)
SOURCE = {".h", ".hpp", ".cpp", ".cc", ".mm"}
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
KEY_SHAPE = re.compile(r"^[a-z0-9_]+(?:\.[a-z0-9_]+)+$")
LOCALIZED = re.compile(r"\bLocalized\(")
LIST = "text_keys.txt"


def catalog_keys() -> set[str]:
    def flat(node: dict, prefix: str = "") -> set[str]:
        keys: set[str] = set()
        for key, value in node.items():
            keys |= flat(value, f"{prefix}{key}.") if isinstance(value, dict) else {f"{prefix}{key}"}
        return keys

    data = json.loads((ROOT / "assets" / "locales" / "en.json").read_text(encoding="utf-8"))
    return flat(data.get("strings", data))


def call_args(text: str, open_paren: int) -> str:
    depth = 0
    i = open_paren
    while i < len(text):
        c = text[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return text[open_paren : i + 1]
        elif c == '"':
            i += 1
            while i < len(text) and text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        i += 1
    return text[open_paren:]


def named_keys(capability: Path, catalog: set[str]) -> tuple[set[str], set[str]]:
    """(catalog keys its code names, key-shaped literals it passes to Localized() that the catalog lacks)."""
    named: set[str] = set()
    unknown: set[str] = set()
    for path in sorted(capability.rglob("*")):
        if path.suffix not in SOURCE or "tests" in path.parts or "testing" in path.parts:
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        named |= {s for s in LITERAL.findall(text) if s in catalog}
        for match in LOCALIZED.finditer(text):
            for literal in LITERAL.findall(call_args(text, match.end() - 1)):
                if KEY_SHAPE.match(literal) and literal not in catalog:
                    unknown.add(f"{path.relative_to(ROOT) if path.is_relative_to(ROOT) else path}: {literal}")
    return named, unknown


def declared(capability: Path) -> list[str]:
    path = capability / LIST
    if not path.exists():
        return []
    lines = (line.split("#", 1)[0].strip() for line in path.read_text(encoding="utf-8").splitlines())
    return [line for line in lines if line]


def covered(key: str, entries: list[str]) -> bool:
    return any(key == e or (e.endswith(".*") and key.startswith(e[:-1])) for e in entries)


def write(name: str, catalog: set[str]) -> int:
    capability = OWN_MODULES / name
    named, _ = named_keys(capability, catalog)
    kept = [e for e in declared(capability) if e.endswith(".*")]
    keys = sorted(k for k in named if not covered(k, kept)) + sorted(kept)
    header = (
        f"# The text keys {name} names (capability-repos CR015, CR030): the words are the app's (assets/locales).\n"
        "# One key per line; `prefix.*` for keys built at run time. Checked by scripts/check/check_text_keys.py.\n"
    )
    (capability / LIST).write_text(header + "".join(f"{k}\n" for k in keys), encoding="utf-8")
    print(f"{capability.relative_to(ROOT) / LIST}: {len(keys)} keys")
    return 0


def main(argv: list[str]) -> int:
    catalog = catalog_keys()
    if len(argv) == 3 and argv[1] == "--write":
        return write(argv[2], catalog)
    failed = False
    total = 0
    folders = sorted(p for p in OWN_MODULES.iterdir() if (p / "CMakeLists.txt").is_file())
    for repo in ("pp-cpp-comms", "pp-cpp-realtime"):
        modules = pinned_checkout(repo) / "modules"
        theirs = sorted(p for p in modules.iterdir() if (p / "CMakeLists.txt").is_file()) if modules.is_dir() else []
        if not theirs:
            print(f"FAIL: {modules}: no modules ({repo}'s checkout)")
            return 1
        folders += theirs
    for capability in folders:
        entries = declared(capability)
        named, unknown = named_keys(capability, catalog)
        for key in sorted(k for k in named if not covered(k, entries)):
            print(f"FAIL: {capability.name} names {key}, which {capability.name}/{LIST} does not declare")
            failed = True
        for where in sorted(unknown):
            print(f"FAIL: {where} is not in assets/locales/en.json")
            failed = True
        for entry in entries:
            known = any(k.startswith(entry[:-1]) for k in catalog) if entry.endswith(".*") else entry in catalog
            if not known:
                print(f"FAIL: {capability.name}/{LIST} declares {entry}, which assets/locales/en.json lacks")
                failed = True
        total += len(entries)
    if not failed:
        print(f"text keys: ok ({total} declared)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
