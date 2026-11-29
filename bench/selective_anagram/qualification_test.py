"""Regression checks for comparing independently captured candidate decisions."""

from collections import Counter
import csv
import json
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from bench.measurement_support.benchmark_inputs import sha256
from bench.measurement_support.paired_timings import Pair, summarize
from .qualification import compare_cases, compare_direction, read_decisions, verify_reference
from .reference import COHORTS, DICTIONARY, REVISION


class DecisionQualificationTest(unittest.TestCase):
    def test_missing_duplicate_identifies_decision_despite_equal_totals(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "trace.csv"
            header = "direction,row,column,word,accepted\n"
            first = "down,3,5,FEEL,1\n"
            second = "down,3,5,FLEE,1\n"
            path.write_text(header + first + first + second)
            reference = read_decisions(path)
            path.write_text(header + second + first + second)
            production = read_decisions(path)

        with self.assertRaisesRegex(ValueError, r"game1 down.*missing 1 at \(3,5\) FEEL accepted, "
                                               r"extra 1 at \(3,5\) FLEE accepted"):
            compare_direction("game1 down", reference["down"], production["down"], 3, 3)

    def test_solver_must_return_the_accepted_count_in_each_direction(self):
        decisions = Counter({(3, 5, "FEEL", True): 2, (3, 5, "FLEE", False): 1})
        with self.assertRaisesRegex(ValueError, r"game2 across.*returned 3.*accepted 2"):
            compare_direction("game2 across", decisions, decisions, 2, 3)


class ArchivedDecisionTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.reference = Path(tmp.name) / "reference"
        self.actual = Path(tmp.name) / "actual"
        (self.reference / "decisions").mkdir(parents=True)
        self.actual.mkdir()
        self.data = Path(tmp.name) / "data"
        dictionary = self.data / DICTIONARY
        dictionary.parent.mkdir(parents=True)
        dictionary.write_text("FEEL\nFLEE\n")
        (self.reference / "provenance.json").write_text(json.dumps(dict(
            revision=REVISION, solver="place-and-restore", dictionary_sha256=sha256(dictionary))))
        board = self.reference / "inputs/board.csv"
        board.parent.mkdir()
        board.write_text("E\n")
        trace = ("direction,row,column,word,accepted\n"
                 "across,3,5,FEEL,1\nacross,3,5,FEEL,1\ndown,4,6,FLEE,0\n")
        (self.reference / "decisions/board.csv").write_text(trace)
        (self.actual / "board.csv").write_text(trace)
        (self.actual / "counts.csv").write_text("board,across,down\nboard.csv,2,0\n")
        self.case = dict(cohort="fixture", case="game", stage="early", board="board.csv",
                         board_sha256=sha256(board),
                         across_candidates=2, across=2, down_candidates=1, down=0)

    def compare(self, cohort_totals=(1, 3, 2)):
        with (self.reference / "cases.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=self.case)
            writer.writeheader()
            writer.writerow(self.case)
        with patch.dict(COHORTS, {"fixture": cohort_totals}, clear=True):
            cases, _ = verify_reference(self.reference, self.data)
            return list(compare_cases(cases, self.reference, self.actual))

    def test_reads_the_archived_trace_once_for_validation_and_comparison(self):
        archive = self.reference / "decisions/board.csv"
        reads = []
        open_path = Path.open

        def record_open(path, *args, **kwargs):
            if path == archive:
                reads.append(path)
            return open_path(path, *args, **kwargs)

        with patch.object(Path, "open", record_open):
            results = self.compare()
        self.assertEqual(reads, [archive])
        self.assertEqual([(r["direction"], r["reference_decisions"], r["production_accepted"])
                          for r in results], [("across", 2, 2), ("down", 1, 0)])

    def test_archive_candidate_counts_include_repeated_decisions(self):
        self.case["across_candidates"] = 1
        with self.assertRaisesRegex(ValueError, r"game.*2 across_candidates, expected 1"):
            self.compare()

    def test_archived_accepted_count_must_match_the_directional_trace(self):
        self.case["down"] = 1
        with self.assertRaisesRegex(ValueError, r"game down.*trace accepted 0, archive accepted 1"):
            self.compare()

    def test_invalid_direction_or_acceptance_identifies_the_input_trace(self):
        for path in (self.reference / "decisions/board.csv", self.actual / "board.csv"):
            valid = path.read_text()
            for row in ("diagonal,3,5,FEEL,1", "across,3,5,FEEL,yes"):
                with self.subTest(path=path, row=row):
                    path.write_text("direction,row,column,word,accepted\n" + row + "\n")
                    with self.assertRaises(ValueError) as error:
                        self.compare()
                    self.assertIn(str(path), str(error.exception))
                    self.assertIn("invalid decision", str(error.exception))
            path.write_text(valid)

    def test_cohort_candidate_and_accepted_counts_must_match_the_frozen_totals(self):
        for totals in ((1, 2, 2), (1, 3, 1)):
            with self.subTest(totals=totals):
                with self.assertRaisesRegex(ValueError, r"fixture.*3 decisions, 2 accepted"):
                    self.compare(totals)


class QualificationWorkerTest(unittest.TestCase):
    def test_writes_normal_board_starting_squares_for_both_directions(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            output = root / "decisions"
            output.mkdir()
            rows = ["." * 15] * 15
            rows[4] = ".......AL......"
            rows[5] = ".......S......."
            (root / "board.csv").write_text("".join(",".join(row) + "\n" for row in rows))
            dictionary = root / "words.txt"
            dictionary.write_text("AL\nAS\nLT\nST\nSX\n")
            subprocess.run(["build/qualification_worker", dictionary, "-", root, output],
                           input="board.csv TX\n", text=True, capture_output=True, check=True)
            decisions = read_decisions(output / "board.csv")

        self.assertEqual(decisions, {"across": Counter({(5, 7, "ST", True): 1, (5, 7, "SX", False): 1}),
                                     "down": Counter({(4, 8, "LT", True): 1})})


class PairedTimingTest(unittest.TestCase):
    def test_resample_whole_pairs_and_weight_stages_equally(self):
        # Original times vary within stages. Paired savings are constant.
        groups = [[Pair(x, x - saving) for x in range(100, 100 + count)]
                  for count, saving in [(2, -10), (3, 1), (4, 3)]]
        result = summarize(groups)
        self.assertEqual(result.saving, -2)
        self.assertEqual((result.low, result.high), (-2, -2))
        self.assertEqual(result.baseline, 101)
        self.assertEqual(result.production, 103)


if __name__ == "__main__":
    unittest.main()
