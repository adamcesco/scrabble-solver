# Repeated rack solves on prepared boards

Revision `3bcaf02` took **78.91 µs per rack**, compared with **136.31 µs** for `8dfbc53`. Preparing windows and their dictionary matches reduced measured solve time by **42.1%**. The change also reuses each crossing square’s board-dependent letter set. The solver still intersects that set with the current rack on every solve.

The prepared solver took less time on all 96 boards. Across and down counts agreed separately on every one of the 9,120 board–rack pairs. All 96 original board–rack pairings also reproduced their archived directional counts. A separate traced run of the prepared solver matched all 302,185 accepted and rejected candidate decisions on the 126-board frozen reference. [Per-board CSV](per-board.csv) · [Counts for every rack](counts.csv.gz) · [Mismatch report](mismatches.csv)

| Average over 96 boards | Baseline | Prepared |
|---|---:|---:|
| Total for 95 racks on one board | 12.949 ms | 7.497 ms |
| Time per rack | 136.31 µs | 78.91 µs |

## Measurement

Each revision prepared both views of all 96 held-out boards before timing. Each board received the same 95 distinct recorded racks in lexicographic order, including short racks and repeated letters. Pairing racks from different games can exceed the tiles available on an individual board.

Both workers used Clang 18.1.3 with `-O2 -march=x86-64` on logical CPU 2 of an Intel Core i7-6700K. The baseline worker ran first and exited before the prepared worker loaded its dictionary index. Each worker warmed one full batch per board, then measured five batches of 95 solves. Each timer covered the loop from the first rack through the last, including rack subsets, crossing checks, and both directions. Each worker emitted its counts after stopping the timer, and the coordinator compared the two revisions’ results. The 960 measured batches incurred zero major page faults. [Raw batch times](batches.csv) · [Builds, hardware, and rack order](run.json)

## Per-board timings

Each total is the mean elapsed time for a batch of 95 racks on that board. Each per-rack figure is that board’s mean total divided by 95. The CSV also identifies each board’s recorded game and turn.

