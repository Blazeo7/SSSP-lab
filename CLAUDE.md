# CLAUDE.md

This file guides Claude Code (claude.ai/code) when it works with code in this repository.

Always read and follow the project rules (commits etc.): @rules.md

## Project goal

This is a school project (GAL) that demonstrates and compares Single-Source Shortest Path algorithms. The assignment is to verify a recent theoretical improvement over classic Dijkstra's time complexity. The comparison covers:

- our own (best possible) binary heap,
- library heaps (Boost binary and Fibonacci heap).

The speedup claims must be evaluated critically.

The application has two uses:

1. **Step-by-step visualization** of an algorithm on a small graph.
2. **Benchmarks** that compare (algorithm × priority queue) variants on generated graphs of growing size.

Two algorithms are planned. Dijkstra is complete. Duan et al. (BMSSP, arXiv 2504.17033) is being built in increments: the fast `Duan<Q>` (FindPivots and the block-based `BatchQueue` as D) runs the benchmarks, and the readable `SteppedDuan<Q, Sink>` produces the visualizer's step trace. A C++20 backend serves a REST API to a separate UI. All backend code lives in namespace `sp` (the API layer is in `sp::api`).

## Build & test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build                                                      # all tests
./build/backend/backend_tests --gtest_filter='DijkstraTest.LinearGraph'     # single test
./build/backend/shortest_path_backend --port 8080                           # REST API at http://127.0.0.1:8080/api
```

- `FetchContent` fetches GoogleTest, cpp-httplib (HTTP server) and nlohmann/json on the first configure.
- **Boost.Heap (header-only) must be installed on the system.** CMake has no `find_package` for it.
- Everything in `backend/src` except `main.cpp` compiles into the static library `sp_core`. Both `shortest_path_backend` and `backend_tests` link against it.
- Sources, headers and tests (`backend/tests/**/*.cpp`) are collected with `GLOB_RECURSE CONFIGURE_DEPENDS`, so new files are picked up automatically.
- Use a Release build for benchmark numbers.
- The backend is Linux only (CPU pinning uses `sched_getaffinity`, `pthread_setaffinity_np` and `/sys` topology).
- Warnings: `-Wall -Wextra -Wpedantic`. The build is currently warning-free; keep it that way.

## Speed progress (Duan)

`docs/speed_progress.md` records how fast Duan et al. is at every step of its implementation, compared with Dijkstra. **After every change that can affect Duan's speed** (`domain/algorithms/duan/`, `BatchQueue`, or anything they use), in this session or any later one:

1. Measure with `tools/speed/measure.sh` (working tree by default; pass a revision to measure a commit). It builds `tools/speed/bench.cpp` at `-O3`, runs it pinned to one CPU on fixed 10⁶-vertex graphs, and prints a Markdown table row per graph. Don't build or run anything else while it measures.
2. Add a row to the summary tables and a section under **Steps**: what limited the previous version (with evidence such as counters, profiles or phase timings), what changed, and the measured effect, including "no measurable change".
3. Compare a step through its ratio to Dijkstra measured in the same run: noise is ±3–5%. If the machine or conditions changed, re-measure the previous revision in the same session.
4. Commit the update as `docs:` together with, or right after, the change.

Benchmarks through the REST API can silently hit a stale backend process; for numbers that go into this file, use the script.

## Frontend

`frontend/` is a static UI: plain ES modules with no build step and no npm (Node isn't installed). The graph is drawn with Cytoscape.js, vendored in `frontend/vendor/`; the benchmark chart is hand-built SVG. Serve it with `python3 -m http.server 5173 -d frontend`. It talks to the API at `http://127.0.0.1:8080/api` by default. See `frontend/README.md` for the module map.

