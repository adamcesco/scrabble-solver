"""Recorded moves and sampled racks consumed by the post-move benchmark."""
import csv
import tarfile
import tempfile
import unittest
from pathlib import Path

from bench.measurement_support.benchmark_inputs import sha256
from bench.post_move_solve.inputs import materialize, replay_turn
from bench.selective_anagram.qualification import REFERENCE_ARCHIVE


class RecordedTurnTest(unittest.TestCase):
    def test_preceding_blank_play_through_the_opening_is_decoded_for_the_next_player(self):
        events = [
            dict(rack="CAT", square="8G", play="CAT"),
            dict(rack="?E", square="H7", play="t.E"),
            dict(rack="WE", square="9H", play=".WE"),
        ]
        before, move, rack = replay_turn(events, 3)
        self.assertEqual(before[7], "......CAT......")
        self.assertEqual(sum(15 - row.count(".") for row in before), 3)
        self.assertEqual(move, ((6, 7, "T"), (8, 7, "E")))
        self.assertEqual(rack, "EW")

    def test_all_held_out_moves_reproduce_the_frozen_boards_in_order(self):
        with tarfile.open(REFERENCE_ARCHIVE) as archive:
            manifest = archive.extractfile("reference/cases.csv").read().decode().splitlines()
        expected = [row for row in csv.DictReader(manifest) if row["cohort"] == "held-out"]
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            cases = materialize(directory)
            self.assertEqual(len(cases), 96)
            openings = []
            for case, frozen in zip(cases, expected, strict=True):
                with self.subTest(case=case["case"]):
                    self.assertEqual(f"{case['game']}#{case['turn']}", frozen["case"])
                    for field in ("case", "stage", "rack", "across", "down"):
                        self.assertEqual(str(case[field]), frozen[field])
                    self.assertEqual(sha256(directory / case["after"]), frozen["board_sha256"])
                    with (directory / case["before"]).open() as stream:
                        board = list(csv.reader(stream))
                    if all(tile == "." for row in board for tile in row):
                        openings.append(case["case"])
                    for row, col, letter in case["move"]:
                        self.assertEqual(board[row][col], ".")
                        board[row][col] = letter
                    with (directory / case["after"]).open() as stream:
                        self.assertEqual(board, list(csv.reader(stream)))
            self.assertCountEqual(openings, ["data/one/one1282.csv#2",
                                            "data/traditional/traditional2042.csv#2",
                                            "data/traditional/traditional5554.csv#2"])


if __name__ == "__main__":
    unittest.main()
