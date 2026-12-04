# Compare prepared solves against Macondo

The driver checks Macondo's placements against the frozen reference on 126 boards, then times both engines on the same 96 held-out boards and racks. It checks the local solver's across and down counts on every timed solve. Both engines prepare their positions before timing. [Comparison driver](compare.py) · [Macondo adapter](macondo_worker.go)

## Run the comparison

From the repository root, prepare the reference boards, Macondo worker and dictionary graph once. Use Linux, Go 1.26.1, Clang, Python 3.10+, the full local `data/` directory with its v3 cache, and the Wolges `buildlex` binary from revision `f798ce4` on your path. [Wolges binaries](https://github.com/andy-k/wolges/releases/tag/main-f798ce4d5ef495b080f5b85f3db119b9be75dde0) · [Pinned Macondo revision](https://github.com/domino14/macondo/commit/906eee3a99874f3e8913ca4471674606c6976b77) · [Local benchmark guide](../README.md)

```sh
repo=$PWD
work=$(mktemp -d)
git clone -q https://github.com/domino14/macondo "$work/macondo"
git -C "$work/macondo" checkout -q 906eee3a99874f3e8913ca4471674606c6976b77
tar -xzf bench/fixtures/selective-anagram/reference.tar.gz -C "$work"
buildlex --tiles english kwg data/dictionaries/sample_dictionary.txt "$work/solver.kwg"
(cd "$work/macondo" && go build -o "$work/macondo-worker" "$repo/bench/macondo/macondo_worker.go")
```

For each comparison, run the following block from the repository root in the same shell. Set `revision` to the local commit to build. Use `HEAD` for your latest commit or `0845893` to reproduce the archived run. Choose two available logical CPUs for the workers (2 here) and the coordinator (6). Each run writes its build record, raw samples and summary to a fresh directory.

```sh
revision=HEAD
run=$(mktemp -d "$work/run.XXXXXXXX")
python3 - "$run" "$revision" <<'PYBUILD'
import json
import sys
from pathlib import Path
from bench.measurement_support.revision_build import build_worker

run = Path(sys.argv[1])
build = build_worker(run / "local", sys.argv[2], "timing")
(run / "local-build.json").write_text(json.dumps(build, indent=2) + "\n")
PYBUILD
MACONDO_DATA="$work/macondo/data" SOLVER_KWG="$work/solver.kwg" GOMAXPROCS=1 \
    taskset -c 6 python3 -m bench.macondo.compare \
    "$work/reference" data "$run/local/worker" "$work/macondo-worker" "$run/results" --cpu 2
```

The summary reports both mean solve times in microseconds. A positive `difference_us` means Macondo was faster, and a negative value means the local solver was faster. The paired 95% interval uses the same sign convention.

[Archived comparison at local solver revision `0845893`](https://github.com/adamcesco/scrabble-solver/tree/8fe593984411c854d28d785ad0a06787a9e39d1f/bench/results/macondo-comparison)
