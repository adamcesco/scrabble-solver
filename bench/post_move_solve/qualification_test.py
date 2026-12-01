"""Qualification against a fresh board, including rows unreachable by the rack."""

import csv
import io
import subprocess
import tempfile
import unittest
from pathlib import Path

from bench.corpus.replay_game import write_board_csv
from bench.measurement_support.benchmark_inputs import ROOT
from bench.post_move_solve.inputs import worker_input


class QualificationTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        (self.directory / "words").write_text("ASK\nAT\nKO\n")
        before = ["." * 15] * 15
        before[5:8] = ["......AT.......", "......S........", "......K........"]
        after = before.copy()
        after[7] = "......KO......."
        write_board_csv(self.directory / "before.csv", before)
        write_board_csv(self.directory / "after.csv", after)
        self.case = dict(case="extend-k", before="before.csv", after="after.csv",
                         rack="Z", across=0, down=0, move=[(7, 7, "O")])

    def qualify(self):
        return subprocess.run([ROOT / "build/post_move_qualification", "words", "-"],
                              input=worker_input([self.case]), cwd=self.directory,
                              text=True, capture_output=True)

    def test_archive_disagreement_is_detected_even_if_the_rack_has_no_moves(self):
        # Same occupied squares, rows to rebuild, and counts, but different tiles.
        self.case["move"] = [(7, 7, "A")]
        result = self.qualify()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("extend-k: post-move position: across row 7: tiles", result.stderr)

    def test_a_missing_row_rebuild_fails_the_run(self):
        self.case["move"] = []
        result = self.qualify()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("extend-k: across row 7: expected 1 rebuilds, observed 0", result.stderr)

    def test_each_direction_must_match_the_archive(self):
        for direction in ("across", "down"):
            with self.subTest(direction=direction):
                self.case[direction] = 1
                result = self.qualify()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(f"extend-k: post-move {direction}", result.stderr)
                self.case[direction] = 0

    def test_refresh_rebuilds_each_changed_row_once_even_for_an_unplayable_rack(self):
        result = self.qualify()
        self.assertEqual(result.returncode, 0, result.stderr)
        [row] = csv.DictReader(io.StringIO(result.stdout))
        self.assertEqual(row["case"], "extend-k")
        # Across row 6 already touched a tile at column 7 on its other side.
        self.assertEqual(row["rebuilt_across_rows"], "7 8")
        self.assertEqual(row["rebuilt_down_rows"], "6 7 8")
        self.assertEqual(row["prepared_state"], "match")
        self.assertEqual(row["restored_state"], "match")


if __name__ == "__main__":
    unittest.main()
