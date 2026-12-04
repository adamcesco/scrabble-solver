"""Check every placement, then time the two exhaustive generators on prepared boards."""
import argparse
import csv
import fcntl
import gzip
import hashlib
import json
import os
from collections import Counter, defaultdict
from contextlib import ExitStack
from pathlib import Path
from statistics import fmean
import subprocess

from bench.measurement_support.benchmark_inputs import sha256
from bench.measurement_support.paired_timings import Pair, summarize
from bench.selective_anagram.timing import (
    DICT_SHA256, DICTIONARY, STAGES, held_out, paging, prepared_worker, schedule, solve,
)


def placements(reference, case):
    with (reference / "inputs" / case["board"]).open() as stream:
        grid = list(csv.reader(stream))
    with (reference / "decisions" / case["board"]).open() as stream:
        for d in csv.DictReader(stream):
            if d["accepted"] != "1":
                continue
            down = d["direction"] == "down"
            squares = []
            for i, letter in enumerate(d["word"]):
                r = int(d["row"]) + i * down
                c = int(d["column"]) + i * (not down)
                if grid[r][c] == ".":
                    squares.append(f"{r},{c},{letter}")
                elif grid[r][c] != letter:
                    raise ValueError(f"word disagrees with board: {d}")
            yield "/".join(squares)


def verify(args):
    with (args.reference / "cases.csv").open() as stream:
        cases = list(csv.DictReader(stream))
    request = str(len(cases)) + "\n"
    expected = []
    unique = {}
    for case in cases:
        path = case["board"]
        if sha256(args.reference / "inputs" / path) != case["board_sha256"]:
            raise ValueError(f"wrong board: {path}")
        moves = list(placements(args.reference, case))
        if len(moves) != int(case["across"]) + int(case["down"]):
            raise ValueError(f"directional count mismatch: {path}")
        distinct = set(moves)
        unique[path] = len(distinct)
        expected.extend(f"{path}\t{s}" for s in distinct)
        request += f"{path} {case['rack']}\n"
    result = subprocess.run([args.macondo], cwd=args.reference / "inputs", input=request,
                            capture_output=True, text=True, env=dict(os.environ, VERIFY_PLAYS="1"))
    if result.returncode:
        raise RuntimeError(result.stderr)
    normalized = sorted(expected)
    actual = sorted(result.stdout.splitlines())
    if actual != normalized:
        raise ValueError(f"Macondo differs from local accepted placements: "
                         f"{sum((Counter(actual) - Counter(normalized)).values())} extra, "
                         f"{sum((Counter(normalized) - Counter(actual)).values())} missing")
    digest = hashlib.sha256(("\n".join(normalized) + "\n").encode()).hexdigest()
    return unique, dict(boards=len(cases), unique=len(expected), normalized_sha256=digest,
                        across=sum(int(c["across"]) for c in cases),
                        down=sum(int(c["down"]) for c in cases))


def measure(args, unique):
    cases = held_out(args.reference)
    adapted = [dict(c, across=str(unique[c["board"]]), down="0") for c in cases]
    samples = defaultdict(list)
    with ExitStack() as stack:
        lock = stack.enter_context(open("/tmp/selective-anagram-full-run.lock", "a"))
        fcntl.flock(lock, fcntl.LOCK_EX)
        workers = {
            k: stack.enter_context(prepared_worker(exe, args.cpu, args.data, args.reference, cases))
            for k, exe in [("local", args.local), ("macondo", args.macondo)]
        }
        def run(name, i):
            case = cases[i] if name == "local" else adapted[i]
            return solve(workers[name], i, case)[0]

        clean = 0
        for sweep in range(100):
            before = paging(workers)
            for i in range(len(cases)):
                for name in workers:
                    run(name, i)
            after = paging(workers)
            clean = clean + 1 if all(before[k] == after[k] for k in after if "major" in k) else 0
            if clean == 2:
                break
        else:
            raise RuntimeError("workers could not warm without major faults")
        before = paging(workers)
        with gzip.open(args.output / "blocks.csv.gz", "wt") as stream:
            rows = csv.writer(stream)
            rows.writerow(["case", "stage", "repetition", "order", "local_ns", "macondo_ns"])
            for i, rep, order in schedule(len(cases)):
                names = ["local", "macondo"] if order == "AB" else ["macondo", "local"]
                for _ in range(2):
                    for name in names:
                        run(name, i)
                t = {name: run(name, i) for name in names}
                rows.writerow([cases[i]["case"], cases[i]["stage"], rep, order, t["local"], t["macondo"]])
                samples[(cases[i]["stage"], i)].append(Pair(t["local"] / 1000, t["macondo"] / 1000))
        after = paging(workers)
    by_stage = defaultdict(list)
    for (stage, i), pairs in samples.items():
        by_stage[stage].append(Pair(fmean(p.baseline for p in pairs), fmean(p.production for p in pairs)))
    est = summarize([by_stage[s] for s in STAGES])
    return dict(held_out_games=len(cases), pairs=sum(map(len, samples.values())),
                local_us=est.baseline, macondo_us=est.production, difference_us=est.saving,
                paired_95_us=[est.low, est.high], paging_before=before, paging_after=after)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ["reference", "data", "local", "macondo", "output"]:
        p.add_argument(key, type=lambda s: Path(s).resolve())
    p.add_argument("--cpu", type=int, required=True)
    args = p.parse_args()
    args.output.mkdir(exist_ok=False)
    if sha256(args.data / DICTIONARY) != DICT_SHA256:
        raise ValueError("dictionary differs from the reference")
    unique, exact = verify(args)
    measurements = measure(args, unique)
    kwg = Path(os.environ["SOLVER_KWG"])
    results = dict(qualification=exact, timings=measurements, cpu=args.cpu,
                   lexicon_sha256=DICT_SHA256, kwg_bytes=kwg.stat().st_size, kwg_sha256=sha256(kwg),
                   cpp_binary_sha256=sha256(args.local), go_binary_sha256=sha256(args.macondo))
    (args.output / "summary.json").write_text(json.dumps(results, indent=2) + "\n")
    print(json.dumps(results, indent=2), flush=True)


if __name__ == "__main__":
    main()