- **Look**: dark black/red theme by default, with a light theme switch. All colours are CSS variables, and the Cytoscape stylesheet is built from them. The UI is terse and icon-led; keep explanatory text out of it.
- **Catalog-driven**: algorithms, queues and generator families come from the backend catalog. Icons and short labels live in `ALGORITHM_META` / `QUEUE_META` in `frontend/js/visualizer.js`. Planned but missing entries (`PLANNED_*`) and catalog algorithms with `traceable: false` show as disabled "soon" tiles in Visualize. A new algorithm also needs a trace replay: `frontend/js/trace.js` (Dijkstra) and `frontend/js/duan-trace.js` (Duan's call stack) turn steps into the state the canvas and HUD draw.
- **Debugging**: `?debug` in the URL exposes the controllers as `window.sp`.
- Benchmarks send one request per sweep point, so the UI can show progress and stop a run.

## Architecture

See `backend/architecture.md` for the layer diagram (mermaid), the endpoints and the reasoning behind the design. Includes are rooted at `backend/include`.

The layers are `api/` → `application/` → `domain/`. A layer never includes from a layer above it.

- **api/**: `ApiServer` owns the services and controllers, sets CORS headers and the exception handler. `Router` maps each (method, path) to a controller action.
  - Request path: Controllers (one per resource) → `XxxDto::fromJson` (shape and types, via `JsonReader`) → `RequestValidator` (ids, ranges, size `Limits`) → service → `Responses` (JSON mapping).
  - Error handling: controllers only throw. `ValidationError` becomes 400 with a field path; other exceptions become 400 or 500 in `ApiServer`. No other middleware exists, and none is planned.
- **application/**:
  - `AlgorithmFactory`: `create()` returns an instance with `NullCommandSink` for benchmarks; `createTraced()` returns one with a `VectorCommandSink<Command>` for simulations and sets the `Trace` variant to that algorithm's command vector.
  - `AlgorithmCatalog`: the registry of string ids and supported algorithm/queue combinations.
  - `GraphGenerator`: random/grid/complete graphs, deterministic by seed.
  - `SimulationService` and `BenchmarkService`. Benchmarks are serialized with a mutex so that concurrent requests do not distort timings.
  - Benchmark repetitions run in parallel. `splitIterations` gives each worker a contiguous range of repetitions. Each worker is pinned to its own physical core (`CpuTopology`; the core of CPU 0 is left free) and has its own instance over a shared `std::shared_ptr<const Graph>`. Workers write times into the shared array at their iteration indices. The optional `threads` request field sets the worker count: the default 1 is sequential and 0 means all cores. Parallel runs inflate timings unevenly (shared L3 and memory bandwidth), so they are only for previews.
- **domain/**: `Graph`, algorithms, priority queues, command events. No I/O.

Key design points that span several files:

- **Simulation is stateless.** `POST /api/simulations` runs the whole algorithm and returns the full ordered step trace (`DijkstraCommand` or `DuanCommand` events) plus distances and predecessors. The UI handles playback and history (step, back, seek). Do not add server-side simulation sessions.
- **JSON conventions:** keys are camelCase; ids are snake_case; an infinite distance and a missing predecessor (-1) are both `null`.
- **Templates plus runtime polymorphism.** `Dijkstra<Q, Sink>` is a template over a priority queue `Q` and a command sink `Sink`, and it also implements the virtual `IAlgorithm` interface. The factory maps runtime enums to concrete instantiations.
  - To add an algorithm: update `AlgorithmType`, `AlgorithmCatalog`, the factory switch, and the event mapping in `api/dto/Responses.cpp`.
  - Duan has two implementations. `Duan<Q>` (fast, no sink) is what benchmarks run. `SteppedDuan<Q, Sink>` is readable (plain recursion, `std::map` as D) and emits `DuanCommand`s; simulations use it. Both make the same choices, and tests check they compute the same distances. Keep them equivalent. Simulations accept optional `parameters: {k, t}` (Duan only, 1..8).
  - To add a queue: update `PriorityQueueType`, `AlgorithmCatalog` and the factory.
- **The `PriorityQueue` concept** (`domain/priority_queue/PriorityQueueConcept.hpp`) is the contract every queue must satisfy: `Value`/`Handle` types, `push` returning a handle, `pop` returning a value, `decreaseKey(handle, priority)`, and `clear`.
  - Dijkstra requires `Q::Value == QueueEntry`. `BatchQueue` is not a `PriorityQueue`; it has its own interface (insert, batchPrepend, pull).
  - `QueueEntryCompare` uses `>` so that Boost's max-heaps act as min-heaps.
  - Queue wrappers keep their template definitions in `.tpp` files, which the `.hpp` includes at the bottom.
- **Command sinks.** Dijkstra emits `DijkstraCommand` events (`SourceInitialized`, `VertexExtracted`, `EdgeExamined`, `EdgeRelaxed`/`EdgeNotRelaxed`, `VertexSettled`, `AlgorithmFinished`). `SteppedDuan` emits `DuanCommand` events (`AlgorithmStarted`, `CallStarted`/`CallFinished`, `PivotRound`, `EdgeRelaxed`, `PivotsChosen`, `QueueInserted`/`QueuePrepended`/`QueuePulled`, `VertexExtracted`, `VerticesCompleted`, `AlgorithmFinished`; level 0 is the base case). `VectorCommandSink<Command>` appends to a vector that the caller owns, and that vector must outlive the algorithm. `NullCommandSink` has `enabled = false`, which `if constexpr` compiles away. `Trace` (`domain/commands/Trace.hpp`) is a variant of the command vectors.
- **Two ways to execute:**
  - `step()`/`run()` drive a fine-grained state machine (`DijkstraPhase`). The simulation uses this path.
  - `runFast()` resets state and runs a tight loop. Benchmarks use this path: each worker does one untimed warm-up run, then waits on a start latch, then runs its timed repetitions.
  - Both share `relax()` and `handles_`. Keep the two paths semantically equivalent. Benchmarks check that all variants produce the same distances (`matchesReference`).
- **Duan (BMSSP)** lives in `domain/algorithms/duan/`. It is plain recursion (depth ≈ log^(1/3) n) with one `BatchQueue` and scratch buffers per level, because at most one call per level is active at a time.
  - Defaults are k = ⌊log^(1/3) n⌋ and t = ⌊log^(2/3) n⌋. Tests override them with `DuanParameters` (e.g. k=2, t=1) to force deep recursion on small graphs.
  - Ties: the paper assumes distinct path lengths. Pull and the base case never split a group of equal keys, and all bounds are strict. Predecessors change only on strict improvement, while `≤` still re-routes vertices (Remark 3.4).
  - FindPivots counts each source's tight-edge reach inside W, capped at k. Ties make the tight edges a DAG rather than a forest, so a vertex can count for several sources. That only adds pivots, so the |P| ≤ |W|/k bound can be exceeded on graphs with many ties.
  - D is `BatchQueue` (`domain/priority_queue/BatchQueue.hpp`, code in `src/domain/priority_queue/BatchQueue.cpp`), one per level ≥ 1. It is not swappable: the `Q` parameter only drives the base-case Dijkstra.
  - A completed vertex is marked in a 1-bit `complete_` flag and dropped from pulled batches (erasing it from every level's D costs L cache misses). An entry whose key a lower level has since lowered stays in D with its old key, as in the paper.
  - Set membership (W, one Bellman-Ford round, one base case, one call's U) uses epoch-stamped arrays, so emptying a set costs O(1).
- **Graph** is an adjacency list. `add_edge` rejects negative or non-finite weights. Undirected graphs store both directions but count the edge once. `finalize()` packs the edges into CSR (offsets plus one edge array). `buildGraph` and the by-value algorithm constructors (`finalized()`) call it. `neighbors()` is an inline, unchecked `std::span`; it also works on graphs that are not finalized, as the tests use.
