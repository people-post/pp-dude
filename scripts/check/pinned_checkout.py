"""A pinned library's source, for a check that reads it (pp-cpp-comms' modules: their interface and text keys).

$PP_CPP_COMMS_DIR (any `pp-x-y` repo: $PP_X_Y_DIR) when set, e.g. a sibling checkout; else the tag cmake/PpPins.cmake
pins, fetched shallow into a temporary folder that goes when the process exits.
"""

from __future__ import annotations

import atexit
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
_cache: dict[str, Path] = {}


def pinned_tag(repo: str) -> str:
    text = (ROOT / "cmake" / "PpPins.cmake").read_text(encoding="utf-8")
    match = re.search(rf"^pp_pin\({re.escape(repo)}\s+TAG\s+([^\s)]+)", text, re.M)
    if not match:
        sys.exit(f"cmake/PpPins.cmake: no pin for {repo}")
    return match.group(1)


def pinned_checkout(repo: str) -> Path:
    if repo in _cache:
        return _cache[repo]
    env = os.environ.get(repo.upper().replace("-", "_") + "_DIR")
    if env:
        _cache[repo] = Path(env)
        return _cache[repo]
    tag = pinned_tag(repo)
    tmp = Path(tempfile.mkdtemp(prefix=f"{repo}-"))
    atexit.register(shutil.rmtree, tmp, True)
    url = f"https://github.com/people-post/{repo}.git"
    for args in (["init", "-q"], ["-c", "core.autocrlf=false", "fetch", "-q", "--depth", "1", url, f"refs/tags/{tag}"],
                 ["-c", "core.autocrlf=false", "checkout", "-q", "FETCH_HEAD"]):
        if subprocess.run(["git", "-C", str(tmp), *args], capture_output=True, text=True).returncode != 0:
            sys.exit(f"{repo} {tag}: could not fetch {url} (set {repo.upper().replace('-', '_')}_DIR to a checkout)")
    _cache[repo] = tmp
    return tmp
