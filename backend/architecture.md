# Backend architecture

C++20 REST backend (namespace `sp`). It does two things:

- **Simulation**: runs one algorithm on a small graph and returns every step for the visualizer.
- **Benchmark**: times algorithm and priority-queue variants on generated graphs of increasing size.

It uses three layers. Each layer depends only on the layers below it.

| Layer | Directory | Responsibility |
|---|---|---|
| API | `api/` | HTTP server (cpp-httplib), routing, controllers, request DTOs, validation, JSON responses (nlohmann/json) |
| Application | `application/` | Use cases (`SimulationService`, `BenchmarkService`), `AlgorithmFactory`, `AlgorithmCatalog`, `GraphGenerator` |
| Domain | `domain/` | `Graph`, `Dijkstra<Q, Sink>`, `Duan<Q>`, priority queues and the `PriorityQueue` concept, command sinks. No I/O. |

```mermaid
flowchart TD
    Client["Client (UI)"] -- "JSON over HTTP" --> Server

    subgraph API["api/"]
        Server["ApiServer<br/>CORS, JSON error handler"] --> Router
        Router --> AC[AlgorithmController]
        Router --> GC[GraphController]
        Router --> SC[SimulationController]
        Router --> BC[BenchmarkController]
        SC & BC & GC --> DTO["Request DTOs<br/>fromJson: shape and types"]
        DTO --> Val["RequestValidator<br/>ids, ranges, size limits"]
        Resp["Responses<br/>result to JSON"]
    end

    subgraph APP["application/"]
        Val --> Cfg["AlgorithmConfig / GraphConfig /<br/>GeneratorConfig / BenchmarkConfig"]
        Cfg --> SimS[SimulationService]
        Cfg --> BenS["BenchmarkService<br/>(serialized by a mutex,<br/>pinned worker threads)"]
        Cfg --> Gen[GraphGenerator]
        BenS --> Gen
        SimS -- "createTraced()" --> Fac[AlgorithmFactory]
        BenS -- "create()" --> Fac
        Cat[AlgorithmCatalog] -.-> Val
        Cat -.-> AC
    end

    subgraph DOM["domain/"]
        Fac --> Alg["Dijkstra#lt;Q, Sink#gt; / Duan#lt;Q#gt;<br/>as IAlgorithm"]
        Fac --> PQ{{"BoostBinaryHeap / BoostFibonacciHeap /<br/>CustomBinaryHeap<br/>(PriorityQueue concept)"}}
        Fac --> Sink{{"VectorCommandSink#lt;Command#gt; (trace) /<br/>NullCommandSink (benchmark)"}}
        PQ --> Alg
        Sink --> Alg
        Graph[Graph] --> Alg
    end

    SimS -- "run(): Trace (Dijkstra or Duan commands)" --> Resp
    BenS -- "runFast() timings" --> Resp
    Gen -- "GraphConfig" --> Resp
    Resp --> Client
```

## Request flow

`controller → parseJsonBody → XxxDto::fromJson → RequestValidator → service → Responses → JSON`

- Controllers throw on bad input; they never write error responses themselves. `ApiServer`'s exception handler maps the exceptions:
  - `ValidationError`: 400 with the field path, e.g. `graph.edges[3].weight`.
  - Domain `invalid_argument` / `out_of_range`: 400.
  - Anything else: 500.
- `AlgorithmFactory` turns the runtime enums into template instantiations. Benchmarks get `NullCommandSink`, which compiles event emission away. Simulations get `VectorCommandSink<Command>`; `createTraced` sets the `Trace` variant to the algorithm's command vector. For Duan, benchmarks get the fast `Duan<Q>` and simulations the readable `SteppedDuan<Q, Sink>`.

## Benchmark: parallel repetitions

`BenchmarkService` splits the timed repetitions of each variant into contiguous ranges, one per worker thread. With 5 repetitions and 3 workers, the ranges are `0..=1`, `2..=3` and `4..=4`. Each worker writes its times into a shared array at its iteration indices, so the output keeps iteration order and needs no locking.

- **One worker per physical core.** Each worker is pinned to its own core (`CpuTopology`: `sched_getaffinity` plus `/sys/devices/system/cpu/*/topology`). SMT siblings are skipped so workers don't share L1 or L2. The core of CPU 0 is left free for the server and the OS.
- **The graph is shared and read-only.** Each worker builds its own algorithm instance on top of it, because the distance, predecessor and handle arrays and the queue are written on every run.
- **Synchronised start.** Each worker does one untimed warm-up run, then waits on a latch, so all workers start timing together.
- **Worker count.** `threads` in the request sets the number of workers. The default is 1 (sequential); 0 means all worker cores. The count is capped at the available cores and at the repetition count, and the response echoes the number used. Without readable topology (e.g. the nix build sandbox) the service uses one worker. Parallel runs are for quick previews: with 3 workers on a 4-core laptop, runs were 10–30% slower, and the ratios between queues shifted. L3, memory bandwidth and the all-core turbo clock are still shared between workers.

