#import "@preview/charged-ieee:0.1.3": ieee

// OUTLINE. Every bullet list below is a plan of what the section will say;
// replace it with prose as the section gets written.
#let outline-note(body) = block(
  width: 100%,
  inset: 6pt,
  stroke: (left: 2pt + gray),
  text(fill: luma(90), body),
)

#show: ieee.with(
  title: [Breaking the Sorting Barrier in Practice: \ An Experimental Evaluation of Duan et al.'s SSSP Algorithm],
  authors: (
    (
      name: "Jakub Kloub",
      department: [Faculty of Information Technology],
      organization: [Brno University of Technology],
      location: [Brno, Czech Republic],
    ),
    (
      name: "Matúš Moravčík",
      department: [Faculty of Information Technology],
      organization: [Brno University of Technology],
      location: [Brno, Czech Republic],
    ),
  ),
  abstract: outline-note[
    - One paragraph: task, what we implemented (Dijkstra with three queues,
      Duan et al.), how we measured, the main result (speedup or not, by how
      much, on which graphs) and the main reason.
  ],
  index-terms: (
    "single-source shortest paths",
    "Dijkstra's algorithm",
    "priority queues",
    "sorting barrier",
    "experimental algorithmics",
  ),
  bibliography: bibliography("references.yml"),
  figure-supplement: [Fig.],
)

= Introduction
#outline-note[
  - The assignment: verify the recent improvement of Dijkstra's time bound
    @duan2025 and compare it with our own binary heap and library heaps
    (Boost binary and Fibonacci heap @boost-heap); evaluate the speedup
    critically.
  - Why it matters: $O(m + n log n)$ @fredman1987 stood since 1987 and was
    long seen as optimal for directed real-weighted graphs.
  - Our contributions: implementation of both algorithms and four queue
    variants, an interactive step-by-step visualizer, a benchmark harness,
    and the experimental evaluation.
  - Structure of the paper.
]

= The Single-Source Shortest Path Problem
#outline-note[
  - Definitions: directed graph $G = (V, E)$, $n = |V|$, $m = |E|$, weight
    $w: E -> RR_(>=0)$, source $s$, distance $d(v)$, shortest-path tree,
    predecessors.
  - Relaxation of an edge and the invariant $hat(d)(v) >= d(v)$
    @cormen2022.
  - Model of computation: comparison–addition model (weights are only
    added and compared). This matters for the lower bound in
    @sec:barrier and separates this line of work from integer-weight
    algorithms such as Thorup's @thorup1999.
  - Scope: non-negative weights, directed graphs (undirected ones are stored
    as two arcs).
]

= Classic Algorithms
== Bellman–Ford
#outline-note[
  - Algorithm @bellman1958 @ford1956: $n - 1$ rounds, each relaxes every
    edge.
  - Why $O(n m)$: after round $i$ every vertex whose shortest path has at
    most $i$ edges is final; a shortest path has at most $n - 1$ edges.
  - Strength: no ordering needed, handles negative weights. Weakness: does
    the same work again and again.
  - Relevance here: Duan et al. run only $k$ rounds of it (FindPivots) to
    shrink the frontier.
]

== Dijkstra's Algorithm
#outline-note[
  - Algorithm @dijkstra1959: repeatedly extract the unsettled vertex with
    the smallest tentative distance, settle it, relax its outgoing edges.
  - Correctness sketch: non-negative weights mean the extracted minimum can
    no longer improve.
  - Complexity as a function of the queue: $n$ extract-min, $m$
    decrease-key (or insert with lazy deletion).
    - Binary heap @williams1964: $O((n + m) log n)$.
    - Fibonacci heap @fredman1987: $O(1)$ amortized decrease-key, giving
      $O(m + n log n)$.
  - Pseudocode (one listing) to be referenced from the implementation
    section.
]

== Priority Queues in Practice
#outline-note[
  - Asymptotics vs. constants: Fibonacci heaps lose to simple heaps in
    practice (pointer chasing, poor locality) @larkin2014 @chen2007.
  - Design space of our own binary heap: implicit array, position index
    for decrease-key, arity, sift strategy. Which choices we made and why.
  - Boost.Heap variants used @boost-heap and their mutable-handle API.
]

= The Sorting Barrier <sec:barrier>
#outline-note[
  - What it is: Dijkstra settles vertices in increasing order of distance,
    so it effectively sorts $n$ numbers; any comparison-based sort needs
    $Omega(n log n)$ comparisons @cormen2022.
  - Why it happens: the reduction (a star graph whose edge weights are the
    numbers to sort; Dijkstra's output order is the sorted order). The
    bound is tight for Dijkstra with Fibonacci heap.
  - What it does *not* say: SSSP only needs the distances, not their order.
    The barrier binds algorithms that output vertices in sorted order, not
    the problem itself.
  - Dijkstra is still universally optimal *if* the order is required
    @haeupler2024.
  - Earlier breaks of the barrier under other assumptions: integer weights
    @thorup1999, undirected real weights (randomized) @duan2023.
]

