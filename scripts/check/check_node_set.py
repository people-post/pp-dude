#!/usr/bin/env python3
"""The set this tree pins, against pp-node's library and the proofs recorded for it (pp-specs DG012).

cmake/PpPins.cmake pins pp-node's library (lib-vX.Y.Z) and the lower libraries. Where a lower tag differs from the
library tag's own list on a repository both pin, the app pins ahead of pp-node; that needs a proof (pp-node's
proof.yml: its full build and suite of that library commit on exactly this set), recorded in cmake/PpNodeProofs.txt.
This refuses:

- on any branch, a pinned tag older than one a library this tree builds asks for, at the library's tag;
- off a release branch, a set that differs from pp-node's list with no record that matches it: a green proof of
  this library tag, its commit, and every repository of the proof at the tag this tree uses (one this tree does not
  pin at pp-node's own) and the commit that tag names now;
- on a release branch, any difference from pp-node's list: a release ships the set the library was tagged on, and
  takes no record.

A record is what proof.yml's last job prints: its line, then `<repo> <tag> <commit>` per pin, and a `date: YYYY-MM-DD`
line; records are split by blank lines, `#` starts a comment. Only a run of main's steps is a proof ("trial" is not).

  check_node_set.py [branch | --release]   (default: the PR's base, else the pushed branch, else HEAD's)

$PP_NODE_DIR (any repo: $PP_X_Y_DIR) reads that checkout's cmake/PpPins.cmake instead of fetching it at the tag; the
commits a tag names always come from the remote.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PINS = ROOT / "cmake" / "PpPins.cmake"
RECORDS = ROOT / "cmake" / "PpNodeProofs.txt"
NODE = "pp-node"
COMMS = "pp-cpp-comms"
# The libraries whose pins follow ours (pp-specs DG012 4, DG014 8).
FOLLOWERS = (COMMS, "pp-cpp-realtime")
# The one proof whose line names no steps: before pp-node #165 every line had none; since, every line names its steps'
# branch and commit. It ran main's steps (33a0ef27). No later line may leave them out.
BEFORE_STEPS = {"https://github.com/people-post/pp-node/actions/runs/51809887829"}

PIN_LINE = re.compile(r"^pp_pin\(([a-z0-9-]+)\s+TAG\s+([^\s)]+)", re.M)
HEAD_LINE = re.compile(
    r"^(proof|trial) (green|red): pp-node (lib-v[0-9.]+) ([0-9a-f]{40}), "
    r"(?:steps (\S+) ([0-9a-f]{40}), )?run (https://\S+?)(?: \(.*\))?$")
RECORD_PIN = re.compile(r"^([a-z0-9-]+) (\S+) ([0-9a-f]{40})$")
DATE_LINE = re.compile(r"^date: (\d{4}-\d{2}-\d{2})$")


def pins_of(text: str) -> dict[str, str]:
    """A pin list's `repo → tag`, the first pin of each as PpFetchPin takes it."""
    pins: dict[str, str] = {}
    for repo, tag in PIN_LINE.findall(text):
        pins.setdefault(repo, tag)
    return pins


def version(tag: str) -> tuple[int, ...] | None:
    match = re.fullmatch(r"(?:[a-z]+-)?v(\d+(?:\.\d+)*)", tag)
    return tuple(int(n) for n in match.group(1).split(".")) if match else None


@dataclass
class Record:
    kind: str
    result: str
    tag: str
    commit: str
    steps_branch: str | None
    run: str
    date: str | None = None
    pins: dict[str, tuple[str, str]] = field(default_factory=dict)  # repo → (tag, commit)