The backend is Linux only.

## Simulation: the backend returns a trace, the UI plays it back

`POST /api/simulations` runs the algorithm to completion and returns the ordered list of steps (one `step()` = one event), plus final distances and predecessors. The backend keeps **no session state**. The UI rebuilds the state at step *k* by applying events `0..k`, which gives it stepping, going back, seeking and autoplay. The events are reversible because they carry `oldDistance` and `newDistance`.

Why not keep stateful step sessions on the backend:

- No session store, expiry or concurrency handling, and no HTTP round trip per step.
- Going back is free. With server-side stepping you would need snapshots anyway.
- Any algorithm can be traced by emitting events while it runs normally. It does not have to be rewritten as a resumable state machine. This matters for recursive algorithms such as the newer SSSP algorithm from the assignment.
- Visualized graphs are small (at most 2,000 vertices and 20,000 edges), so the trace is small too.

## Endpoints

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/health` | Liveness check |
| GET | `/api/algorithms` | Algorithms, queues and the supported combinations |
| GET | `/api/graphs/generators` | Graph families (`random`, `grid`, `complete`) |
| POST | `/api/graphs/generate` | Generate a small graph for the visualizer |
| POST | `/api/simulations` | Step trace and result for one algorithm/queue on a client graph. Optional `parameters: {k, t}` for Duan |
| POST | `/api/benchmarks` | Timings for each (variant × vertex count), plus a correctness check against the first variant. Optional `threads` (default 1; 0 = all worker cores) |

JSON conventions:

- Keys are camelCase. Ids are snake_case (`dijkstra`, `binary_heap`).
- An infinite distance and a missing predecessor are both `null`.
- Errors have the form `{"error": {"code", "message", "field?"}}`.

## Duan et al. (BMSSP)

`Duan<Q>` implements the recursive bounded multi-source shortest path procedure from arXiv 2504.17033. It is built in increments, and it currently has:

- **FindPivots.** Each call runs k Bellman-Ford rounds from its sources below its bound, collecting the reached set W. If W grows beyond k·|S|, every source stays a pivot. Otherwise only sources that reach at least k vertices of W over tight edges become pivots and go into D. The short trees of the other sources are already complete after the rounds, and they join U at the end of the call (U ∪ {x ∈ W : d[x] < B'}).
- **`BatchQueue` as D** (`domain/priority_queue/BatchQueue.hpp`), the block-based structure from Lemma 3.3. It is not swappable. The template parameter `Q` is only the heap of the base case, a bounded Dijkstra, so the three Duan variants differ only there.
- **Two implementations.** `Duan<Q>` is the fast one described here and is what benchmarks run. `SteppedDuan<Q, Sink>` (`domain/algorithms/duan/SteppedDuan.hpp`) is the readable one for the visualizer: plain recursion, local containers (`std::map` as D, sorted on pull), and a `DuanCommand` for every step. It makes the same choices (tie rule, completed vertices dropped from batches, the pivot search), and tests check that both give the same distances and that its trace replays to its result.

### Duan's step trace

- **Events.** Calls: `call_started` (level, bound B, sources) and `call_finished` (B', the completed set U). Inside a call: `pivot_round` (vertices relaxed in a Bellman-Ford round), `edge_relaxed`, `pivots_chosen` (P, W, overflow), `queue_inserted` / `queue_prepended` / `queue_pulled` (the batch and B_i), `vertices_completed` (W below B'). Level 0 is the base case: its `queue_inserted` are heap pushes and `vertex_extracted` are pops, each completing a vertex.
- **Replay.** The UI (`frontend/js/duan-trace.js`) rebuilds the call stack from these events, so every call keeps its own D.
- **Parameters.** Small graphs barely recurse with the default k and t (a 10-vertex graph gives k = 1, t = 2). Simulations therefore accept `parameters: {k, t}` (1..8); the UI defaults to k = 2, t = 1.

Implementation notes:

- **Parameters.** k = ⌊log^(1/3) n⌋, t = ⌊log^(2/3) n⌋ (both ≥ 1). The top level is L = ⌈⌈log₂ n⌉ / t⌉, so its budget k·2^(L·t) ≥ n and it never stops early. Tests pass smaller `DuanParameters` to force deep recursion on small graphs.
- **One D per level.** Only one call per level is active at a time, so each level ≥ 1 owns a preallocated `BatchQueue` (with a vertex → location map) and scratch buffers. `reset(M, B)` starts a call and `clear()` ends it. The base case has one `Q` with a handle array and resets only the handles it touched. Memory is L · n locations plus n handles; L is 3–4 for millions of vertices.
- **Ties.** The paper assumes all path lengths are distinct. With equal distances, a literal implementation can loop forever: the base case returns an empty U, and its source is re-prepended again and again. Here, pull and the base case never split a group of equal keys, so everything returned lies strictly below the returned bound. A vertex and its predecessor (whose distance is ≤) always fall on the same side of a strict bound, so correctness holds. The cost is batches larger than M on graphs with many ties.
- **Relaxation.** `≤` re-routes vertices that a lower level already improved (Remark 3.4). Predecessors change only on a strict improvement, which keeps the tree acyclic over zero-weight cycles.
- **Pivots with ties.** The paper's tight edges form a forest because paths are unique. With ties they form a DAG, so each source does its own depth-first search over tight edges inside W, capped at k vertices. A vertex may count for several sources, which can only add pivots. This is still correct: if a vertex x is incomplete, its shortest path from the last source r has at least k vertices after r. The rounds gave all of them their final distances inside W, so r reaches k of them over tight edges and is a pivot. The cost is that |P| ≤ |W|/k may not hold on graphs with many ties.
- **Out-of-date entries.** A lower level can lower a distance while an upper level's D still holds the old key. Such an entry keeps its old key, as in the paper. A vertex that becomes complete is marked in a 1-bit `complete_` flag, and completed vertices are dropped from each pulled batch. Each call that still holds the vertex in its D completed it after it entered that D, so the call relaxes its edges from U anyway. (Erasing it from every level's D instead cost L cache misses per completion.)

### `BatchQueue`

- **Layout.** Entries live in blocks of about M. Blocks are ordered (every key ≤ every key of the next block); entries inside a block are not.
  - **D0** holds blocks from `batchPrepend`, smallest first. The caller guarantees prepended keys are below everything in the queue. A batch of up to M entries becomes one block; a larger one is split at medians into blocks of ⌈M/2⌉.
  - **D1** holds blocks filled by `insert`, as (upper bound, block) pairs sorted by bound. Insert finds the first block whose bound is ≥ the key by binary search. A block over M entries is split at its median. Keys equal to the median stay on one side, so keys in a later block are strictly above the earlier block's bound and bounds stay distinct. The equal group goes to whichever side balances the split better. If the split is still lopsided, or impossible because all keys are equal, the block waits for max(M/2, size/2) more entries before trying again. Without this, integer weights (many equal distances) made a near-full block split again on almost every insert: 56 entries moved per insert instead of about 1, and Duan was about 45% slower.
  - Both sequences are vectors stored back to front (the front block is `back()`), so taking it is `pop_back()` and their capacity survives across runs. D1 holds about N/M blocks (at most ~100 at 10⁶ vertices), so inserting a split block by shifting is cheap.
  - A vertex → (block, index) map keeps one entry per vertex with its smallest key and makes `erase` O(1). Emptied blocks are dropped lazily when they reach the front.
- **Pull.** It takes blocks from the front of D0 and D1 until each side gives at least M entries, since the M smallest overall must lie there. It selects them with `nth_element`, and puts the rest back at the front of the sequence each entry came from. It then also takes any entry equal to the largest key taken (the tie rule), and returns the smallest remaining key, or the bound if the queue is empty.
- **Sets by epoch.** W, the vertices of one Bellman-Ford round, the pops of one base case and one call's U are stamped per vertex: `mark == epoch` means "in the set", and a new epoch empties it in O(1). A vertex improved again in a later round has to relax its edges again, so each round has its own stamp, separate from W. Both stamps sit with the vertex's distance and predecessor in one 32-byte record (`Vertex`), so a relaxation touches one cache line per vertex. Results are copied out of the records when a run ends.

## Extending

- **New algorithm:**
  1. Add a value to `AlgorithmType`.
  2. Add an entry in `AlgorithmCatalog`.
  3. Add a case in `AlgorithmFactory::createAlgorithm`.
  4. Give it a command type, add it to `Trace`, and map its actions in a `Responses::step` overload.
- **New queue** (for Dijkstra and the Duan base case):
  1. Implement the `PriorityQueue` concept.
  2. Add a value to `PriorityQueueType`.
  3. Add an entry in `AlgorithmCatalog`.
  4. Add a case in the factory.
- **New graph family:** add a value to `GraphGeneratorType`, then add an entry and a generator function in `GraphGenerator`.
