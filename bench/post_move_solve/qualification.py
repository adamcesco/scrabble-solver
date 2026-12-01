"""Qualify incremental preparation and restoration on every frozen held-out turn."""

import argparse
import csv
import io
import subprocess
import tempfile
from pathlib import Path

from bench.measurement_support.benchmark_inputs import ROOT, sha256
from bench.post_move_solve.inputs import materialize, worker_input
from bench.selective_anagram.timing import DICT_SHA256


def qualify_cases(worker, directory, cases, dictionary, cache):
    """Return the worker's CSV after every requested case passes in order."""
    result = subprocess.run([worker, dictionary, cache], input=worker_input(cases), cwd=directory,
                            text=True, stdout=subprocess.PIPE, check=True)
    names = [row["case"] for row in csv.DictReader(io.StringIO(result.stdout))]
    if names != [case["case"] for case in cases]:
        raise ValueError("qualification results differ from the requested case order")
    return result.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dictionary", required=True, type=Path)
    parser.add_argument("--cache", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path, help="per-case qualification CSV")
    args = parser.parse_args()
    if sha256(args.dictionary) != DICT_SHA256:
        raise ValueError("dictionary differs from the frozen reference")
    subprocess.run(["make", "build/post_move_qualification"], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        cases = materialize(directory)
        result = qualify_cases(ROOT / "build/post_move_qualification", directory, cases,
                               args.dictionary.resolve(), args.cache.resolve())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(result)
    print(f"Qualified {len(cases)} held-out turns in {args.output}")


if __name__ == "__main__":
    main()