def parse_records(text: str) -> tuple[list[Record], list[str]]:
    records: list[Record] = []
    errors: list[str] = []
    current: Record | None = None
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            current = None
            continue
        if head := HEAD_LINE.match(line):
            current = Record(kind=head[1], result=head[2], tag=head[3], commit=head[4], steps_branch=head[5],
                             run=head[7])
            records.append(current)
        elif current is None:
            errors.append(f"line {number}: a record starts with proof.yml's line: {raw.strip()}")
        elif date := DATE_LINE.match(line):
            current.date = date[1]
        elif pin := RECORD_PIN.match(line):
            current.pins[pin[1]] = (pin[2], pin[3])
        else:
            errors.append(f"line {number}: not `<repo> <tag> <commit>` nor `date: YYYY-MM-DD`: {raw.strip()}")
    for record in records:
        if record.date is None:
            errors.append(f"the record of {record.run} has no `date:` line")
        if not record.pins:
            errors.append(f"the record of {record.run} lists no pins")
    return records, errors


Commits = dict[tuple[str, str], str]  # (repo, tag) → the commit the tag names now


def why_not(record: Record, ours: dict[str, str], node_list: dict[str, str], commits: Commits) -> str | None:
    """None when `record` proves this set; else why not."""
    if record.tag != ours[NODE]:
        return f"it proves {record.tag}"
    if record.steps_branch is None and record.run not in BEFORE_STEPS:
        return "its line names no steps (only a run from before pp-node #165 may)"
    if record.kind != "proof" or record.result != "green" or record.steps_branch not in (None, "main"):
        steps = f" of {record.steps_branch}'s steps" if record.steps_branch else ""
        return f"it is a {record.kind} {record.result}{steps}"
    if commits.get((NODE, record.tag)) != record.commit:
        return f"{record.tag} names {commits.get((NODE, record.tag), 'nothing')}, not the proved {record.commit}"
    for repo, node_tag in sorted(node_list.items()):
        want = ours.get(repo, node_tag)
        if repo not in record.pins:
            return f"it has no {repo}"
        tag, commit = record.pins[repo]
        if tag != want:
            return f"it ran {repo} {tag}, this set has {want}"
        if commits.get((repo, tag)) != commit:
            return f"{repo} {tag} names {commits.get((repo, tag), 'nothing')}, not the proved {commit}"
    return None


def judge(ours: dict[str, str], lists: dict[str, dict[str, str]], records: list[Record],
          commits: Commits, release: bool) -> tuple[list[str], list[str]]:
    """(failures, notes). `lists`: each pinned library's own list at the tag this tree pins (pp-node's included)."""
    failures: list[str] = []
    notes: list[str] = []
    for library, its in sorted(lists.items()):
        for repo, asked in sorted(its.items()):
            used = ours.get(repo)
            if used is None or used == asked:
                continue
            if version(used) is None or version(asked) is None:
                notes.append(f"{repo}: {used} and the {asked} {library} {ours[library]} asks for are not both "
                             "versions; not compared")
            elif version(used) < version(asked):
                failures.append(f"{repo} {used} is older than {library} {ours[library]} asks for ({asked})")
    # DG012 4 (and DG014 8): pp-cpp-comms' and pp-cpp-realtime's pins stay equal to ours. A lag is said here, not
    # refused: their own releases move them.
    for library in FOLLOWERS:
        theirs = lists.get(library, {})
        lag = [f"{repo} {theirs[repo]} (here: {tag})"
               for repo, tag in sorted(ours.items()) if repo in theirs and theirs[repo] != tag]
        if lag:
            notes.append(f"{library} {ours.get(library)}'s own list differs from this set: {', '.join(lag)}")
    node_list = lists.get(NODE, {})
    ahead = {repo: (node_list[repo], tag) for repo, tag in ours.items() if repo in node_list and tag != node_list[repo]}
    if not ahead:
        notes.append(f"the set equals pp-node {ours[NODE]}'s own list on every repository both pin")
        return failures, notes
    moved = ", ".join(f"{repo} {tag} (pp-node: {theirs})" for repo, (theirs, tag) in sorted(ahead.items()))
    if release:
        failures.append(f"a release branch ships pp-node {ours[NODE]}'s own set; this one differs: {moved}")
        return failures, notes
    reasons = []
    for record in records:
        reason = why_not(record, ours, node_list, commits)
        if reason is None:
            notes.append(f"differs from pp-node {ours[NODE]}'s list ({moved}), proved by {record.run} ({record.date})")
            return failures, notes
        reasons.append(f"{record.run}: {reason}")
    failures.append(f"differs from pp-node {ours[NODE]}'s list ({moved}) with no proof recorded in "
                    f"{RECORDS.relative_to(ROOT)}" + ("".join(f"\n  {r}" for r in reasons) if reasons else ""))
    return failures, notes


