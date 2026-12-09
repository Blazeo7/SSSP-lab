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

Measured on an Intel Core i7-11370H (Linux, GCC 16, Release build). The exception is `scaling-random-int`, measured on an AMD Ryzen 7 7735HS (16 MB L3) with the same build, because its Intel run had an outlier (four runs of Dijkstra with the Boost binary heap at N = 3·10⁶ took 11–17 s instead of 4.7 s). To repeat a run, start the backend and the UI (see the top-level README), open Benchmark, import the parameter file and press Run.
