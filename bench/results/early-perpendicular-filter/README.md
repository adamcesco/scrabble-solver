# Early perpendicular-check filter

The filter at `a9f9007` saved **137.58 µs per prepared solve** against its parent, `6f81437`, on the 96 held-out boards. The game-level paired 95% interval was **126.17–149.17 µs**. Mean time fell from 372.44 µs to 234.86 µs, a **36.9% reduction**. [Full-precision estimate](timing/summary.json)

For each row in each board view, the solver marks empty squares where no rack letter can form a legal perpendicular word. It skips windows spanning a marked square before the fixed-pattern lookup. For the remaining windows it reuses the allowed letters already computed for each crossing. [Solver](../../../src/solver.cpp)

| Stage | Boards | Control (µs) | Filter (µs) | Paired saving (µs) |
| --- | ---: | ---: | ---: | ---: |
| Early | 32 | 270.49 | 211.08 | 59.41 |
| Middle | 32 | 430.77 | 271.26 | 159.51 |
| Late | 32 | 416.06 | 222.24 | 193.82 |

Each board contributed 40 paired measurements, 20 in each run order. The timer covered the production `count_moves` call, including rack subsets and the new per-row perpendicular checks. Both workers had already loaded the dictionary and cache and prepared the boards. The interval resamples games within each stage over 20,000 bootstrap draws. [Raw paired blocks](timing/blocks.csv.gz) · [Timing protocol](../../selective_anagram/timing.py) · [Interval calculation](../../measurement_support/paired_timings.py)

Both revisions used Clang 18.1.3 at `-O2 -march=x86-64` on logical CPU 2 of an i7-6700K under WSL2. Each worker completed the measured blocks with zero additional major page faults. The system-wide swap counters increased during those blocks. [Builds, input hashes and paging counters](timing/manifest.json)

## Correctness

`make test` passed. The release solver matched both directional counts on all 126 reference boards, totaling 27,669 across and 26,764 down. The trace used the same blocked-square mask and enumerated matching candidates in blocked windows to record their rejections. All 54,433 acceptances and 247,752 rejections matched the frozen reference, including multiplicities. Every solve restored both board views. [Release counts](release-counts.csv) · [Per-direction trace and restoration checks](qualification/cases.csv) · [Qualification build and reference](qualification/provenance.json)

The untimed release check supplied all 126 board and rack pairs from the archived `cases.csv` to the same release worker used for timing, comparing each response with the archived across and down counts. [Release worker](../../selective_anagram/timing.cpp)

## Repeat the trace qualification and timing

Run from the repository root with the full dictionary and v3 cache under `data/`.

```sh
work=$(mktemp -d)
make test
python3 -m bench.selective_anagram.qualification data "$work/decisions" --production a9f9007
tar -xzf bench/results/selective-anagram/reference.tar.gz -C "$work"
taskset -c 6 python3 -m bench.selective_anagram.timing measure \
    data "$work/reference" "$work/timing" --baseline 6f81437 --production a9f9007 --cpu 2
```
