#!/usr/bin/env python3
"""present builds no markup (docs/architecture/SRC_LAYOUT.md, "What `present` does").

The look is the view's: present fills row view models and the view turns them into markup. A file under src/present/
(its tests aside) that writes markup — a string literal opening an element, `"<div …`, `"<span …` — fails, unless it
is one of the builders still in present, named in STILL_IN_PRESENT. That list only shrinks: a file on it that no longer
writes markup fails too, until its line is removed.

Usage: python3 scripts/check/check_present_markup.py [repo_root]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
PRESENT = ROOT / "src" / "present"

# Markup builders still in present (relative to src/present/), each moving to view with its rows. Only shrinks.
STILL_IN_PRESENT = {
    "chat/ApprovalCard.h",
    "chat/ChatAnswer.h",
    "chat/ChatWidgetHost.cpp",
    "chat/PhotoPreview.h",
    "chat/TranscriptRml.cpp",
    "chat/VoiceBubble.cpp",
    "chat/VoiceBubble.h",
    "chat/WorkingSetController.cpp",
}

# Inside a string literal: an element opening, `<div class=…`, `<span>`, `<br/>`.
ELEMENT = re.compile(r"<[a-z][a-z0-9-]*[\s/>]")


def literals(text: str):
    """The contents of the string literals in C++ `text` (comments and character literals skipped)."""
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            i = text.find("\n", i)
            i = n if i < 0 else i
        elif text.startswith("/*", i):
            i = text.find("*/", i + 2)
            i = n if i < 0 else i + 2
        elif c == "'" and i > 0 and text[i - 1].isalnum():
            i += 1  # a digit separator (1'000)
        elif c == "'":
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
        elif c == '"':
            if i > 0 and text[i - 1] == "R":
                open_paren = text.find("(", i)
                delim = ")" + text[i + 1:open_paren] + '"'
                end = text.find(delim, open_paren)
                end = n if end < 0 else end
                yield text[open_paren + 1:end]
                i = end + len(delim)
                continue
            j = i + 1
            while j < n and text[j] != '"' and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            yield text[i + 1:j]
            i = j + 1
        else:
            i += 1


def writes_markup(path: Path) -> bool:
    return any(ELEMENT.search(lit) for lit in literals(path.read_text(encoding="utf-8")))


def main() -> int:
    failures: list[str] = []
    found: set[str] = set()
    for path in sorted(PRESENT.rglob("*")):
        if path.suffix not in (".h", ".cpp") or "tests" in path.relative_to(PRESENT).parts:
            continue
        rel = path.relative_to(PRESENT).as_posix()
        if writes_markup(path):
            found.add(rel)
            if rel not in STILL_IN_PRESENT:
                failures.append(f"src/present/{rel}: writes markup; the view turns rows into markup")
    for rel in sorted(STILL_IN_PRESENT - found):
        failures.append(f"src/present/{rel}: writes no markup any more; take it off STILL_IN_PRESENT")
    for line in failures:
        print(line)
    if failures:
        return 1
    print(f"present_markup: ok ({len(found)} builders still in present)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
