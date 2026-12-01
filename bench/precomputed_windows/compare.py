"""Time a fixed batch of distinct racks per board against the precomputation baseline."""

import argparse
import csv
import gzip
import json
import os
import platform
import subprocess
import tempfile
from pathlib import Path
from statistics import fmean

from bench.measurement_support.benchmark_inputs import ROOT, sha256
from bench.measurement_support.revision_build import build_worker
from bench.selective_anagram.qualification import REFERENCE_ARCHIVE
from bench.selective_anagram.reference import CACHE, DICTIONARY
from bench.selective_anagram.timing import DICT_SHA256, held_out

BASELINE = "8dfbc536dc68c7ab724651c86c44b76fd04d11cb"
DRIVER = Path(__file__).with_name("worker.cpp")


def write_csv(path, fields, rows):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "wt", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(fields.split())
        writer.writerows(rows)


def verify_counts(board, rack, expected, actual, observation):
    differences = [f"{direction} expected {a}, got {b}"
                   for direction, a, b in zip(("across", "down"), expected, actual) if a != b]
    if differences:
        raise ValueError(f"{board} rack {rack}, {observation}: " + ", ".join(differences))


def measure_worker(worker, data, inputs, cases, racks, cpu, repetitions):
    request = [f"{len(racks)} {len(cases)} {repetitions}", *racks, *(c["board"] for c in cases)]
    output = subprocess.check_output(
        ["taskset", "-c", str(cpu), worker, data / DICTIONARY, data / CACHE],
        cwd=inputs, input="\n".join(request) + "\n", text=True,
    )
    expected = ((i, rep) for i in range(len(cases)) for rep in range(repetitions + 1))
    counts, batches = {}, []
    for (i, rep), line in zip(expected, output.splitlines(), strict=True):
        board, sample, ns, faults, *values = map(int, line.split())
        if (board, sample) != (i, rep) or len(values) != 2 * len(racks) or ns <= 0:
            raise ValueError(f"bad observation for board {i}, repetition {rep}")
        for rack, across, down in zip(racks, values[::2], values[1::2], strict=True):
            key = cases[i]["case"], rack
            observed = across, down
            previous = counts.setdefault(key, observed)
            if observed != previous:
                verify_counts(*key, previous, observed, f"repetition {rep}")
        if rep:
            batches.append((cases[i]["case"], rep, ns, faults))
    return counts, batches


def compare(data, destination, production, cpu, repetitions):
    if cpu not in os.sched_getaffinity(0) or repetitions < 1:
        raise ValueError("choose an available CPU and at least one repetition")
    if sha256(data / DICTIONARY) != DICT_SHA256:
        raise ValueError("dictionary differs from the frozen reference")
    destination.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory() as directory:
        temp = Path(directory)
        subprocess.run(["tar", "-xf", REFERENCE_ARCHIVE, "-C", temp], check=True)
        cases = held_out(temp / "reference")
        inputs = temp / "reference/inputs"
        for case in cases:
            if sha256(inputs / case["board"]) != case["board_sha256"]:
                raise ValueError(f"board digest differs for {case['case']}")
        racks = sorted({case["rack"] for case in cases})
        if len(racks) != 95:
            raise ValueError(f"expected 95 distinct racks, got {len(racks)}")
        builds, counts, batches = {}, {}, {}
        for label, revision in (("baseline", BASELINE), ("prepared", production)):
            target = temp / label
            flags = ["-DBASELINE_SOLVER"] if label == "baseline" else []
            builds[label] = build_worker(target, revision, "rack-batch", shared_driver=DRIVER, extra_flags=flags)
            print(f"Running {label} {builds[label]['revision'][:12]} on CPU {cpu}", flush=True)
            counts[label], batches[label] = measure_worker(target / "worker", data, inputs, cases, racks, cpu, repetitions)

    timings, comparisons, mismatches = [], [], []
    for case in cases:
        name = case["case"]
        row = [name, case["board"], case["stage"], len(racks)]
        for label in builds:
            mean_ns = fmean(ns for board, _, ns, _ in batches[label] if board == name)
            row.extend((f"{mean_ns / 1e6:.6f}", f"{mean_ns / len(racks) / 1e3:.6f}"))
        timings.append(row)
        for rack in racks:
            baseline = counts["baseline"][name, rack]
            prepared = counts["prepared"][name, rack]
            comparisons.append((name, rack, *baseline, *prepared))
            for direction, a, b in zip(("across", "down"), baseline, prepared):
                if a != b:
                    mismatches.append((name, rack, direction, a, b))
        verify_counts(name, case["rack"], (int(case["across"]), int(case["down"])),
                      counts["baseline"][name, case["rack"]], "baseline compared with archive")

    write_csv(destination / "per-board.csv",
              "case board stage racks baseline_total_ms baseline_mean_us_per_rack prepared_total_ms prepared_mean_us_per_rack",
              timings)
    write_csv(destination / "counts.csv.gz", "case rack baseline_across baseline_down prepared_across prepared_down", comparisons)
    write_csv(destination / "mismatches.csv", "case rack direction baseline prepared", mismatches)
    write_csv(destination / "batches.csv", "revision case repetition elapsed_ns major_faults",
              ((label, *batch) for label in builds for batch in batches[label]))
    manifest = dict(builds=builds, order=list(builds), racks=racks, boards=len(cases), pairs=len(comparisons),
                    directional_mismatches=len(mismatches), cpu=cpu, warmup_batches=1, measured_batches=repetitions,
                    compiler=subprocess.check_output(["clang++", "--version"], text=True).splitlines()[0],
                    cpu_model=next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
                                   if line.startswith("model name")), kernel=platform.release(),
                    dictionary_sha256=DICT_SHA256, archive_sha256=sha256(REFERENCE_ARCHIVE))
    (destination / "run.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"{len(timings)} boards, {len(comparisons)} pairs, {len(mismatches)} directional mismatches")
    return not mismatches


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path)
    parser.add_argument("destination", type=Path, help="new results directory")
    parser.add_argument("--production", default="HEAD")
    parser.add_argument("--cpu", type=int, default=min(os.sched_getaffinity(0)))
    parser.add_argument("--repetitions", type=int, default=5, help="measured 95-rack batches per board")
    args = parser.parse_args()
    raise SystemExit(0 if compare(args.data.resolve(), args.destination, args.production, args.cpu, args.repetitions) else 1)
