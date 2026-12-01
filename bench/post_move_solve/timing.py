"""Measure and report post-move minus solve-only latency on the held-out turns."""

import argparse
import csv
import fcntl
import gzip
import os
import platform
import subprocess
import tempfile
from contextlib import contextmanager
from pathlib import Path
from statistics import fmean

from bench.measurement_support.benchmark_inputs import ROOT, sha256
from bench.measurement_support.paired_timings import DRAWS, SEED, Pair, summarize
from bench.measurement_support.revision_build import git
from bench.post_move_solve.inputs import GAMES, materialize, worker_input
from bench.post_move_solve.qualification import qualify_cases
from bench.selective_anagram.qualification import REFERENCE_ARCHIVE
from bench.selective_anagram.reference import CACHE, DICTIONARY
from bench.selective_anagram.timing import (DICT_SHA256, MANIFEST_SHA256, REPETITIONS, SHUFFLE_SEED,
                                           STAGES, paging, schedule, write_json)

FIELDS = ("case", "stage", "repetition", "first_mode", "post_move_ns", "solve_only_ns",
          "post_move_across", "post_move_down", "solve_only_across", "solve_only_down")
WARMUP_ROUNDS = 2


def scheduled_pairs(size):
    modes = {"A": "post-move", "B": "solve-only"}
    for index, repetition, order in schedule(size):
        yield index, repetition, tuple(modes[label] for label in order)


def analyze(cases, rows):
    samples = [[] for _ in cases]
    for (index, rep, order), row in zip(scheduled_pairs(len(cases)), rows, strict=True):
        case = cases[index]
        if (row["case"], row["stage"], int(row["repetition"]), row["first_mode"]) != (
                case["case"], case["stage"], rep, order[0]):
            raise ValueError(f"{case['case']}: expected repetition {rep} in {order} schedule")
        for mode in ("post_move", "solve_only"):
            if any(int(row[f"{mode}_{d}"]) != case[d] for d in ("across", "down")):
                raise ValueError(f"{case['case']}: {mode} directional counts differ from archive")
        pair = Pair(int(row["post_move_ns"]), int(row["solve_only_ns"]))
        if min(pair) <= 0:
            raise ValueError(f"{case['case']}: nonpositive elapsed time")
        samples[index].append(pair)

    turns = []
    groups = {stage: [] for stage in STAGES}
    for case, pairs in zip(cases, samples, strict=True):
        # The shared estimator subtracts its second column from its first.
        mean = Pair(fmean(p.baseline for p in pairs) / 1000, fmean(p.production for p in pairs) / 1000)
        groups[case["stage"]].append((case["case"], mean))
        turns.append(dict(case=case["case"], stage=case["stage"], pairs=len(pairs), post_move_us=mean.baseline,
                          solve_only_us=mean.production, difference_us=fmean(p.saving for p in pairs) / 1000))
    estimate = summarize([[mean for _, mean in sorted(stage)] for stage in groups.values()])
    summary = dict(games=len(turns), pairs=sum(len(pairs) for pairs in samples), post_move_us=estimate.baseline,
                   solve_only_us=estimate.production, difference_us=estimate.saving,
                   low95_us=estimate.low, high95_us=estimate.high)
    return turns, summary


def build_workers(directory, revision):
    # An archive supplies both worker builds with exactly the committed solver,
    # instrumentation, and Makefile, without any pre-existing build products.
    archive = directory / "source.tar"
    subprocess.run(["git", "archive", "-o", archive, revision, "Makefile", "include", "src",
                    "bench/post_move_solve"], cwd=ROOT, check=True)
    subprocess.run(["tar", "-xf", archive, "-C", directory], check=True)
    targets = ["build/post_move_qualification", "build/post_move_timing_worker"]
    command = ["make", "-j2", "CXX=clang++", "CXXFLAGS=-std=c++17 -O2 -march=x86-64 -DNDEBUG -Iinclude", *targets]
    subprocess.run(command, cwd=directory, check=True)
    return dict(command=command, compiler=subprocess.check_output(["clang++", "--version"], text=True),
                revision=revision, binary_sha256={target: sha256(directory / target) for target in targets})