def git(*args: str, cwd: Path | None = None) -> str:
    done = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if done.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)}: {done.stderr.strip()}")
    return done.stdout


def url(repo: str) -> str:
    return f"https://github.com/people-post/{repo}.git"


def tag_commit(repo: str, tag: str) -> str | None:
    """The commit `tag` names on the remote now (an annotated tag peeled)."""
    out = git("ls-remote", url(repo), f"refs/tags/{tag}", f"refs/tags/{tag}^{{}}")
    found = dict(reversed(line.split("\t")) for line in out.splitlines())
    return found.get(f"refs/tags/{tag}^{{}}") or found.get(f"refs/tags/{tag}")


def list_at(repo: str, tag: str) -> dict[str, str]:
    """`repo`'s own pin list at `tag` (empty when it keeps none)."""
    local = os.environ.get(repo.upper().replace("-", "_") + "_DIR")
    if local:
        path = Path(local) / "cmake" / "PpPins.cmake"
        return pins_of(path.read_text(encoding="utf-8")) if path.exists() else {}
    with tempfile.TemporaryDirectory(prefix=f"{repo}-") as tmp:
        git("init", "-q", cwd=Path(tmp))
        git("remote", "add", "origin", url(repo), cwd=Path(tmp))  # a named remote: the one file shown is fetched then
        git("fetch", "-q", "--depth", "1", "--filter=blob:none", "origin", f"refs/tags/{tag}", cwd=Path(tmp))
        try:
            return pins_of(git("show", "FETCH_HEAD:cmake/PpPins.cmake", cwd=Path(tmp)))
        except RuntimeError:
            return {}


def is_release(branch: str) -> bool:
    """A release branch, or the backport bot's branch for one (backport.yml: backport/pr-<n>-to-release-app-X.Y with
    '/' as '-'), whose dispatched run is the one the release branch's pull request shows."""
    return (branch == "--release" or branch.startswith("release/")
            or re.fullmatch(r"backport/pr-\d+-to-release-.+", branch) is not None)


def main(argv: list[str]) -> int:
    branch = argv[1] if len(argv) > 1 else (os.environ.get("GITHUB_BASE_REF") or os.environ.get("GITHUB_REF_NAME")
                                            or git("rev-parse", "--abbrev-ref", "HEAD", cwd=ROOT).strip())
    release = is_release(branch)
    ours = pins_of(PINS.read_text(encoding="utf-8"))
    if NODE not in ours:
        print("node set: no pp-node pin")
        return 0
    records, errors = parse_records(RECORDS.read_text(encoding="utf-8") if RECORDS.exists() else "")
    try:
        lists = {repo: list_at(repo, tag) for repo, tag in ours.items()}
        node_list = lists[NODE]
        wanted = {(NODE, ours[NODE])} | {(repo, ours.get(repo, tag)) for repo, tag in node_list.items()}
        wanted |= {(repo, tag) for record in records if record.tag == ours[NODE]
                   for repo, (tag, _) in record.pins.items()}
        commits = {key: commit for key in sorted(wanted) if (commit := tag_commit(*key))}
    except RuntimeError as error:
        print(f"FAIL: could not read the pinned libraries' lists or tags from GitHub, so nothing was checked: {error}")
        return 1
    failures, notes = judge(ours, lists, records, commits, release)
    for note in notes:
        print(f"node set: {note}")
    for message in errors + failures:
        print(f"FAIL: {message}")
    return 1 if errors or failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
