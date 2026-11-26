# Backend architecture

C++20 REST backend (namespace `sp`). It does two things:

- **Simulation**: runs one algorithm on a small graph and returns every step for the visualizer.
- **Benchmark**: times algorithm and priority-queue variants on generated graphs of increasing size.

It uses three layers. Each layer depends only on the layers below it.

| Layer | Directory | Responsibility |
|---|---|---|
| API | `api/` | HTTP server (cpp-httplib), routing, controllers, request DTOs, validation, JSON responses (nlohmann/json) |
| Application | `application/` | Use cases (`SimulationService`, `BenchmarkService`), `AlgorithmFactory`, `AlgorithmCatalog`, `GraphGenerator` |
| Domain | `domain/` | `Graph`, `Dijkstra<Q, Sink>`, priority queues and the `PriorityQueue` concept, command sinks. No I/O. |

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
        Fac --> Alg["Dijkstra#lt;Q, Sink#gt;<br/>as IAlgorithm"]
        Fac --> PQ{{"BoostBinaryHeap / BoostFibonacciHeap /<br/>CustomBinaryHeap<br/>(PriorityQueue concept)"}}
        Fac --> Sink{{"VectorCommandSink (trace) /<br/>NullCommandSink (benchmark)"}}
        PQ --> Alg
        Sink --> Alg
        Graph[Graph] --> Alg
    end

    SimS -- "run(): DijkstraCommand events" --> Resp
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
- `AlgorithmFactory` turns the runtime enums into template instantiations. Benchmarks get `NullCommandSink`, which compiles event emission away. Simulations get `VectorCommandSink`.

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
| POST | `/api/simulations` | Step trace and result for one algorithm/queue on a client graph |
| POST | `/api/benchmarks` | Timings for each (variant × vertex count), plus a correctness check against the first variant. Optional `threads` (default 1; 0 = all worker cores) |

JSON conventions:

- Keys are camelCase. Ids are snake_case (`dijkstra`, `binary_heap`).
- An infinite distance and a missing predecessor are both `null`.
- Errors have the form `{"error": {"code", "message", "field?"}}`.

## Extending

- **New algorithm:**
  1. Add a value to `AlgorithmType`.
  2. Add an entry in `AlgorithmCatalog`.
  3. Add a case in `AlgorithmFactory::createAlgorithm`.
  4. Map its event actions in `Responses::step`.
- **New queue:**
  1. Implement the `PriorityQueue` concept.
  2. Add a value to `PriorityQueueType`.
  3. Add an entry in `AlgorithmCatalog`.
  4. Add a case in the factory.
- **New graph family:** add a value to `GraphGeneratorType`, then add an entry and a generator function in `GraphGenerator`.
