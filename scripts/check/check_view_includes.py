#!/usr/bin/env python3
"""The view's fence (docs/architecture/SRC_LAYOUT.md, "The view library").

A file under src/view/ includes only:
- src/view/ itself (`"view/…"`);
- pp-cpp-ui's headers (`"ui/…"`, `<ui/…>`, `<RmlUi/…>`);
- pp-cpp-common's headers (`"common/…"`, not the app's bridge compat/common/);
- the C++ standard library (`<name>`);
- the third-party libraries of pure computation named in PURE_LIBRARIES (no I/O, no threads, no system access); a new
  entry is a decision, not a lint fix;
- in its tests, googletest.
Files not split yet would be named in NOT_YET_SPLIT, a list that only shrinks; it is empty.

It also fails:
- when pp_dude_view links a target other than pp-cpp-ui's, pp-cpp-common's, a pure library or its system ports;
- when a key-shaped literal the view passes to ViewText() is not in the catalogs (assets/locales/en.json): the view
  keeps no list of keys of its own.

Usage: python3 scripts/check/check_view_includes.py [repo_root]
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
VIEW = ROOT / "src" / "view"

# Third-party libraries of pure computation the view may use: header → why.
PURE_LIBRARIES = {
    "qrcodegen.hpp": "the on-screen QR code: turning text into a QR picture is drawing, not product logic",
}
# Files under src/view/ not split yet, which may still include the app (relative to src/view/). Only shrinks.
NOT_YET_SPLIT: set[str] = set()

INCLUDE = re.compile(r'^\s*#\s*(?:include|import)\s+([<"])([^>"]+)[>"]', re.M)
VIEW_TEXT = re.compile(r'\bViewText\(\s*"([^"\\]*)"')
KEY_SHAPE = re.compile(r"^[a-z0-9_]+(?:\.[a-z0-9_]+)+$")
ALLOWED_LINKS = {"ui::core", "pp::common", "qrcodegen", "pp_dude_view_system", "PUBLIC", "PRIVATE", "INTERFACE"}


def allowed(kind: str, name: str, is_test: bool) -> bool:
    top = name.split("/", 1)[0]
    if top == "view" or top == "ui" or top == "RmlUi":
        return True
    if top == "common" and not name.startswith(("common/PbrCompat", "common/MeshAlias")):
        return True
    if name in PURE_LIBRARIES:
        return True
    if is_test and top in ("gtest", "gmock"):
        return True
    return kind == "<" and "/" not in name and not name.endswith((".h", ".hpp"))


def catalog_keys() -> set[str]:
    strings = json.loads((ROOT / "assets" / "locales" / "en.json").read_text(encoding="utf-8"))["strings"]
    keys: set[str] = set()

    def walk(node: dict, prefix: str) -> None:
        for key, value in node.items():
            if isinstance(value, dict):
                walk(value, f"{prefix}{key}.")
            else:
                keys.add(f"{prefix}{key}")

    walk(strings, "")
    return keys


def view_links() -> list[str]:
    text = (VIEW / "CMakeLists.txt").read_text(encoding="utf-8")
    names: list[str] = []
    for m in re.finditer(r"target_link_libraries\(pp_dude_view\s+([^)]*)\)", text):
        names += m.group(1).split()
    return names


def main() -> int:
    problems: list[str] = []
    files = sorted(p for p in VIEW.rglob("*") if p.suffix in {".h", ".hpp", ".cpp", ".inc"})
    for path in files:
        rel = path.relative_to(VIEW).as_posix()
        if rel in NOT_YET_SPLIT:
            continue
        is_test = rel.startswith(("tests/", "testing/"))
        for kind, name in INCLUDE.findall(path.read_text(encoding="utf-8", errors="surrogateescape")):
            if not allowed(kind, name, is_test):
                problems.append(f"src/view/{rel}: includes {kind}{name}")
    for name in view_links():
        if name not in ALLOWED_LINKS:
            problems.append(f"src/view/CMakeLists.txt: pp_dude_view links {name}")
    keys = catalog_keys()
    for path in files:
        if path.relative_to(VIEW).as_posix().startswith(("tests/", "testing/")):
            continue
        for key in VIEW_TEXT.findall(path.read_text(encoding="utf-8", errors="surrogateescape")):
            if KEY_SHAPE.match(key) and key not in keys:
                problems.append(f"src/view/{path.relative_to(VIEW).as_posix()}: ViewText(\"{key}\") is not in the catalogs")
    stale = sorted(n for n in NOT_YET_SPLIT if not (VIEW / n).exists())
    problems += [f"NOT_YET_SPLIT names {n}, which is not under src/view/: drop it" for n in stale]
    if problems:
        print("view_includes: the view reaches past its fence (docs/architecture/SRC_LAYOUT.md, \"The view library\"):")
        for line in problems:
            print(f"  {line}")
        print("Fix: give the view what it needs through a port (view/ViewSystem.h, a screen's *Actions) or a view model "
              "present fills, or keep the file in src/gui/ until its screen is split.")
        return 1
    print(f"view_includes: ok ({len(files)} files, {len(NOT_YET_SPLIT)} not yet split)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
