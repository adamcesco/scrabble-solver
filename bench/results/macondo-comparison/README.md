# Compare prepared solves against Macondo

The driver checks Macondo's placements against the frozen reference on 126 boards, then times both engines on the same 96 held-out boards and racks. It checks the local solver's across and down counts on every timed solve. Both engines prepare their positions before timing. [Comparison driver](compare.py) · [Macondo adapter](macondo_worker.go)

## Run the comparison

From the repository root, prepare the reference boards, Macondo worker and dictionary graph once. Use Linux, Go 1.26.1, Clang, Python 3.10+, the full local `data/` directory with its v3 cache, and the Wolges `buildlex` binary from revision `f798ce4` on your path. [Wolges binaries](https://github.com/andy-k/wolges/releases/tag/main-f798ce4d5ef495b080f5b85f3db119b9be75dde0) · [Pinned Macondo revision](https://github.com/domino14/macondo/commit/906eee3a99874f3e8913ca4471674606c6976b77) · [Local benchmark guide](../../README.md)

```sh
repo=$PWD
work=$(mktemp -d)
research="$repo/bench/results/macondo-comparison"
git clone -q https://github.com/domino14/macondo "$work/macondo"
git -C "$work/macondo" checkout -q 906eee3a99874f3e8913ca4471674606c6976b77
tar -xzf bench/results/selective-anagram/reference.tar.gz -C "$work"
buildlex --tiles english kwg data/dictionaries/sample_dictionary.txt "$work/solver.kwg"
(cd "$work/macondo" && go build -o "$work/macondo-worker" "$research/macondo_worker.go")
```

For each comparison, run the following block from the repository root in the same shell. Set `revision` to the local commit to build. Use `HEAD` for your latest commit or `0845893` for the historical comparison below. Choose two available logical CPUs for the workers (2 here) and the coordinator (6). Each run writes its build record, raw samples and summary to a fresh directory.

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
    PYTHONPATH="$repo" taskset -c 6 python3 "$research/compare.py" \
    "$work/reference" data "$run/local/worker" "$work/macondo-worker" "$run/results" --cpu 2
```

The summary reports both mean solve times in microseconds. A positive `difference_us` means Macondo was faster, and a negative value means the local solver was faster. The paired 95% interval uses the same sign convention.

## Archived comparison

**Macondo took 146.3 µs per prepared position and local revision `0845893` took 261.8 µs** when both exhaustively counted tile plays on the same 96 held-out boards. Macondo used its ordinary GADDAG traversal with a count-only recorder. The two engines agreed on every one of the **53,843 distinct placements** in the larger 126-board correctness corpus. On this dictionary the serialized Macondo graph occupies **3.42 MB** and the local pattern cache **13.64 GB**. These file sizes measure two different ways of indexing the same 191,852 words. [Paired results and placement digest](summary.json) · [Local cache identity](../single-solver/cache/provenance.json) · [Comparison driver](compare.py)

## How the engines generated moves at the benchmarked revisions

| Work | Macondo's exhaustive generator | This solver at `0845893` |
| --- | --- | --- |
| Find somewhere to play | Starts at directional **anchors**. An occupied tile at the end of a run can anchor an extension. An empty square alongside a run can anchor a parallel play. | Visits complete, connected horizontal spans in both board views. Looks up each span by its length, occupied positions and fixed letters. |
| Find letters that fit | Walks a compact **GADDAG** word graph out from each anchor. On an occupied square it follows the existing letter. On an empty square it considers outgoing letters allowed by the rack and the perpendicular word. A dead end discards every word below that point. | Looks up matching groups by the sorted letters needed from the rack. It can probe a selective hash index or search sorted groups. After the first matching group, it intersects the rack with perpendicular checks and tests the candidate words where necessary. |
| Count a result | Carries the main score and crossing scores through traversal. Each legal placement reaches a recorder. The default recorder constructs a scored move. | If every remaining gap allows every rack letter, it adds the size of the entire group. It can count many words without fetching any of their spellings. |
| Prepare a position | Keeps directional anchors and per-square cross-sets and cross-scores. It can update the affected parts after a move. | Prepares both board views and identifies contiguous runs. A query uses their prefix and suffix IDs to look up the allowed letters. The rack-dependent work occurs inside the solve. |

Sources for the two paths are [Macondo's anchor rules](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/board/board.go#L697-L770), [graph traversal and scoring](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/movegen/movegen.go#L546-L777), [move recording](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/movegen/play_recorder.go#L19-L49), [cross-set updates](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/cross_set/cross_set.go#L102-L130), the [local window enumerator](../../../include/row_windows.h#L17), [group index](../../../include/word_pattern_table.h#L85), [count loop](../../../src/solver.cpp#L60) and [perpendicular lookup](../../../src/perpendicular_checks.cpp#L79).

For example, a GADDAG can represent `CARE` around its R as `R A C`, a separator, then `E`. This lets the search consume an R on the board, extend left through A and C, then return to the anchor and extend right to E. If no legal A or other outgoing letter fits the left square, the search abandons that branch immediately. The local index spends storage to answer a different question in one lookup, such as “which words fit `.AR.` with the rack subset CE?” It builds groups for each admissible choice of fixed positions in each dictionary word. This trade explains the index-size difference. The paired timing measures the combined effect of both implementations, including indexing, traversal and recording. [Gordon's original algorithm](https://users.cs.northwestern.edu/~robby/uc-courses/22001-2008-winter/faster-scrabble-gordon.pdf) · [Macondo's separator traversal](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/movegen/movegen.go#L717-L777) · [Local index construction](../../../src/word_pattern_table.cpp#L57)

## Historical paired timings at `0845893`

| Prepared mean, µs per solve | Local directional counter | Macondo count-only recorder |
| --- | ---: | ---: |
| Early, 32 games | 202.75 | 153.89 |
| Middle, 32 games | 296.48 | 165.89 |
| Late, 32 games | 286.23 | 119.16 |
| **All 96** | **261.82** | **146.31** |

The paired difference was **115.51 µs** per position, with a game-level 95% interval of **104.10–126.46 µs**. That gives Macondo **1.79×** the throughput on this workload. It took less time on 91 of the 96 boards when averaged per board. Each game contributed 40 paired blocks with balanced run order. Both workers used logical CPU 2 of an i7-6700K under WSL2. C++ used Clang 18.1.3 with portable x86-64 and `-O2`. Go used 1.26.1 with `GOMAXPROCS=1`. Both workers completed the measured blocks without a major page fault. [Raw paired observations](blocks.csv.gz) · [Summary and paging](summary.json) · [C++ build](local-build.json) · [Timing schedule](../../selective_anagram/timing.py#L39) · [Paired interval](../../measurement_support/paired_timings.py)

- **Timed work.** Each solve received a prepared board and rack. Macondo's plain `GenAll(rack, false)` exhaustively visited placements and computed scores. A small recorder incremented a counter for each tile play. Both sides excluded file I/O, board preparation, sorting and move materialization. Macondo's shadow search, WordMap, exchanges and equity calculations were outside this experiment. The local worker timed the production `count_moves` call, including rack-subset construction. [Macondo adapter](macondo_worker.go) · [Local worker](../../selective_anagram/timing.cpp#L34)
- **What counted as a move.** The benchmark uses post-opening boards and A–Z racks. The local counts summed to 27,669 across plus 26,764 down. On 590 occasions a single placement made a word in both directions. For instance, putting R on I9 on the first development board made OR across and ER down. In a separate untimed pass, we compared every newly placed letter and its coordinates per board using Macondo's full recorder and the independent local decision archive. Both produced the same sorted list of 53,843 placements, including multiplicities on the Macondo side. The local API still returns both directional counts. [Placement verification](compare.py) · [Frozen decisions and inputs](../selective-anagram/reference.tar.gz) · [Local counting definitions](../../../GLOSSARY.md#L23)
- **Memory and startup.** Wolges built a 3,423,868-byte Kurnia Word Graph (KWG), an array of 855,967 32-bit records containing the DAWG and GADDAG from the local word list. The comparable local v3 file is 13,639,098,672 bytes. Total process RSS also includes the board, cross-set data and runtime allocations. In a separate recorded run, loading the existing local cache took 66.75 s at revision `cd06293`. This comparison measured prepared latency only. [Graph size and hash](summary.json) · [Packed node format](https://github.com/domino14/word-golib/blob/v0.3.0/kwg/kwg.go#L14-L35) · [Graph builder](https://github.com/andy-k/wolges/releases/tag/main-f798ce4d5ef495b080f5b85f3db119b9be75dde0) · [Local load measurement](../single-solver/cache/observations.csv)

## Design observations from the historical comparison

**A packed graph is the larger architectural opportunity.** If startup time or memory limits where this solver can run, prototype a C++ count-only traversal over the same KWG. The disk footprint and the verified placement match make this a concrete candidate. Keep the existing bulk count as the baseline. Measure peak RSS, cold load plus first answer, board preparation and warm solve separately. A replacement also needs to return both directional counts for double crossings and account for the frozen *rejected* candidate decisions in qualification. Matching legal placements alone covers only the release result. The repo already has an explicit decision to maintain one production solver. [Local API](../../../include/solver.h#L6) · [Qualification contract](../../selective_anagram/QUALIFICATION.md) · [Placement evidence](summary.json)

**Macondo's other fast paths answer different questions.** A simulation often needs just the best move. Its “shadow” search orders anchors by an upper bound on equity, which includes the value of the tiles left on the rack, and can stop once the remaining anchors cannot beat the winner. Selected searches use WordMap, an anagram index, and intersect shifted per-letter column masks to test several starts together. Related rollouts can also reuse prior winners and unchanged rows. Macondo's maintainers measured 2,146 to 4,922 rollouts/s on one thread after a combination of such changes. Discarding a low-scoring legal play would give the wrong answer for the local counter. The transferable WordMap idea is to share legality checks across starts if profiling shows repeated work on the same word. Reusing unchanged rows becomes relevant if the application begins walking from one board position to the next. [Top-play selection](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/ai/turnplayer/utils.go#L10-L27) · [Shadow cutoff](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/movegen/shadow.go#L1262-L1285) · [WordMap fit masks](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/movegen/wordmap_gen.go#L98-L144) · [Upstream rollout measurements](https://github.com/domino14/macondo/pull/572)

Macondo also has an endgame search where the bag is empty and both racks are known. It can reuse results for positions reached by different sequences of moves and regenerate only the changed rows. Those optimizations pay for searching a tree of related positions. The local API at `0845893` answered a single board-and-rack query. [Endgame defaults](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/endgame/negamax/solver.go#L446-L477) · [Reuse across related positions](https://github.com/domino14/macondo/blob/906eee3a99874f3e8913ca4471674606c6976b77/endgame/negamax/pathlists.go#L15-L30) · [Local entry point](../../../include/solver.h#L12)