= Duan et al.: Bounded Multi-Source Shortest Paths
#outline-note[
  - Result @duan2025: deterministic $O(m log^(2 slash 3) n)$ for directed
    graphs, comparison–addition model; better than $O(m + n log n)$ when
    $m = o(n log^(1 slash 3) n)$, i.e. on sparse graphs.
  - Key idea: avoid fully sorting the frontier. Combine Dijkstra (ordered
    but costly) and Bellman–Ford (unordered, cheap for short paths) through
    recursion.
  - BMSSP$(l, B, S)$: bounded multi-source subproblem; level, bound, source
    set; depth $approx log^(1 slash 3) n$.
  - FindPivots: $k$ Bellman–Ford rounds; only roots of large shortest-path
    subtrees become pivots, so $|P| <= |W| slash k$.
  - The data structure $D$ (Lemma 3.3): Insert, BatchPrepend, Pull; block
    lists instead of a heap.
  - Base case: a Dijkstra limited to $k + 1$ vertices.
  - Parameters $k = floor(log^(1 slash 3) n)$, $t = floor(log^(2 slash 3) n)$.
  - Assumptions and their price: constant-degree transformation, distinct
    path lengths (how we handle ties instead).
  - Back-of-the-envelope expectation: the theoretical gain is a factor of
    about $log^(1 slash 3) n approx 2.7$ at $n = 10^6$, before constants.
    Sets up the critical evaluation.
]

= Design and Implementation
== Architecture
#outline-note[
  - C++20 backend with a REST API, static web frontend; layer diagram
    (`docs/architecture.png`): api → application → domain.
  - Templates for speed ($"Dijkstra"<Q, "Sink">$) plus a virtual interface
    so the factory can choose variants at run time.
  - Third-party libraries: Boost.Heap @boost-heap, cpp-httplib
    @httplib, nlohmann/json @nlohmann-json, GoogleTest @googletest,
    Cytoscape.js @cytoscape2016.
]

== Graph Representation and Generators
#outline-note[
  - Adjacency list packed into CSR; why (locality, helped both algorithms).
  - Generator families (random, grid, complete), integer vs. float
    weights, deterministic seeds.
]

== Dijkstra and the Priority Queues
#outline-note[
  - The `PriorityQueue` concept as the shared contract.
  - Custom binary heap: concrete optimizations and their measured effect.
  - Boost binary and Fibonacci heap wrappers.
  - Two execution paths: step-by-step state machine for visualization,
    tight `runFast()` loop for benchmarks.
]

== Duan et al.
#outline-note[
  - Two implementations: fast `Duan<Q>` (benchmarks) and readable
    `SteppedDuan` (visualization), kept equivalent and cross-checked in
    tests.
  - `BatchQueue` as $D$; deviations from the paper and why (ties,
    completion flag instead of erasure, epoch-stamped sets, per-level
    scratch buffers).
  - Optimization history from `docs/speed_progress.md` (summarized here,
    details in @sec:experiments).
]

== Correctness
#outline-note[
  - Unit tests per component; every benchmark checks all variants against
    the reference distances.
  - Forcing deep recursion on small graphs with small $k$, $t$.
]

= User Guide
#outline-note[
  - Build and run (CMake, Boost.Heap dependency, Linux only); starting the
    backend and serving the frontend.
  - Visualize mode: choosing graph, algorithm, queue; playback controls;
    what the canvas and HUD show for Dijkstra and for Duan's call stack.
    Screenshot `docs/screenshots/visualize.png`.
  - Benchmark mode: sweep settings, progress, stop, chart.
    Screenshot `docs/screenshots/benchmark.png`.
  - REST API in brief (endpoint table).
]

= Experiments <sec:experiments>
== Methodology
#outline-note[
  - Machine, compiler, flags; CPU pinning; warm-up run; repetitions;
    median; noise level (±3–5 %) and how we compare via ratios measured in
    the same run.
  - Data: all graphs are generated from seeds, so the source data are the
    generator parameters (listed per experiment) and the raw result files
    shipped with the project.
]

== Experiment 1: Priority Queues for Dijkstra
#outline-note[
  - Custom binary heap vs. Boost binary vs. Boost Fibonacci across graph
    sizes and densities. Expected vs. observed ranking @larkin2014.
]

== Experiment 2: Dijkstra vs. Duan et al. by Graph Size
#outline-note[
  - Running time vs. $n$ for sparse random and grid graphs, normalized by
    $m log n$ and $m log^(2 slash 3) n$ to make the asymptotic trend
    visible.
]

== Experiment 3: Graph Families and Density
#outline-note[
  - Sparse vs. dense; integer weights (many ties) vs. float weights;
    grid. Where Duan is closest to Dijkstra and why.
]

== Experiment 4: Parameters $k$ and $t$
#outline-note[
  - Sensitivity to $k$, $t$ around the paper's defaults.
]

== Experiment 5: Where the Time Goes
#outline-note[
  - Operation counters (relaxations, comparisons, queue operations) vs.
    the theoretical bounds; phase timings (FindPivots, base case, $D$);
    cache misses.
  - Optimization steps and their effect (table from
    `docs/speed_progress.md`).
]

= Discussion
#outline-note[
  - Critical evaluation: is the theoretical speedup observable? At
    realistic $n$, $log^(1 slash 3) n$ is a small factor that the
    constants (recursion, Bellman–Ford rounds, $D$ bookkeeping) absorb.
  - Dijkstra on sparse graphs is bounded by memory access, not by
    comparisons, so saving comparisons does not save time.
  - The constant-degree assumption and ties in practice.
  - Threats to validity: one machine, generated graphs only, implementation
    effort unequal between a 60-year-old algorithm and a new one.
]

= Conclusion
#outline-note[
  - Answer to the assignment in two or three sentences, plus future work.
]

= Use of AI Tools
#outline-note[
  - As required by the VUT rules on AI use @vut-ai: which tools (Claude
    Code), for which parts (code, tests, frontend, text), and how we
    checked their output. Spell-checking is exempt.
]

= Sources and Libraries
#outline-note[
  - Every third-party library, tool and template with its licence and
    what we used it for: Boost.Heap, cpp-httplib, nlohmann/json,
    GoogleTest, Cytoscape.js, Typst template charged-ieee
    @charged-ieee.
]
