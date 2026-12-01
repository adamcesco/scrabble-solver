"""Recover the pre-move board, preceding move, and sampled rack from recorded games."""

import csv
import subprocess
import tempfile
from pathlib import Path

from bench.corpus.replay_game import SIZE, place, write_board_csv
from bench.measurement_support.benchmark_inputs import ROOT, sha256
from bench.selective_anagram.qualification import REFERENCE_ARCHIVE
from bench.selective_anagram.timing import held_out

GAMES = ROOT / "bench/fixtures/mass/games.tar.gz"


def replay_turn(events, turn):
    """Replay up to the one-based sampled turn, including events with a rack blank."""
    if not 2 <= turn <= len(events):
        raise ValueError(f"turn {turn} must follow a recorded move")
    board = {}
    for event in events[:turn - 2]:
        place(board, event)
    before = ["".join(board.get((r, c), ".").upper() for c in range(SIZE)) for r in range(SIZE)]
    placed = place(board, events[turn - 2])
    move = tuple((r, c, letter.upper()) for (r, c), letter in placed.items())
    return before, move, "".join(sorted(events[turn - 1]["rack"]))


def materialize(directory):
    """Write solver board CSVs and return cases in frozen schedule order.

    Each record names its before and archived after CSV relative to directory.
    Each move lists (zero-based row, column, assigned uppercase letter) triples.
    """
    directory = Path(directory)
    (directory / "before").mkdir(parents=True, exist_ok=True)
    subprocess.run(["tar", "-xf", REFERENCE_ARCHIVE, "-C", directory,
                    "reference/cases.csv", "reference/inputs/held-out"], check=True)
    frozen = held_out(directory / "reference")
    records = []
    with tempfile.TemporaryDirectory() as temporary:
        games = [case["case"].rsplit("#", 1)[0] for case in frozen]
        subprocess.run(["tar", "-xf", GAMES, "-C", temporary, *games], check=True)
        for case in frozen:
            game, number = case["case"].rsplit("#", 1)
            turn = int(number)
            with (Path(temporary) / game).open(newline="") as stream:
                before, move, rack = replay_turn(list(csv.DictReader(stream)), turn)
            if rack != case["rack"]:
                raise ValueError(f"{case['case']}: sampled rack differs from archive")
            after_path = f"reference/inputs/{case['board']}"
            if sha256(directory / after_path) != case["board_sha256"]:
                raise ValueError(f"{case['case']}: board digest differs from archive")
            applied = [list(row) for row in before]
            for row, col, letter in move:
                applied[row][col] = letter
            with (directory / after_path).open(newline="") as stream:
                if applied != list(csv.reader(stream)):
                    raise ValueError(f"{case['case']}: preceding move does not reproduce archived board")
            before_path = f"before/{Path(case['board']).name}"
            write_board_csv(directory / before_path, before)
            records.append(dict(case=case["case"], game=game, turn=turn, stage=case["stage"],
                                rack=rack, across=int(case["across"]), down=int(case["down"]),
                                before=before_path, after=after_path, move=move))
    return records


def worker_input(cases):
    """Encode the case count and records for the qualification and timing workers."""
    lines = [str(len(cases))]
    for case in cases:
        fields = [case["case"], case["before"], case["after"], case["rack"] or "-",
                  case["across"], case["down"], len(case["move"])]
        for row, col, letter in case["move"]:
            fields.extend([row, col, letter])
        lines.append(" ".join(map(str, fields)))
    return "\n".join(lines) + "\n"
