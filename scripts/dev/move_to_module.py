#!/usr/bin/env python3
"""Moves a capability into modules/<name>/ in namespace pp::<name> (pp-specs cpp-source-layout CS006; capability-repos
CR030 step 3).

What it does, mechanically (no hand edits mixed in; run it again on a branch that touches the module to rebase it):
- `git mv`s the capability's folders to their roles: its common layer to `<name>/types/`, its lib and domain layers
  to `<name>/`, its feature layer to `<name>/hub/` (subfolders as the table below names them), with their tests/ and
  testing/; its CMakeLists.txt, docs/ and text_keys.txt to `modules/<name>/`. The per-layer CMakeLists.txt files go:
  the module's is written by hand in the same commit (merging layers is not mechanical).
- Rewrites every `#include`/`#import` of the old paths in the whole tree.
- In the moved files: `namespace pbr` becomes `pp::<name>`, `pbr::` becomes `pp::<name>::`, and the bridge headers
  (common/PbrCompat.h, common/MeshAlias.h) give way to the module's own `<name>/types/Names.h`, which brings in core's
  names and the modules below it.
- Renames the module's CMake targets everywhere (CS rule 8: a module with its own prefix is its own `<ns>`).

Usage: scripts/dev/move_to_module.py <name>   (from the repo root, on a clean tree)
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# name: (folder moves (old under capabilities/<name>/src → new under modules/<name>), target renames, modules below)
MODULES: dict[str, dict] = {
    "content": {
        "dirs": [("common/content", "types"), ("lib/content", ""), ("domain/content", "")],
        "targets": {
            "pp_content_types": "pp_content_types",
            "pp_content_testing": "pp_content_testing",
            "pp_content": "pp_content",
            "pp_content": "pp_content",
        },
        "below": [],
    },
    "delivery": {
        "dirs": [("common/chat", "types"), ("lib/delivery", ""), ("domain/delivery", ""), ("feature/delivery", "hub")],
        "targets": {
            "pp_delivery_types": "pp_delivery_types",
            "pp_delivery_testing": "pp_delivery_testing",
            "pp_delivery": "pp_delivery",
            "pp_delivery": "pp_delivery",
            "pp_delivery_hub": "pp_delivery_hub",
        },
        "below": ["content"],
    },
    "pricing": {
        "dirs": [("lib/pricing", "")],
        "targets": {"pp_pricing": "pp_pricing"},
        "below": ["content", "delivery"],
    },
    "conversation": {
        "dirs": [("common/thread", "types"), ("lib/conversation", ""), ("feature/conversation", "hub")],
        "targets": {
            "pp_conversation_types": "pp_conversation_types",
            "pp_conversation_testing": "pp_conversation_testing",
            "pp_conversation": "pp_conversation",
            "pp_conversation_hub": "pp_conversation_hub",
        },
        "below": ["content", "delivery", "pricing"],
    },
    "account": {
        "dirs": [("lib/account", ""), ("feature/account", "hub")],
        "targets": {"pp_account": "pp_account", "pp_account_hub": "pp_account_hub"},
        "below": ["content", "delivery"],
    },
    "media": {
        "dirs": [("common/media_engine", "types"), ("lib/media", "")],
        "targets": {"pp_media_types": "pp_media_types", "pp_media": "pp_media"},
        "below": [],
    },
    "live": {
        "dirs": [
            ("common/live", "types"),
            ("lib/live", ""),
            ("domain/transport", "transport"),
            ("feature/live/testing", "testing"),
            ("feature/live", "hub"),
        ],
        "targets": {
            "pp_live_types": "pp_live_types",
            "pp_live": "pp_live",
            "pp_live_transport": "pp_live_transport",
            "pp_live_hub": "pp_live_hub",
            "pp_live_testing": "pp_live_testing",
        },
        "below": ["media"],
    },
    "calls": {
        "dirs": [
            ("lib/calls/testing", "testing"),
            ("lib/calls", ""),
            ("lib/call_audio", "audio"),
            ("feature/calls", "hub"),
        ],
        "targets": {
            "pp_calls_testing": "pp_calls_testing",
            "pp_calls": "pp_calls",
            "pp_calls_audio": "pp_calls_audio",
            "pp_calls_hub": "pp_calls_hub",
        },
        "below": ["content", "delivery", "pricing", "conversation", "media", "live"],
    },
    "messaging": {
        "dirs": [
            ("lib/messaging", ""),
            ("lib/voice", "voice"),
            ("domain/attachments", "attachments"),
            ("feature/conversations", "hub"),
        ],
        "targets": {
            "pp_messaging_testing": "pp_messaging_testing",
            "pp_messaging": "pp_messaging",
            "pp_messaging_voice": "pp_messaging_voice",
            "pp_messaging_attachments": "pp_messaging_attachments",
            "pp_messaging_hub": "pp_messaging_hub",
        },
        "below": ["content", "delivery", "pricing", "conversation", "account", "media"],
    },
}

TEXT_SUFFIXES = {".h", ".hpp", ".cpp", ".cc", ".mm", ".m", ".txt", ".cmake", ".py", ".sh", ".yml", ".yaml"}
SKIP_DIRS = {".git", "third_party", "build", "node_modules"}


def git(*args: str) -> str:
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout


def tracked_files() -> list[Path]:
    return [ROOT / p for p in git("ls-files").splitlines() if not set(Path(p).parts) & SKIP_DIRS]


def move(name: str, spec: dict) -> list[Path]:
    src = ROOT / "capabilities" / name
    dest = ROOT / "modules" / name
    moved: list[Path] = []
    for item in ("CMakeLists.txt", "docs", "text_keys.txt"):
        if (src / item).exists():
            dest.mkdir(parents=True, exist_ok=True)
            git("mv", str(src / item), str(dest / item))
    for old, new in spec["dirs"]:
        old_dir = src / "src" / old
        new_dir = dest / new if new else dest
        for path in sorted(p for p in old_dir.rglob("*") if p.is_file()):
            rel = path.relative_to(old_dir)
            if rel.name == "CMakeLists.txt" and len(rel.parts) == 1:
                git("rm", "-q", str(path))  # the layer's build: the module's is written by hand
                continue
            if rel.name == "CMakeLists.txt" and rel.parts[0] == "tests" and len(rel.parts) == 2:
                git("rm", "-q", str(path))  # one tests/CMakeLists.txt per folder, written by hand
                continue
            target = new_dir / rel
            if target.exists():
                raise SystemExit(f"{target.relative_to(ROOT)}: already there (two layers have a file of this name)")
            target.parent.mkdir(parents=True, exist_ok=True)
            git("mv", str(path), str(target))
            moved.append(target)
    return moved


def include_map(name: str, spec: dict) -> list[tuple[str, str]]:
    pairs = []
    for old, new in spec["dirs"]:
        pairs.append((f"{old}/", f"{name}/{new}/" if new else f"{name}/"))
    return pairs


def rewrite_includes(files: list[Path], pairs: list[tuple[str, str]]) -> None:
    pattern = re.compile(r'^(\s*#\s*(?:include|import)\s+")(' + "|".join(re.escape(o) for o, _ in pairs) + r')', re.M)
    mapping = dict(pairs)
    for path in files:
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm", ".m"} or not path.exists():
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(lambda m: m.group(1) + mapping[m.group(2)], text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def rewrite_namespace(moved: list[Path], name: str) -> None:
    ns = f"pp::{name}"
    names_header = f'#include "{name}/types/Names.h"'
    for path in moved:
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm"}:
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = re.sub(r"\bnamespace pbr(::|\s*\{)", lambda m: f"namespace {ns}" + m.group(1), text)
        new = re.sub(r"\}\s*//\s*namespace pbr\b", f"}} // namespace {ns}", new)
        new = re.sub(r"\busing namespace (::)?pbr\b", lambda m: f"using namespace {m.group(1) or ''}{ns}", new)
        new = re.sub(r"(?<![\w:])(::)?pbr::", lambda m: f"{m.group(1) or ''}{ns}::", new)
        new = re.sub(r'^\s*#include "common/MeshAlias\.h"\n', "", new, flags=re.M)
        if re.search(r'^\s*#include "common/PbrCompat\.h"', new, re.M):
            new = re.sub(r'^(\s*)#include "common/PbrCompat\.h"', r"\1" + names_header, new, count=1, flags=re.M)
        elif ns in new and names_header not in new and not path.name == "Names.h":
            includes = list(re.finditer(r'^\s*#\s*(include|import)\s+[<"].*$', new, re.M))
            if includes:
                at = includes[-1].end()
                new = new[:at] + "\n" + names_header + new[at:]
            else:
                pragma = re.search(r"^#pragma once\s*$", new, re.M)
                at = pragma.end() if pragma else 0
                new = new[:at] + "\n" + names_header + "\n" + new[at:]
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def write_names_header(name: str, spec: dict) -> Path:
    path = ROOT / "modules" / name / "types" / "Names.h"
    path.parent.mkdir(parents=True, exist_ok=True)
    below = "".join(f'#include "{b}/types/Names.h"\n' for b in spec["below"])
    uses = "".join(f"using namespace ::pp::{b};\n" for b in spec["below"])
    path.write_text(
        "#pragma once\n"
        f"// The names `pp::{name}` code reads unqualified (CR030 step 3, transitional): pp-cpp-common's and\n"
        "// pp-cpp-core's (core/types/CommonNames.h), and the modules below it. Each module carries its own, so none\n"
        "// depends on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002) can\n"
        "// replace these directives module by module later.\n"
        '#include "core/types/CommonNames.h"\n'
        f"{below}\n"
        f"namespace pp::{name} {{\n"
        "using namespace ::pp::core;\n"
        f"{uses}"
        f"}} // namespace pp::{name}\n",
        encoding="utf-8",
    )
    git("add", str(path))
    return path


def rename_targets(files: list[Path], targets: dict[str, str]) -> None:
    pattern = re.compile(r"\b(" + "|".join(re.escape(t) for t in sorted(targets, key=len, reverse=True)) + r")\b")
    for path in files:
        if not path.exists() or not (path.name == "CMakeLists.txt" or path.suffix in {".cmake", ".py", ".sh", ".yml"}):
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(lambda m: targets[m.group(1)], text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def rewrite_paths(files: list[Path], name: str) -> None:
    """Build, check and CI files name the module's folder (`capabilities/<name>` → `modules/<name>`)."""
    pattern = re.compile(r"\bcapabilities/" + re.escape(name) + r"\b")
    for path in files:
        if not path.exists() or not (
            path.name in {"CMakeLists.txt", "CODEOWNERS"} or path.suffix in {".cmake", ".py", ".sh", ".yml"}
        ):
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(f"modules/{name}", text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


DEFINITION = re.compile(r"^(class|struct)\s+(?:\[\[[^\]]*\]\]\s*)?(\w+)\b(?:\s+final)?\s*(?::[^;{]*)?\{", re.M)
# Namespace scope only: this tree does not indent inside a namespace, so an indented one is a class member.
FORWARD = re.compile(r"^()(class|struct)\s+(\w+)\s*;[ \t]*(?://.*)?\n", re.M)


def module_types(name: str) -> dict[str, str]:
    """The classes and structs the module defines at namespace scope (column 0) in its headers: name → keyword."""
    kinds: dict[str, str] = {}
    for path in (ROOT / "modules" / name).rglob("*.h"):
        for kind, type_name in DEFINITION.findall(path.read_text(encoding="utf-8", errors="surrogateescape")):
            kinds.setdefault(type_name, kind)
    return kinds


def fix_forward_declarations(files: list[Path], name: str) -> None:
    """A forward declaration of a moved type in another namespace (`struct ThreadMessage;` in pbr) would declare a
    second type: it becomes one in the module's namespace, before the file's first namespace."""
    kinds = module_types(name)
    own = str(ROOT / "modules" / name) + "/"
    for path in files:
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm"} or not path.exists() or str(path).startswith(own):
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        found = [m for m in FORWARD.finditer(text) if m.group(3) in kinds]
        if not found:
            continue
        names = sorted({m.group(3) for m in found})
        for m in reversed(found):
            text = text[: m.start()] + text[m.end() :]
        block = f"namespace pp::{name} {{\n" + "".join(f"{kinds[n]} {n};\n" for n in names) + f"}} // namespace pp::{name}\n\n"
        first = re.search(r"^namespace\s", text, re.M)
        at = first.start() if first else len(text)
        text = text[:at] + block + text[at:]
        path.write_text(text, encoding="utf-8", errors="surrogateescape")


def rewrite_source_paths(files: list[Path], name: str, spec: dict) -> None:
    """Paths to the moved folders in tests that read sources, scripts and docs (`capabilities/<name>/src/lib/<name>/`
    → `modules/<name>/`)."""
    pairs = []
    for old, new in spec["dirs"]:
        pairs.append((f"capabilities/{name}/src/{old}", f"modules/{name}/{new}".rstrip("/")))
    pairs.append((f"capabilities/{name}/src", f"modules/{name}"))
    for path in files:
        if not path.exists():
            continue
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm", ".py", ".sh", ".md", ".yml", ".cmake"} and \
                path.name not in {"CMakeLists.txt", "CODEOWNERS"}:
            continue
        if path.name == "move_to_module.py":
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = text
        for old, replacement in pairs:
            new = new.replace(old, replacement)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def bridge_for_app(name: str) -> None:
    """pbr code (the app, the capabilities not moved yet) reads the module's names as before."""
    path = ROOT / "compat" / "common" / "PbrCompat.h"
    text = path.read_text(encoding="utf-8")
    line = f"using namespace ::pp::{name}; // modules/{name} (CR030 step 3)\n"
    if line in text:
        return
    anchor = "namespace pbr {\nusing namespace ::pp::core;\n"
    if anchor not in text:
        raise SystemExit("compat/common/PbrCompat.h: its `namespace pbr { using namespace ::pp::core;` is not found")
    text = text.replace(anchor, f"namespace pp::{name} {{}}\n" + anchor + line, 1)
    path.write_text(text, encoding="utf-8")


def main(argv: list[str]) -> int:
    if len(argv) != 2 or argv[1] not in MODULES:
        print(__doc__)
        return 2
    name = argv[1]
    spec = MODULES[name]
    if git("status", "--porcelain", "--untracked-files=no").strip():
        raise SystemExit("the tree has changes: commit or set them aside first")
    moved = move(name, spec)
    files = tracked_files()
    rewrite_includes(files + moved, include_map(name, spec))
    rewrite_namespace(moved, name)
    write_names_header(name, spec)
    rename_targets(files, spec["targets"])
    # Full source paths before the folder, or `capabilities/<name>/src/…` would become `modules/<name>/src/…`.
    rewrite_source_paths(tracked_files(), name, spec)
    rewrite_paths([p for p in files if "scripts/dev/move_to_module.py" not in str(p)], name)
    fix_forward_declarations(tracked_files(), name)
    bridge_for_app(name)
    git("add", "-A")
    print(f"modules/{name}: {len(moved)} files moved; write modules/{name}/CMakeLists.txt and its tests/ by hand")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
