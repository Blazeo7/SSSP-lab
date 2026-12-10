# Benchmarks for the documentation

Each benchmark in `docs/documentation.typ` was run in the application's Benchmark view and has four files:

| File | Content |
|---|---|
| `<name>.params.json` | Every setting of the run (import it in the Benchmark view to repeat the run) |
| `<name>.csv` | One row per (variant, graph size): median, mean, min, max, standard deviation and all timed runs in ms |
| `<name>.json` | The same measurements, plus the parameters and the start time |
| `<name>.svg` | The chart as exported from the Benchmark view (light theme) |

| Name | Sweep | Graphs |
|---|---|---|
| `scaling-random-int` | N = 10⁴ … 3·10⁶, 6 steps | random, average out-degree 4, integer weights 1–100 |
| `scaling-random-float` | N = 10⁴ … 3·10⁶, 6 steps | random, average out-degree 4, real weights 1–100 |
| `scaling-grid` | N = 10⁴ … 3·10⁶, 6 steps | grid with edges in both directions, integer weights 1–100 |
| `density-random-float` | average degree 2 … 64, 6 steps | random, N = 10⁵, real weights 1–100 |
| `scaling-complete-float` | N = 250 … 2000, 4 steps | complete, real weights 1–100 |

All runs: seed 42, source vertex 0, all six variants (Dijkstra and Duan et al., each with the custom binary heap and the Boost binary and Fibonacci heaps), sequential timing, one warm-up run and 10 timed runs per variant and size.

All five runs were measured in one session on 2026-12-10 on an AMD Ryzen 7 7735HS (8 cores, 16 MB L3; Linux, GCC 16, Release build), by replaying each run's saved plan through the REST API. The charts were then drawn from these results by the Benchmark view's own chart export. Earlier versions of these files were measured on an Intel Core i7-11370H (12 MB L3), except `scaling-random-int`; they are in the git history. To repeat a run, start the backend and the UI (see the top-level README), open Benchmark, import the parameter file and press Run.
