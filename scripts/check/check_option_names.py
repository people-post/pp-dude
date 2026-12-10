#!/usr/bin/env python3
"""The shared build options and variables are PP_<name>, not PP_BROWSER_<name> (pp-specs cpp-source-layout CS011).

The old names are gone (pp-cpp-core v5.0.0 dropped the shim that read them): an old name set on the command line or
read in a CMake file is silently empty, so none may appear. The app's own compile definitions (PP_BROWSER_ASSETS_DIR=…
for its tests) are not checked.

  python3 scripts/check/check_option_names.py
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NAMES = (
    "BUILD_TESTS BUILD_TESTS_DEFAULT DEV_TOOLS HEADLESS VERSION RELEASE_VERSION COMPILER_CACHE COMPILER_CACHE_BIN "
    "COMPILER_CACHE_NAME WARNINGS_AS_ERRORS DESKTOP_OS IS_MOBILE IS_IOS IS_ANDROID MOBILE DEV_PIN CAPABILITY "
    "CAPABILITY_SRC PACKAGED_BUILD APP_TARGET REGISTERED_TEST_DIRS MACOS_DEPLOYMENT_TARGET UI_DEMO WITH_LEDGER"
).split()
ALT = "|".join(sorted(NAMES, key=len, reverse=True))
# A read or a setting of the variable; "NAME=" alone is a C++ macro definition, "-DNAME=" a CMake setting.
OLD = re.compile(r"(?<![\w-])PP_BROWSER_(" + ALT + r")\b(?!=)|-DPP_BROWSER_(" + ALT + r")\b")
PATTERNS = ["CMakeLists.txt", "*/CMakeLists.txt", "*.cmake", "*.yml", "*.yaml", "*.sh", "*.gradle", "*.ps1"]
ALLOWED = {"scripts/check/check_option_names.py"}


def main() -> int:
    files = subprocess.run(
        ["git", "ls-files", *PATTERNS], cwd=ROOT, capture_output=True, text=True, check=True
    ).stdout.split()
    bad: list[str] = []
    for name in files:
        if name.startswith("third_party/") or name in ALLOWED:
            continue
        for number, line in enumerate((ROOT / name).read_text(errors="ignore").splitlines(), 1):
            if OLD.search(line):
                bad.append(f"{name}:{number}: {line.strip()}")
    for site in bad:
        print(f"FAIL: an old option name (use PP_<name>, cpp-source-layout CS011): {site}")
    if bad:
        return 1
    print("option names: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