| Held-out board | Stage | Baseline total (ms) | Prepared total (ms) | Baseline per rack (µs) | Prepared per rack (µs) |
|---:|---|---:|---:|---:|---:|
| 1 | middle | 11.791 | 6.200 | 124.12 | 65.26 |
| 2 | late | 17.607 | 9.689 | 185.34 | 101.99 |
| 3 | early | 25.554 | 18.092 | 268.99 | 190.44 |
| 4 | middle | 14.026 | 7.869 | 147.64 | 82.83 |
| 5 | late | 16.599 | 9.093 | 174.73 | 95.72 |
| 6 | early | 7.368 | 6.249 | 77.56 | 65.78 |
| 7 | middle | 17.349 | 9.915 | 182.62 | 104.37 |
| 8 | late | 13.874 | 6.510 | 146.04 | 68.52 |
| 9 | early | 17.043 | 9.684 | 179.40 | 101.94 |
| 10 | middle | 15.605 | 8.442 | 164.26 | 88.87 |
| 11 | late | 11.116 | 4.752 | 117.01 | 50.02 |
| 12 | early | 14.632 | 9.683 | 154.02 | 101.92 |
| 13 | middle | 10.228 | 5.456 | 107.66 | 57.43 |
| 14 | late | 10.016 | 4.744 | 105.43 | 49.93 |
| 15 | early | 13.297 | 8.300 | 139.97 | 87.37 |
| 16 | middle | 13.228 | 6.908 | 139.24 | 72.72 |
| 17 | late | 15.844 | 7.427 | 166.78 | 78.18 |
| 18 | early | 9.112 | 5.929 | 95.92 | 62.41 |
| 19 | middle | 9.579 | 4.255 | 100.83 | 44.79 |
| 20 | late | 19.560 | 9.920 | 205.89 | 104.42 |
| 21 | early | 9.896 | 6.616 | 104.17 | 69.64 |
| 22 | middle | 21.430 | 12.778 | 225.58 | 134.51 |
| 23 | late | 14.187 | 8.334 | 149.34 | 87.72 |
| 24 | early | 12.023 | 8.095 | 126.55 | 85.21 |
| 25 | middle | 4.036 | 1.521 | 42.48 | 16.01 |
| 26 | late | 12.451 | 7.127 | 131.06 | 75.02 |
| 27 | early | 9.020 | 5.108 | 94.94 | 53.77 |
| 28 | middle | 15.714 | 9.000 | 165.41 | 94.74 |
| 29 | late | 13.406 | 7.508 | 141.12 | 79.03 |
| 30 | early | 11.016 | 6.803 | 115.96 | 71.61 |
| 31 | middle | 18.052 | 10.344 | 190.02 | 108.88 |
| 32 | late | 12.848 | 6.022 | 135.24 | 63.39 |
| 33 | early | 15.609 | 11.676 | 164.30 | 122.91 |
| 34 | middle | 11.191 | 5.001 | 117.80 | 52.65 |
| 35 | late | 10.484 | 4.798 | 110.35 | 50.51 |
| 36 | early | 12.140 | 9.855 | 127.79 | 103.74 |
| 37 | middle | 11.560 | 5.586 | 121.69 | 58.80 |
| 38 | late | 10.486 | 4.498 | 110.38 | 47.35 |
| 39 | early | 12.479 | 6.805 | 131.36 | 71.63 |
| 40 | middle | 13.346 | 7.389 | 140.48 | 77.78 |
| 41 | late | 15.439 | 8.750 | 162.51 | 92.10 |
| 42 | early | 9.781 | 7.028 | 102.96 | 73.98 |
| 43 | middle | 20.245 | 13.261 | 213.10 | 139.59 |
| 44 | late | 14.997 | 7.222 | 157.87 | 76.02 |
| 45 | early | 4.702 | 3.713 | 49.50 | 39.08 |
| 46 | middle | 6.005 | 3.137 | 63.21 | 33.02 |
| 47 | late | 10.097 | 5.010 | 106.28 | 52.74 |
| 48 | early | 15.267 | 12.115 | 160.71 | 127.53 |
| 49 | middle | 15.826 | 8.506 | 166.59 | 89.53 |
| 50 | late | 8.200 | 4.274 | 86.31 | 44.99 |
| 51 | early | 10.771 | 8.311 | 113.38 | 87.48 |
| 52 | middle | 15.636 | 7.620 | 164.59 | 80.21 |
| 53 | late | 10.305 | 5.186 | 108.47 | 54.59 |
| 54 | early | 14.270 | 9.373 | 150.21 | 98.66 |
| 55 | middle | 14.846 | 7.470 | 156.27 | 78.63 |
| 56 | late | 11.068 | 5.400 | 116.50 | 56.84 |
| 57 | early | 4.706 | 3.947 | 49.54 | 41.54 |
| 58 | middle | 8.960 | 3.998 | 94.31 | 42.08 |
| 59 | late | 13.744 | 6.425 | 144.67 | 67.63 |
| 60 | early | 13.825 | 8.883 | 145.53 | 93.50 |
| 61 | middle | 9.405 | 5.796 | 99.00 | 61.01 |
| 62 | late | 8.817 | 4.463 | 92.81 | 46.98 |
| 63 | early | 10.046 | 7.407 | 105.75 | 77.97 |
| 64 | middle | 12.111 | 7.468 | 127.48 | 78.61 |
| 65 | late | 14.992 | 7.672 | 157.81 | 80.76 |
| 66 | early | 20.571 | 12.093 | 216.54 | 127.30 |
| 67 | middle | 20.485 | 13.233 | 215.63 | 139.29 |
| 68 | late | 8.276 | 3.489 | 87.12 | 36.73 |
| 69 | early | 16.434 | 9.870 | 172.99 | 103.89 |
| 70 | middle | 12.814 | 8.197 | 134.88 | 86.28 |
| 71 | late | 14.763 | 7.442 | 155.40 | 78.34 |
| 72 | early | 6.715 | 4.089 | 70.68 | 43.04 |
| 73 | middle | 16.299 | 9.416 | 171.57 | 99.11 |
| 74 | late | 13.680 | 7.153 | 144.00 | 75.29 |
| 75 | early | 11.624 | 8.567 | 122.35 | 90.18 |
| 76 | middle | 7.370 | 3.610 | 77.57 | 38.00 |
| 77 | late | 15.410 | 8.584 | 162.22 | 90.36 |
| 78 | early | 12.339 | 9.559 | 129.88 | 100.62 |
| 79 | middle | 9.565 | 5.257 | 100.69 | 55.34 |
| 80 | late | 8.218 | 3.303 | 86.51 | 34.77 |
| 81 | early | 7.967 | 5.272 | 83.86 | 55.50 |
| 82 | middle | 16.075 | 11.320 | 169.21 | 119.16 |
| 83 | late | 12.090 | 5.935 | 127.26 | 62.47 |
| 84 | early | 14.751 | 7.977 | 155.27 | 83.96 |
| 85 | middle | 16.562 | 9.144 | 174.34 | 96.25 |
| 86 | late | 9.657 | 3.313 | 101.65 | 34.87 |
| 87 | early | 11.159 | 6.123 | 117.46 | 64.45 |
| 88 | middle | 18.515 | 10.749 | 194.89 | 113.15 |
| 89 | late | 14.044 | 6.818 | 147.83 | 71.76 |
| 90 | early | 17.543 | 16.024 | 184.67 | 168.67 |
| 91 | middle | 17.377 | 10.685 | 182.92 | 112.47 |
| 92 | late | 11.176 | 5.268 | 117.64 | 55.45 |
| 93 | early | 11.257 | 6.849 | 118.50 | 72.09 |
| 94 | middle | 16.530 | 9.727 | 174.00 | 102.39 |
| 95 | late | 14.767 | 6.354 | 155.44 | 66.89 |
| 96 | early | 10.229 | 7.861 | 107.68 | 82.75 |
