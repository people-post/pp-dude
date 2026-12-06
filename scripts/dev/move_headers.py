#!/usr/bin/env python3
"""Moves headers inside modules/ and rewrites every include of them in the tree (capability-repos CR030: a module's
interface goes to its types/). Run again on a branch that includes the old paths to rebase it.

Usage: scripts/dev/move_headers.py <old> <new> [<old> <new> ...]   paths as included ("delivery/ReactionTypes.h")
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (".h", ".hpp", ".cpp", ".cc", ".mm", ".m")


def main(argv: list[str]) -> int:
    pairs = list(zip(argv[1::2], argv[2::2]))
    if not pairs or len(argv) % 2 == 0:
        print(__doc__)
        return 2
    for old, new in pairs:
        src, dst = ROOT / "modules" / old, ROOT / "modules" / new
        if src.exists():
            dst.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["git", "mv", str(src), str(dst)], cwd=ROOT, check=True)
    mapping = dict(pairs)
    pattern = re.compile(r'^(\s*#\s*(?:include|import)\s+")(' + "|".join(re.escape(o) for o in mapping) + r')"', re.M)
    files = subprocess.run(["git", "ls-files"], cwd=ROOT, check=True, capture_output=True, text=True).stdout.split()
    for rel in files:
        if not rel.endswith(SOURCE) or not (ROOT / rel).exists():
            continue
        path = ROOT / rel
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(lambda m: m.group(1) + mapping[m.group(2)] + '"', text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")
    subprocess.run(["git", "add", "-A"], cwd=ROOT, check=True)
    print(f"{len(pairs)} headers moved")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
