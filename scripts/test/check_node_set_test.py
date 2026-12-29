"""scripts/check/check_node_set.py: what it takes and refuses (pp-specs DG012), without the network."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "check"))

import check_node_set as c  # noqa: E402

LIB = "lib-v5.2.0"
LIB_COMMIT = "1" * 40
NODE_LIST = {"pp-cpp-core": "v9.0.0", "pp-cpp-mesh": "v16.3.1", "pp-ledger": "lib-v7.9.0"}
COMMITS = {
    ("pp-node", LIB): LIB_COMMIT,
    ("pp-cpp-core", "v9.0.0"): "a" * 40,
    ("pp-cpp-core", "v9.1.0"): "b" * 40,
    ("pp-cpp-mesh", "v16.3.1"): "c" * 40,
    ("pp-ledger", "lib-v7.9.0"): "d" * 40,
}


def ours(**moved: str) -> dict[str, str]:
    pins = {"pp-cpp-core": "v9.0.0", "pp-cpp-mesh": "v16.3.1", "pp-cpp-comms": "v0.74.1", "pp-node": LIB}
    pins.update({k.replace("_", "-"): v for k, v in moved.items()})
    return pins


def record_text(core: str = "v9.1.0", core_commit: str = "b" * 40, head: str | None = None,
                ledger: str = "lib-v7.9.0") -> str:
    head = head or f"proof green: pp-node {LIB} {LIB_COMMIT}, steps main {'e' * 40}, run https://example/runs/2"
    return "\n".join([
        "# a comment",
        head,
        "date: 2026-12-26",
        f"pp-cpp-core {core} {core_commit}",
        f"pp-cpp-mesh v16.3.1 {'c' * 40}",
        f"pp-ledger {ledger} {'d' * 40}",
        "",
    ])


def judge(pins: dict[str, str], text: str = "", release: bool = False, lists: dict | None = None,
          commits: dict | None = None):
    records, errors = c.parse_records(text)
    assert not errors, errors
    return c.judge(pins, lists or {"pp-node": NODE_LIST}, records, commits or COMMITS, release)


class NodeSetTest(unittest.TestCase):
    def test_the_node_lists_set_needs_no_record(self):
        failures, notes = judge(ours())
        self.assertEqual(failures, [])
        self.assertIn("equals", notes[0])

    def test_ahead_without_a_record_is_refused(self):
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"))
        self.assertEqual(len(failures), 1)
        self.assertIn("pp-cpp-core v9.1.0 (pp-node: v9.0.0)", failures[0])

    def test_ahead_with_a_matching_proof_is_taken(self):
        failures, notes = judge(ours(pp_cpp_core="v9.1.0"), record_text())
        self.assertEqual(failures, [])
        self.assertIn("proved by https://example/runs/2 (2026-12-26)", notes[0])

    def test_a_line_without_steps_is_taken_only_for_the_run_from_before_them(self):
        first = next(iter(c.BEFORE_STEPS))
        head = f"proof green: pp-node {LIB} {LIB_COMMIT}, run {first}"
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(head=head))
        self.assertEqual(failures, [])
        head = f"proof green: pp-node {LIB} {LIB_COMMIT}, run https://example/runs/1"
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(head=head))
        self.assertIn("its line names no steps", failures[0])

    def test_a_run_from_a_tag_is_read_and_refused(self):
        head = f"trial red: pp-node {LIB} {LIB_COMMIT}, steps refs/tags/x {'e' * 40}, run https://example/runs/6 (x)"
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(head=head))
        self.assertIn("it is a trial red of refs/tags/x's steps", failures[0])

    def test_a_trial_a_red_run_or_another_branchs_steps_proves_nothing(self):
        for head in (f"trial green: pp-node {LIB} {LIB_COMMIT}, steps ci/x {'e' * 40}, run https://example/runs/3",
                     f"proof red: pp-node {LIB} {LIB_COMMIT}, steps main {'e' * 40}, run https://example/runs/4"
                     " (plan: failure, suite: skipped)",
                     f"proof green: pp-node {LIB} {LIB_COMMIT}, steps ci/x {'e' * 40}, run https://example/runs/5"):
            with self.subTest(head=head):
                failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(head=head))
                self.assertEqual(len(failures), 1)

    def test_a_proof_of_another_set_does_not_match(self):
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(core="v9.0.0", core_commit="a" * 40))
        self.assertIn("it ran pp-cpp-core v9.0.0, this set has v9.1.0", failures[0])

    def test_a_repo_only_the_node_pins_is_proved_at_the_nodes_own_pin(self):
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(ledger="lib-v7.8.0"))
        self.assertIn("it ran pp-ledger lib-v7.8.0, this set has lib-v7.9.0", failures[0])

    def test_a_tag_that_names_another_commit_than_the_proved_one_is_refused(self):
        moved = dict(COMMITS)
        moved[("pp-cpp-core", "v9.1.0")] = "f" * 40
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(), commits=moved)
        self.assertIn("pp-cpp-core v9.1.0 names " + "f" * 40, failures[0])
        moved = dict(COMMITS)
        moved[("pp-node", LIB)] = "f" * 40
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(), commits=moved)
        self.assertIn(f"{LIB} names " + "f" * 40, failures[0])

    def test_a_release_branch_takes_no_record(self):
        failures, _ = judge(ours(pp_cpp_core="v9.1.0"), record_text(), release=True)
        self.assertIn("a release branch ships pp-node lib-v5.2.0's own set", failures[0])
        self.assertEqual(judge(ours(), release=True)[0], [])

    def test_a_tag_older_than_a_library_asks_for_is_refused_with_or_without_a_record(self):
        lists = {"pp-node": NODE_LIST, "pp-cpp-comms": {"pp-cpp-mesh": "v16.4.0", "pp-cpp-core": "v8.2.0"}}
        failures, _ = judge(ours(), lists=lists)
        self.assertEqual(failures, ["pp-cpp-mesh v16.3.1 is older than pp-cpp-comms v0.74.1 asks for (v16.4.0)"])
        failures, _ = judge(ours(pp_cpp_core="v8.2.0"), lists={"pp-node": NODE_LIST})
        self.assertIn("pp-cpp-core v8.2.0 is older than pp-node lib-v5.2.0 asks for (v9.0.0)", failures)

    def test_a_comms_list_that_differs_is_said_not_refused(self):
        lists = {"pp-node": NODE_LIST, "pp-cpp-comms": {"pp-cpp-core": "v8.2.0", "pp-cpp-mesh": "v16.3.1"}}
        failures, notes = judge(ours(), lists=lists)
        self.assertEqual(failures, [])
        self.assertIn("pp-cpp-comms v0.74.1's own list differs from this set: pp-cpp-core v8.2.0 (here: v9.0.0)", notes)

    def test_a_realtime_list_that_differs_is_said_not_refused(self):
        lists = {"pp-node": NODE_LIST, "pp-cpp-realtime": {"pp-cpp-core": "v8.2.0", "pp-cpp-mesh": "v16.3.1"}}
        failures, notes = judge(ours(pp_cpp_realtime="v1.0.0"), lists=lists)
        self.assertEqual(failures, [])
        self.assertIn("pp-cpp-realtime v1.0.0's own list differs from this set: pp-cpp-core v8.2.0 (here: v9.0.0)",
                      notes)

    def test_a_backport_branch_for_a_release_branch_is_a_release_branch(self):
        for branch in ("release/app-1.2", "--release", "backport/pr-1180-to-release-app-1.2",
                       "backport/pr-7-to-release-node-5.1"):
            with self.subTest(branch=branch):
                self.assertTrue(c.is_release(branch))
        for branch in ("main", "dude/pin-x", "backport/notes", "backport/pr-7-to-main"):
            with self.subTest(branch=branch):
                self.assertFalse(c.is_release(branch))

    def test_a_pin_that_is_not_a_version_is_said_not_compared(self):
        lists = {"pp-node": NODE_LIST, "pp-cpp-comms": {"pp-cpp-mesh": "main"}}
        failures, notes = judge(ours(), lists=lists)
        self.assertEqual(failures, [])
        self.assertTrue(any("not compared" in note for note in notes))

    def test_a_malformed_record_is_said(self):
        records, errors = c.parse_records(record_text() + "pp-cpp-amp v9.17.0 short\n")
        self.assertEqual(len(errors), 1)
        records, errors = c.parse_records("pp-cpp-core v9.1.0 " + "b" * 40 + "\n")
        self.assertIn("a record starts with proof.yml's line", errors[0])
        records, errors = c.parse_records(record_text().replace("date: 2026-12-26\n", ""))
        self.assertIn("has no `date:` line", errors[0])

    def test_the_recorded_proofs_parse(self):
        records, errors = c.parse_records(c.RECORDS.read_text(encoding="utf-8"))
        self.assertEqual(errors, [])
        self.assertTrue(records)


if __name__ == "__main__":
    unittest.main()
