# Latency of solving the next rack after a recorded move

Applying the preceding move, refreshing the prepared position and solving the next rack added **35.07 µs per turn** over solving the same rack from the prepared resulting board. The game-level paired 95% interval was **32.45 to 37.75 µs**. Across 3,840 pairs on 96 held-out turns, mean post-move time was **103.13 µs** and mean solve-only time was **68.06 µs**. [All 96 per-turn means and paired differences](turns.csv) · [Full-precision estimate](summary.json)

| Game stage | Turns | Post-move mean (µs) | Solve-only mean (µs) | Paired difference (µs) |
| --- | ---: | ---: | ---: | ---: |
| Early | 32 | 107.02 | 78.09 | +28.93 |
| Middle | 32 | 114.84 | 76.03 | +38.82 |
| Late | 32 | 87.52 | 50.06 | +37.45 |

Both timed modes ran in one Clang 18.1.3 release binary at `-O2 -march=x86-64` on logical CPU 2 of an Intel Core i7-6700K under WSL2. The coordinator ran on CPU 6. The timing worker completed two preflight sweeps and the measured schedule with zero major page faults. The host swap counters stayed constant. [Build, input and CPU provenance](manifest.json)

## Timing and correctness

Each of the 96 games contributes one turn. Three turns follow the opening move and start the post-move call with a prepared empty board. Post-move timing starts at entry to `apply_move_and_count` with a prepared pre-move position, decoded move and sorted next rack. It includes placing all new tiles, refreshing the affected preparation and solving across and down. Solve-only timing runs `count_moves` on an independently prepared copy of the archived resulting board with the same rack. Both clocks stop when their call returns. After every post-move call, including warm-ups and the final repetition, the worker makes a fresh working copy of the saved pre-move position. It restores and checks the capacity of each row’s window list so the first and subsequent calls start with the space left by the original preparation. [Native timing boundary](../../post_move_solve/timing.h)

Before timing, the instrumented worker compared the result of each move with the freshly prepared archived board in both views. It checked tiles, occupancy, windows, pattern matches and perpendicular-check sets. Each view rebuilt exactly the expected rows once, both modes matched the archived across and down counts separately, and the restored state matched an independent preparation of the pre-move position, including every row’s window capacity. The per-turn record includes the row indices, counts and both state comparisons. [Qualification records](qualification.csv)

The timing worker ran 40 paired measurements per game. The seeded schedule shuffled the games each round, alternating the first mode for each game. Each pair used two warm-up rounds in that same order, then measured both calls. The worker and coordinator checked the returned counts for all calls. The analysis averaged the 40 pairs within each game, then weighted early, middle and late equally. The 95% percentile interval comes from 20,000 bootstrap draws of paired game means within stage, using seed 15. [Raw nanoseconds and counts](pairs.csv.gz) · [Schedule and reporting](../../post_move_solve/timing.py) · [Paired estimator](../../measurement_support/paired_timings.py)

## Reproduction

From a checkout of `fbe3cff26dd8a2c221d209f919df5a6634241c8e`, provide the full dictionary and v3 cache in the solver’s `data/` layout. The coordinator builds both native workers from a clean archive of that commit. Qualification exits before the timing worker loads the cache. Both timed modes share the same executable, cache and logical CPU.

```sh
work=$(mktemp -d)
taskset -c 6 python3 -m bench.post_move_solve.timing measure \
  /path/to/data "$work/results" --cpu 2
```

From a checkout containing these results, regenerate the per-turn table and overall estimate from the raw pairs and frozen reference.

```sh
python3 -m bench.post_move_solve.timing report bench/results/post-move-solve
```