@contextmanager
def timing_worker(worker, dictionary, cache, directory, cases, cpu):
    command = ["taskset", "-c", str(cpu), worker, dictionary, cache]
    with subprocess.Popen(command, cwd=directory, text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        try:
            process.stdin.write(worker_input(cases))
            process.stdin.flush()
            if process.stdout.readline().split() != ["ready", str(len(cases))]:
                raise ValueError("worker failed to prepare every held-out case")
            if os.sched_getaffinity(process.pid) != {cpu}:
                raise ValueError(f"timing worker requires affinity to logical CPU {cpu}")
            yield process
            process.stdin.close()
            if code := process.wait():
                raise RuntimeError(f"timing worker exited with {code}")
        finally:
            if process.poll() is None:
                process.kill()


def solve(process, index, mode, case):
    process.stdin.write(f"{index} {mode}\n")
    process.stdin.flush()
    fields = process.stdout.readline().split()
    if len(fields) != 4:
        raise ValueError(f"{case['case']}: incomplete worker response for {mode}: {fields}")
    seen, ns, across, down = map(int, fields)
    if (seen, across, down) != (index, case["across"], case["down"]) or ns <= 0:
        raise ValueError(f"{case['case']}: invalid timing or directional counts for {mode}: {fields}")
    return ns, across, down


def measure_blocks(process, cases, output):
    workers = {"worker": process}
    preflight = [paging(workers)]
    for _ in range(100):
        for index, case in enumerate(cases):
            for mode in ("post-move", "solve-only"):
                solve(process, index, mode, case)
        preflight.append(paging(workers))
        faults = [sample["worker_major_faults"] for sample in preflight[-3:]]
        if len(faults) == 3 and len(set(faults)) == 1:
            break
    else:
        raise RuntimeError("could not sustain two preflight sweeps without a major page fault")

    with gzip.open(output, "wt", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(FIELDS)
        before = paging(workers)
        for index, rep, order in scheduled_pairs(len(cases)):
            case = cases[index]
            for _ in range(WARMUP_ROUNDS):
                for mode in order:
                    solve(process, index, mode, case)
            measured = {mode: solve(process, index, mode, case) for mode in order}
            a, b = measured["post-move"], measured["solve-only"]
            writer.writerow([case["case"], case["stage"], rep, order[0], a[0], b[0], *a[1:], *b[1:]])
        after = paging(workers)
    return dict(preflight=preflight, before_blocks=before, after_blocks=after)


def measure(data, output, directory, cases, cpu):
    # The coordinator and archives are read from this checkout. The workers are
    # built from the same committed tree in a clean temporary build directory.
    revision = git("rev-parse", "HEAD")
    subprocess.run(["git", "diff", "--quiet", revision, "--", "bench", "Makefile", "src", "include"],
                   cwd=ROOT, check=True)
    dictionary, cache = data / DICTIONARY, data / CACHE
    if sha256(dictionary) != DICT_SHA256:
        raise ValueError("dictionary digest differs from archive")
    output.mkdir(parents=True, exist_ok=False)
    build = build_workers(directory, revision)
    model = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                 if line.startswith("model name"))
    manifest = dict(build=build, cpu_model=model, worker_cpu=cpu, coordinator_cpu_affinity=sorted(os.sched_getaffinity(0)),
                    kernel=platform.release(), python=platform.python_version(), games_sha256=sha256(GAMES),
                    reference_sha256=sha256(REFERENCE_ARCHIVE), cases_sha256=MANIFEST_SHA256, dictionary_sha256=DICT_SHA256,
                    shuffle_seed=SHUFFLE_SEED, repetitions=REPETITIONS, warmup_rounds=WARMUP_ROUNDS,
                    bootstrap_seed=SEED, bootstrap_draws=DRAWS)
    with open("/tmp/selective-anagram-full-run.lock", "a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        print("Fingerprinting the cache", flush=True)
        manifest["cache_sha256"] = sha256(cache)
        manifest["cache_bytes"] = cache.stat().st_size
        print(f"Qualifying {len(cases)} turns", flush=True)
        evidence = qualify_cases(directory / "build/post_move_qualification", directory, cases, dictionary, cache)
        (output / "qualification.csv").write_text(evidence)
        print(f"Preparing timing worker on CPU {cpu}", flush=True)
        with timing_worker(directory / "build/post_move_timing_worker", dictionary, cache, directory, cases, cpu) as worker:
            print("Running preflight and paired schedule", flush=True)
            manifest["paging"] = measure_blocks(worker, cases, output / "pairs.csv.gz")
    write_json(output / "manifest.json", manifest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    run = commands.add_parser("measure", help="build both workers, qualify all turns, and measure every pair")
    run.add_argument("data", type=Path, help="directory containing the reference dictionary and cache")
    run.add_argument("output", type=Path, help="new results directory")
    run.add_argument("--cpu", type=int, default=2, help="logical CPU for both timed modes")
    report = commands.add_parser("report", help="validate archived pairs and regenerate turns.csv and summary.json")
    report.add_argument("output", type=Path, help="existing results directory containing pairs.csv.gz")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        cases = materialize(directory)
        if len({case["game"] for case in cases}) != len(cases):
            raise ValueError("game-level estimate requires one sampled turn per game")
        if args.command == "measure":
            measure(args.data.resolve(), args.output, directory, cases, args.cpu)
        with gzip.open(args.output / "pairs.csv.gz", "rt", newline="") as stream:
            turns, summary = analyze(cases, csv.DictReader(stream))
        with (args.output / "turns.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=turns[0], lineterminator="\n")
            writer.writeheader()
            writer.writerows(turns)
        write_json(args.output / "summary.json", summary)
        print((args.output / "summary.json").read_text(), end="")


if __name__ == "__main__":
    main()
