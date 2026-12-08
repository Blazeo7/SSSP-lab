#import "@preview/charged-ieee:0.1.3": ieee

// OUTLINE. Every bullet list below is a plan of what the section will say;
// replace it with prose as the section gets written.
#let outline-note(body) = block(
  width: 100%,
  inset: 6pt,
  stroke: (left: 2pt + red),
  text(fill: luma(90), body),
)

// Padded, captioned container for code and terminal listings so they stand
// out from the surrounding text.
#let listing(code, caption) = figure(
  block(
    width: 100%,
    inset: (x: 10pt, y: 8pt),
    fill: luma(245),
    radius: 4pt,
    stroke: 0.5pt + luma(220),
    align(left, code),
  ),
  caption: caption,
  kind: "listing",
  supplement: [Listing],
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
  abstract: [
    #outline-note[
      - One paragraph: task, what we implemented (Dijkstra with three queues,
        Duan et al.), how we measured, the main result (speedup or not, by how
        much, on which graphs) and the main reason.
    ]
    Duan et al. recently gave the first algorithm for single-source
    shortest paths on directed graphs with real weights that is
    asymptotically faster than Dijkstra's algorithm on sparse graphs,
    breaking the long-standing sorting barrier. We implemented it together
    with Dijkstra's algorithm on three priority queues (our own binary heap
    and the Boost binary and Fibonacci heaps) and compared them on
    generated graphs with up to $3 dot 10^6$ vertices. With the parameters
    from the paper, the new algorithm is 11--36 % slower than Dijkstra's
    algorithm with our heap on sparse random graphs and up to twice as slow
    on grids. On large graphs it beats Dijkstra only when Dijkstra uses a
    library heap. The predicted
    gain, a factor of $log^(1 slash 3) n < 3$, is consumed by repeated
    relaxations that miss the cache. A shallower recursion than the paper
    prescribes, however, beat Dijkstra by up to 18 % on large random graphs.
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

Computing shortest paths from one source vertex to all others is one of the
oldest problems in algorithmics and a building block of routing, network
analysis and many other graph algorithms. For directed graphs with
non-negative real weights, Dijkstra's algorithm @dijkstra1959 combined with a
Fibonacci heap @fredman1987 runs in $O(m + n log n)$ time. For almost four
decades this bound was believed to be essentially optimal, because
Dijkstra's algorithm visits the vertices in sorted order and sorting needs
$Omega(n log n)$ comparisons.

In 2025, Duan et al. @duan2025 showed that this belief was wrong for sparse
graphs: their deterministic algorithm solves the problem in
$O(m log^(2 slash 3) n)$ time in the comparison–addition model. It does so
by never fully sorting the vertices. The result received the best paper
award at STOC 2025.

Our assignment is to verify this improvement experimentally. We compare
Duan et al.'s algorithm with Dijkstra's algorithm on three priority queues:
our own binary heap, written to be as fast as we could make it, and the
binary and Fibonacci heaps from the Boost.Heap library @boost-heap. We then
evaluate critically whether the asymptotic speedup shows up in practice.

Our contributions are:
+ implementations of Dijkstra's algorithm over three interchangeable
  priority queues, and of Duan et al.'s algorithm in two forms: a fast one
  for measurements and a readable one that records every step;
+ a web application that visualizes both algorithms step by step and runs
  benchmarks;
+ an experimental evaluation on generated graphs with up to
  $3 dot 10^6$ vertices, including an account of the optimizations the new
  algorithm needed and why it remains slower.

@sec:sssp defines the problem, @sec:classic recalls the classic algorithms
and @sec:barrier explains the sorting barrier. @sec:duan describes Duan et
al.'s algorithm, @sec:impl our implementation and @sec:guide how to use the
application. @sec:experiments presents the experiments and @sec:discussion
discusses them.

= The Single-Source Shortest Path Problem <sec:sssp>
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

Let $G = (V, E)$ be a directed graph with $n = |V|$ vertices and $m = |E|$
edges, and let $w: E -> RR_(>=0)$ assign a non-negative weight to every
edge. The weight of a path is the sum of the weights of its edges. For a
source $s in V$, the distance $d(v)$ is the smallest weight of a path from
$s$ to $v$, or $infinity$ if no such path exists. The single-source
shortest path (SSSP) problem asks for $d(v)$ for every $v in V$. Most
algorithms also return a predecessor $pi(v)$ for every reachable vertex,
which together form a shortest-path tree rooted at $s$.

All algorithms in this paper maintain a tentative distance $hat(d)(v)$,
initialized to $0$ for $s$ and $infinity$ otherwise. They only change it by
_relaxing_ an edge $(u, v)$:
$ hat(d)(v) <- min(hat(d)(v), hat(d)(u) + w(u, v)). $
Relaxation keeps the invariant $hat(d)(v) >= d(v)$, because $hat(d)(v)$
is always the weight of some path @cormen2022. The algorithms differ only in
the order in which they relax edges, and in how many times.

We work in the _comparison–addition model_: weights are real numbers, and an
algorithm may only add and compare them. This rules out tricks that use the
bits of the weights, such as bucketing or word-level parallelism, with which
integer-weight algorithms run in linear time on undirected graphs
@thorup1999. The lower bound in @sec:barrier and Duan et al.'s result are
both statements about this model.

Undirected graphs are handled as directed graphs with two opposite edges
for each undirected one. Negative weights are out of scope: neither Dijkstra
nor Duan et al. support them.

= Classic Algorithms <sec:classic>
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

The Bellman–Ford algorithm @bellman1958 @ford1956 relaxes every edge of the
graph in each of $n - 1$ rounds. Its correctness follows from a simple
induction: after round $i$, every vertex $v$ that has a shortest path with
at most $i$ edges has $hat(d)(v) = d(v)$. The last edge of such a path was
relaxed in round $i$, after its tail had become exact in round $i - 1$. A
shortest path is simple, so it has at most $n - 1$ edges, and $n - 1$ rounds
are enough. Each round costs $O(m)$, which gives $O(n m)$ in total.

Bellman–Ford needs no ordering of the vertices at all, and it even works with
negative weights. Its weakness is repetition: a vertex whose distance is
already final is relaxed again in every round. On a graph whose shortest
paths have few edges, however, a few rounds are cheap and already settle many
vertices. Duan et al. use exactly this: a small, fixed number of
Bellman–Ford rounds is a way to finish short paths without sorting anything.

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

Dijkstra's algorithm @dijkstra1959 keeps the vertices whose tentative
distance is finite but not yet final in a priority queue keyed by
$hat(d)$. It repeatedly extracts the vertex $u$ with the smallest key,
declares it _settled_ and relaxes all edges leaving $u$ (@alg:dijkstra).
Because weights are non-negative, any path to $u$ through a vertex that is
still in the queue weighs at least the current minimum, so $hat(d)(u)$ can
no longer improve and $hat(d)(u) = d(u)$.

#figure(
  kind: "algorithm",
  supplement: [Algorithm],
  caption: [Dijkstra's algorithm with decrease-key.],
  align(left, block(inset: (x: 4pt), text(size: 8.5pt)[
    $hat(d)(v) <- infinity$ for all $v$; $hat(d)(s) <- 0$; $Q <- {s}$ \
    *while* $Q != emptyset$ *do* \
    #h(1em) $u <- $ ExtractMin$(Q)$; mark $u$ settled \
    #h(1em) *for* $(u, v) in E$, $v$ not settled *do* \
    #h(2em) *if* $hat(d)(u) + w(u, v) < hat(d)(v)$ *then* \
    #h(3em) $hat(d)(v) <- hat(d)(u) + w(u, v)$; $pi(v) <- u$ \
    #h(3em) *if* $v in Q$ *then* DecreaseKey$(Q, v)$ *else* Insert$(Q, v)$
  ])),
) <alg:dijkstra>

Every vertex is inserted and extracted at most once, and every edge causes at
most one decrease-key. The running time is therefore
$ O(n dot (T_"insert" + T_"extract") + m dot T_"decrease"). $
With a binary heap @williams1964 all three operations take $O(log n)$, so
Dijkstra runs in $O((n + m) log n)$. A Fibonacci heap @fredman1987 makes
insert and decrease-key $O(1)$ amortized while extract-min stays
$O(log n)$ amortized, which gives $O(m + n log n)$. On sparse graphs, where
$m = O(n)$, both bounds are $O(n log n)$; the Fibonacci heap only helps
asymptotically when $m$ is much larger than $n$.

== Priority Queues in Practice
#outline-note[
  - Asymptotics vs. constants: Fibonacci heaps lose to simple heaps in
    practice (pointer chasing, poor locality) @larkin2014 @chen2007.
  - Design space of our own binary heap: implicit array, position index
    for decrease-key, arity, sift strategy. Which choices we made and why.
  - Boost.Heap variants used @boost-heap and their mutable-handle API.
]

Asymptotic bounds hide constant factors, and for priority queues these
factors are large. A binary heap stored implicitly in an array touches
neighbouring memory, its top levels stay in the cache, and its operations
are a few comparisons and moves. A Fibonacci heap allocates a node per
element, links nodes through pointers, and consolidates trees on every
extract-min; each of these steps is a potential cache miss. Empirical
studies have repeatedly found that simple array-based heaps beat Fibonacci
heaps in Dijkstra's algorithm on realistic inputs @chen2007 @larkin2014.

Our own heap is therefore a binary heap with these design choices:
- *Implicit array.* The heap is a `std::vector` of (vertex, key) pairs; the
  children of slot $i$ are $2i + 1$ and $2i + 2$.
- *Position table.* A vertex-indexed array stores each vertex's slot, so
  decrease-key finds the element in $O(1)$ and sifts it up in
  $O(log n)$. The vertex id doubles as the handle, so no handle objects are
  allocated.
- *Hole-based sifting.* Instead of swapping an element with its parent or
  child at every level, sifting moves a "hole" and writes the moving element
  once at the end, which halves the number of writes.
- *Reused buffers.* `clear()` resets only the positions of the elements
  still in the heap and keeps the allocated memory, so repeated benchmark
  runs allocate nothing.

The library baselines are Boost.Heap's `d_ary_heap` with arity 2 and
`fibonacci_heap` @boost-heap, both configured as _mutable_ so that they return
handles that support decrease-key. Both store elements in separately
allocated nodes reached through handles, which our heap avoids.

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

Dijkstra's algorithm extracts the vertices in non-decreasing order of their
distance. As a side effect, it sorts them. This connects it to sorting, and
a simple reduction shows that Dijkstra's algorithm cannot beat the sorting
lower bound. Given numbers $x_1, dots, x_n >= 0$, build a star: a source $s$
and edges $(s, v_i)$ of weight $x_i$. Running Dijkstra on it extracts
$v_1, dots, v_n$ in the order of $x_i$, so whatever priority queue it uses
has sorted the numbers. Any comparison-based sorting algorithm needs
$log_2 n! = Omega(n log n)$ comparisons in the worst case @cormen2022, so
Dijkstra's algorithm needs $Omega(n log n)$ time in the comparison–addition
model, regardless of the queue. With a Fibonacci heap it runs in
$O(m + n log n)$, so this is tight. This $n log n$ term is called the
_sorting barrier_.

The barrier is a statement about Dijkstra's algorithm, not about the SSSP
problem. The problem asks only for the distances, not for the order of the
vertices by distance. In the star above, the distances are just the $x_i$
themselves and can be written out in $O(n)$ time without comparing anything.
An algorithm that outputs distances without ever determining their complete
order is not bound by the sorting lower bound.

Dijkstra's algorithm is still the best possible algorithm _if_ the order is
part of the output. Haeupler et al. @haeupler2024 showed that, with a
suitable heap, it is even universally optimal for that task: no algorithm
does asymptotically better on any fixed graph. To beat it, an algorithm must
therefore give up the order.

Before 2025, the barrier had been broken only under extra assumptions:
Thorup's linear-time algorithm needs integer weights and an undirected graph
@thorup1999, and Duan et al. gave a randomized
$O(m sqrt(log n log log n))$ algorithm for undirected graphs with real
weights @duan2023. The directed, real-weighted case remained open.

= Duan et al.: Bounded Multi-Source Shortest Paths <sec:duan>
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

Duan et al. @duan2025 solve SSSP on directed graphs with non-negative real
weights in $O(m log^(2 slash 3) n)$ deterministic time. On sparse graphs this
is asymptotically faster than $O(m + n log n)$; precisely, it is faster
whenever $m = o(n log^(1 slash 3) n)$.

*Idea.* Dijkstra's algorithm keeps a _frontier_, the set of vertices in the
queue, and must find its minimum $n$ times. The frontier can hold
$Theta(n)$ vertices, and ordering them is what costs $log n$ per vertex.
Duan et al. shrink the frontier instead. If the shortest-path tree below a
frontier vertex is small, a few Bellman–Ford rounds finish that whole
subtree without any ordering. Only frontier vertices with large subtrees,
called _pivots_, need to be ordered, and there are few of them. Applying
this idea recursively, with a divide-and-conquer over distance ranges,
yields the algorithm.

*Bounded multi-source shortest paths.* The recursive procedure
$"BMSSP"(l, B, S)$ takes a level $l$, an upper bound $B$ and a set of
sources $S$ with $|S| <= 2^(l t)$. It must settle the vertices whose
shortest path passes through $S$ and whose distance is below $B$. It
returns a bound $B' <= B$ and the set $U$ of vertices it settled, all with
distance below $B'$. Either $B' = B$ and the task is done, or the call
stopped early after settling about $k 2^(l t)$ vertices, its _budget_. The
top-level call is $"BMSSP"(L, infinity, {s})$ with
$L = ceil(log n slash t)$, so the recursion is
$L approx log^(1 slash 3) n$ levels deep.

*FindPivots.* Each call first runs $k$ rounds of Bellman–Ford from $S$,
restricted to distances below $B$, and collects the set $W$ of vertices it
reached. If $W$ grows beyond $k |S|$, every source is kept as a pivot.
Otherwise, the vertices of $W$ that are complete form trees of tight edges
hanging from the sources, and only sources whose tree has at least $k$
vertices become pivots. Hence $|P| <= |W| slash k$, and the frontier
shrinks by a factor of $k$.

*The partial-order queue $D$.* The pivots go into a data structure $D$
(Lemma 3.3 of @duan2025) with three operations: Insert one key,
BatchPrepend many keys that are smaller than everything in $D$, and Pull the
$M = 2^((l - 1) t)$ smallest keys together with a bound separating them
from the rest. $D$ is a sequence of blocks of about $M$ keys; the blocks are
ordered, but the keys inside a block are not. Pull returns a block-sized
batch without sorting it, which is where the algorithm avoids the sorting
cost. The call then recurses on the batch with level $l - 1$, relaxes the
edges leaving the returned set $U_i$, and inserts or prepends the improved
vertices into $D$.

*Base case.* At level $0$, the call runs Dijkstra's algorithm from its
single source until it has settled $k + 1$ vertices or exhausted the bound.

*Parameters.* The paper sets $k = floor(log^(1 slash 3) n)$ and
$t = floor(log^(2 slash 3) n)$. The analysis then charges each vertex
$O(log^(2 slash 3) n)$ work, spread over $O(log^(1 slash 3) n)$ levels.

*Assumptions.* The analysis assumes that every vertex has constant degree,
which a standard transformation ensures (each vertex is replaced by a
zero-weight cycle with one vertex per incident edge, so $n$ becomes
$O(m)$). It also assumes that all paths have distinct lengths, so that the
tight edges form a forest. We discuss how our implementation handles both in
@sec:impl.

*Expectation.* On a graph with $m = Theta(n)$, the theoretical gain over
Dijkstra is a factor of $log n slash log^(2 slash 3) n = log^(1 slash 3) n$.
For $n = 10^6$ this is $19.9^(1 slash 3) approx 2.7$, and for
$n = 10^9$ only $3.1$. Any constant factor above about $3$ in the new
algorithm therefore cancels the gain for all graphs that fit in memory.
Every relaxation in both algorithms is a random memory access on large
graphs, and Duan et al. relax edges repeatedly: on every level the vertex
passes through, and in up to $k$ Bellman–Ford rounds. This makes a speedup
on real hardware unlikely, and the experiments test this expectation.

= Design and Implementation <sec:impl>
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

The application has two parts (@fig:architecture): a backend in C++20 that
implements the algorithms and serves a REST API, and a static web frontend
that visualizes algorithms and runs benchmarks through that API.

#figure(
  image("architecture.png", width: 65%),
  caption: [Layers of the backend.],
) <fig:architecture>

The backend has three layers, and a layer never depends on a layer above
it. The _domain_ layer holds the graph, the algorithms and the priority
queues, and does no I/O. The _application_ layer holds the use cases:
running a simulation, running a benchmark, generating graphs, and the
catalog of supported algorithm and queue combinations. The _API_ layer maps
HTTP requests to these use cases, validates the input and turns results into
JSON. It uses cpp-httplib @httplib as the HTTP server and nlohmann/json
@nlohmann-json for JSON.

The algorithms are C++ templates over the priority queue, so that every
queue operation can be inlined into the algorithm's loop. A benchmark
measures the algorithm together with its queue, and a virtual call per queue
operation would distort the comparison. At the same time, the API must
choose the algorithm and the queue at run time. Each template instantiation
therefore also implements a small virtual interface `IAlgorithm` (run,
distances, predecessors), and a factory maps the runtime choice to the
concrete instantiation. The virtual call happens once per run, not once per
operation.

== Graph Representation and Generators
#outline-note[
  - Adjacency list packed into CSR; why (locality, helped both algorithms).
  - Generator families (random, grid, complete), integer vs. float
    weights, deterministic seeds.
]

The graph is built as an adjacency list and then packed into compressed
sparse row (CSR) form: one array with all edges, sorted by their tail, and
one array of offsets. The edges of a vertex are then a contiguous slice,
reached with one memory access instead of two (the list header and its
separately allocated buffer). Profiling showed that 12.7 % of the
last-level cache misses of Duan et al.'s algorithm came from these headers;
switching to CSR made Dijkstra 8–12 % and Duan et al. 3–10 % faster.

The generator creates three families of graphs, all reproducible from a
seed:
- *random*: a random spanning tree rooted at vertex $0$, so that every
  vertex is reachable from the source, plus uniformly random edges up to the
  requested average out-degree;
- *grid*: a $sqrt(n) times sqrt(n)$ lattice with edges in both directions,
  which resembles a road network with a large diameter;
- *complete*: every ordered pair of vertices is an edge, the densest case.

Weights are drawn uniformly from $[1, 100]$, either as integers or as reals.
Integer weights produce many vertices with equal distances, which matters
for Duan et al.'s algorithm (@sec:impl-duan).

== Dijkstra and the Priority Queues
#outline-note[
  - The `PriorityQueue` concept as the shared contract.
  - Custom binary heap: concrete optimizations and their measured effect.
  - Boost binary and Fibonacci heap wrappers.
  - Two execution paths: step-by-step state machine for visualization,
    tight `runFast()` loop for benchmarks.
]

All queues satisfy one C++20 concept, `PriorityQueue`: `push` returns a
handle, `pop` returns the minimum, `decreaseKey` takes a handle and a new
key, and `clear` empties the queue. Dijkstra's algorithm is written once
against this concept. The Boost heaps are wrapped in thin adapters; because
Boost's heaps are max-heaps, the adapters use a comparator with `>`.

Dijkstra's algorithm inserts a vertex only when it is first reached and
uses decrease-key afterwards, so the queue never holds more than one entry
per vertex (@alg:dijkstra). The implementation has two execution paths that
share the relaxation code. The visualizer uses a fine-grained state machine
in which each step (extract a vertex, examine an edge, relax it, settle a
vertex) emits one event. Benchmarks use `runFast()`, a tight loop with no
events. Event emission is a template parameter: for benchmarks it is a type
whose `enabled` flag is `false`, and `if constexpr` removes all event code
at compile time.

== Duan et al. <sec:impl-duan>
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

Duan et al.'s algorithm exists in two implementations that make the same
decisions. `Duan<Q>` is the fast one that benchmarks run. `SteppedDuan` is
a readable version with plain containers (a `std::map` as $D$) that records
every step of the recursion for the visualizer. Tests check that both
compute the same distances. In both, the template parameter `Q` is the heap
of the base case only; $D$ is not interchangeable.

*Recursion and memory.* At most one call per level is active at any time.
Each level therefore owns one preallocated $D$ and its scratch buffers, and
a call only resets them. With $n = 10^6$ the recursion has
$L = 3$ levels ($k = 2$, $t = 7$), so this costs a few arrays of size $n$.

*The queue $D$.* Our `BatchQueue` follows Lemma 3.3 of @duan2025. Blocks
created by BatchPrepend form a sequence $D_0$; blocks filled by Insert form
a sequence $D_1$ ordered by their upper bounds, found by binary search. A
block that grows beyond $M$ keys is split at its median, found with
`nth_element`. Pull takes front blocks of both sequences until it has at
least $M$ candidates and selects the $M$ smallest, again with
`nth_element`, without sorting.

*Ties.* The paper assumes that all path lengths are distinct. Taken
literally, the algorithm can loop forever when they are not: a base case
whose source shares its distance with other vertices returns an empty set,
and the source is prepended again and again. We never split a group of
equal keys: Pull returns all keys equal to the largest one it takes, the
base case settles whole groups, and all bounds are strict. A second
consequence of ties is that tight edges form a DAG rather than a forest, so
a vertex can count towards the trees of several sources in FindPivots. This
only adds pivots and keeps the algorithm correct, but the bound
$|P| <= |W| slash k$ may be exceeded. Ties also made the median split
lopsided: with integer weights, a block full of equal keys could not be
split at all, and was re-split on almost every insert. A split now puts the
group of keys equal to the median on the side that balances better, and
delays the next attempt when the result is still lopsided. This was the
largest single optimization (32 % faster on integer weights).

*Stale entries.* When a lower level improves a vertex's distance, an upper
level's $D$ may still hold the vertex with its old key. Like the paper, we
leave such entries in place. A vertex that has been settled is marked with a
1-bit flag, and Pull drops marked vertices from its batch. Erasing a settled
vertex from the $D$ of every level instead cost $L$ cache misses per vertex.

*Sets in $O(1)$.* The algorithm repeatedly builds and discards vertex sets:
$W$, the vertices of one Bellman–Ford round, the vertices of one base case.
We stamp each vertex with an epoch number; a vertex is in the set when its
stamp equals the current epoch, and incrementing the epoch empties the set.
The stamps, the distance and the predecessor of a vertex share one 32-byte
record, so a relaxation touches a single cache line per vertex.

*Constant degree.* We do not apply the constant-degree transformation. Our
sparse graphs have a small average degree already, and the transformation
would multiply the number of vertices by the average degree, which would
only make the algorithm slower in practice.

== Correctness
#outline-note[
  - Unit tests per component; every benchmark checks all variants against
    the reference distances.
  - Forcing deep recursion on small graphs with small $k$, $t$.
]

The backend has unit tests (GoogleTest @googletest) for the heap, the
`BatchQueue`, both algorithms, the services and the API. On small graphs
the default parameters barely recurse, so the tests also run with small
parameters such as $k = 2$, $t = 1$, which force many levels, early stops
and FindPivots overflows. They compare Duan et al.'s distances with
Dijkstra's on random, grid and complete graphs, directed and undirected,
with real weights and with integer weights from ${0, dots, 3}$, which create
many equal distances and zero-weight cycles. Further tests check that the
fast and the readable implementation agree with all three heaps. Every
benchmark run also compares the distances of all variants with the first
variant and reports any mismatch.

= User Guide <sec:guide>
#outline-note[
  - Build and run (CMake, Boost.Heap dependency, Linux only); starting the
    backend and serving the frontend.
  - Visualize mode: choosing graph, algorithm, queue; playback controls;
    what the canvas and HUD show for Dijkstra and for Duan's call stack.
    Screenshot `docs/screenshots/visualize-light.png`.
  - Benchmark mode: sweep settings, progress, stop, chart.
    Screenshot `docs/screenshots/benchmark-light.png`.
  - Parameter files (export/import) and the result and chart exports that
    the experiments use.
  - REST API in brief (endpoint table).
]

*Build and run.* The backend needs Linux, a C++20 compiler, CMake and the
header-only Boost.Heap library; CMake downloads the remaining dependencies
on the first configure. @lst:build builds and tests the backend, then
starts it together with a static server for the UI.

#listing()[
  ```sh
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build
  ctest --test-dir build
  ./build/backend/shortest_path_backend --port 8080
  python3 -m http.server 5173 -d frontend
  ```
][Building, testing and starting the backend and the UI.] <lst:build>

The UI is then available at `http://127.0.0.1:5173` and talks to the API
at `http://127.0.0.1:8080/api`. It has two views.

*Visualize* (@fig:visualize) runs one algorithm on a small graph (up to
2,000 vertices) and plays it back step by step. The graph can be generated
(random, grid or complete) or drawn by hand: tools add vertices, connect
them with weighted edges and delete them, and every edit can be undone.
Tiles select the algorithm and the priority queue; for Duan et al., sliders
set $k$ and $t$, defaulting to $k = 2$, $t = 1$ so that even a small graph
recurses. After every edit, the backend recomputes the whole trace, and the
player steps through it forwards and backwards, seeks, or plays it at up to
eight steps per second. The canvas colours settled vertices and the
shortest-path tree; a side panel shows the queue and the distance table,
and for Duan et al. also the stack of recursive calls with their bounds,
sources, pivots and the current batch.

#figure(
  image("screenshots/visualize-light.png", width: 100%),
  placement: top,
  scope: "parent",
  caption: [The Visualize view during a run of Duan et al.'s algorithm.],
) <fig:visualize>

*Benchmark* (@fig:benchmark) sweeps either the number of vertices at a
fixed average degree or the degree at a fixed size. The user selects the
graph family, weights, the algorithm and queue variants and the number of
repetitions. Each sweep point is one request, so the chart fills in as
results arrive and a run can be stopped. The chart shows the median, mean
or minimum time, either in milliseconds or normalized per edge or per
$m + n log_2 n$. Repetitions can run in parallel on several cores for a
quick preview, but such timings are inflated and are not used in this paper.

Every setting of the form can be exported to a _parameter file_ (JSON) and
imported again, so a benchmark can be repeated exactly. A run is named, and
its exports are named after it: the measurements as CSV or JSON (the JSON
also contains the parameters, so it can be imported as well) and the chart
as SVG or PNG. The chart files are drawn at a fixed size in the current
theme. All benchmark figures in @sec:experiments are such exports, and their
parameter files are in `docs/benchmarks/`.

#figure(
  image("screenshots/benchmark-light.png", width: 100%),
  placement: top,
  scope: "parent",
  caption: [The Benchmark view.],
) <fig:benchmark>

*REST API.* The frontend uses the endpoints in @tab:api; all bodies are
JSON.

#figure(
  table(
    columns: 3,
    align: left,
    table.header[Method][Path][Purpose],
    [GET], [`/api/health`], [liveness check],
    [GET], [`/api/algorithms`], [algorithms, queues, combinations],
    [GET], [`/api/graphs/generators`], [graph families],
    [POST], [`/api/graphs/generate`], [generate a small graph],
    [POST], [`/api/simulations`], [step trace of one run],
    [POST], [`/api/benchmarks`], [timings of a sweep point],
  ),
  caption: [REST API endpoints],
) <tab:api>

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

Two programs produced the measurements. The size and density experiments
(@sec:e-queues to @sec:e-density) ran in the application's Benchmark view
(@sec:guide). Each run has a parameter file in `docs/benchmarks/`
(`<name>.params.json`), and the measurements and the chart exported from
that run lie next to it (`<name>.csv`, `<name>.json`, `<name>.svg`); the
figures in this section are those exported charts. Importing a parameter
file into the application repeats the run. The parameter sweep in
@sec:e-params needs Duan et al.'s $k$ and $t$, which the benchmark API does
not expose, so it ran in a small program that links the same code
(`tools/experiments/`); its results are in `docs/data/`.

All measurements ran on one laptop with an Intel Core i7-11370H
(4 cores, 8 threads, up to 4.8 GHz, 12 MB L3 cache) under Linux, with the
backend compiled by GCC 16 in a Release build (`-O3`). Benchmarks run in the
backend's sequential mode: a single worker thread pinned to its own
physical core, away from CPU 0, which handles most interrupts. Each variant
first performs one untimed warm-up run, which also allocates all buffers,
and then ten timed runs (five in `tools/experiments/`); we report the
median. Neither graph generation nor HTTP and JSON handling is timed.
Every variant's distances are compared with those of the first variant;
they matched in all runs.

Repeated measurements of the same configuration differ by about
3–5 % (turbo frequency and temperature), and more for runs shorter than
about 10 ms. Differences below this level are noise, and we compare variants
through ratios measured in the same run. A first round of the application
runs with five repetitions contained one clear outlier (Dijkstra 50 %
slower than its neighbours at $10^5$ vertices), so we repeated all of them
with ten.

All graphs are generated from seed $42$, with source vertex $0$. Random
graphs have average out-degree $4$ and grids have edges in both directions,
so both have $m approx 4 n$; weights are drawn from $[1, 100]$. Every run
times all six variants: Dijkstra's algorithm and Duan et al.'s algorithm,
each with our binary heap and the two Boost heaps.

== Experiment 1: Priority Queues for Dijkstra <sec:e-queues>
#outline-note[
  - Custom binary heap vs. Boost binary vs. Boost Fibonacci across graph
    sizes and densities. Expected vs. observed ranking @larkin2014.
]

@tab:queues lists Dijkstra's running time with the Boost heaps relative to
our heap. Our binary heap is the fastest in every configuration we
measured; only on large grids does Boost's binary heap come within noise
(factor $1.01$–$1.08$). The Boost Fibonacci heap is consistently about twice
as slow as our heap on sparse graphs (factor $1.8$–$2.5$ from $3 dot 10^4$
vertices on), as expected from
its pointer-based structure @larkin2014.

The Boost binary heap behaves less predictably. On grids it is at most
11 % slower than ours from $10^5$ vertices on, but on large random graphs it
is $2.0$ to $3.4$ times slower and falls behind even the Fibonacci heap. In
its mutable configuration, Boost stores the elements in a linked list and
the heap array holds iterators into it, so each comparison follows a
pointer to a node that may be anywhere in memory. On a grid, the frontier
stays small (about $sqrt(n)$ vertices) and those nodes stay in the cache;
on a random graph the frontier is a large fraction of $n$ and they do not.
Our heap stores the keys directly in the array.

The Fibonacci heap comes closest to our heap on complete graphs (factor
$1.10$–$1.28$ for $n >= 1000$), where $m = n^2$ and the cheap
decrease-key pays off. It still does not win.

#figure(
  table(
    columns: 5,
    align: (left, right, right, right, right),
    table.header[Graph][$n$][Custom \ (ms)][Boost bin. \ (×)][Boost Fib. \ (×)],
    [random, int], [$9.8 dot 10^4$], [31.9], [1.50], [2.23],
    [random, int], [$9.6 dot 10^5$], [643], [2.01], [2.08],
    [random, int], [$3 dot 10^6$], [2089], [2.29], [2.24],
    [random, real], [$9.6 dot 10^5$], [640], [2.50], [1.99],
    [random, real], [$3 dot 10^6$], [2185], [3.36], [2.44],
    [grid], [$9.6 dot 10^5$], [170], [1.01], [1.89],
    [grid], [$3 dot 10^6$], [531], [1.08], [1.98],
    [complete], [$2000$], [7.1], [1.12], [1.28],
  ),
  caption: [Dijkstra's algorithm: median time with our heap, and the Boost heaps relative to it],
) <tab:queues>

== Experiment 2: Dijkstra vs. Duan et al. by Graph Size
#outline-note[
  - Running time vs. $n$ for sparse random and grid graphs, normalized by
    $m log n$ and $m log^(2 slash 3) n$ to make the asymptotic trend
    visible.
]

@fig:scaling-random-int to @fig:scaling-grid show all six variants on
graphs from $10^4$ to $3 dot 10^6$ vertices, and @tab:scaling compares
Dijkstra's algorithm and Duan et al.'s algorithm, both with our heap. Duan et
al. are slower at every size: on random graphs by 11–36 % from $10^5$
vertices on, on grids by 43–92 %, and by more on the smallest graphs, where
the recursion's fixed costs dominate. Duan et al. with the Boost heaps are
within 5 % of Duan et al. with our heap from $3 dot 10^5$ vertices on,
because the heap is only used in the base case, which settles at most
$k + 1$ vertices per call. In the charts, the three Duan lines therefore
lie on top of each other.

#figure(
  image("benchmarks/scaling-random-int.svg", width: 100%),
  placement: top,
  scope: "parent",
  caption: [Median running time on random graphs with integer weights, both axes logarithmic. Exported from the Benchmark view; parameters, measurements and chart in `docs/benchmarks/scaling-random-int.*`.],
) <fig:scaling-random-int>

#figure(
  image("benchmarks/scaling-random-float.svg", width: 100%),
  placement: top,
  scope: "parent",
  caption: [Median running time on random graphs with real weights. Exported from the Benchmark view; parameters, measurements and chart in `docs/benchmarks/scaling-random-float.*`.],
) <fig:scaling-random-float>

#figure(
  image("benchmarks/scaling-grid.svg", width: 100%),
  placement: top,
  scope: "parent",
  caption: [Median running time on grids with integer weights. Exported from the Benchmark view; parameters, measurements and chart in `docs/benchmarks/scaling-grid.*`.],
) <fig:scaling-grid>

#figure(
  table(
    columns: 5,
    align: (right, right, right, right, right),
    table.header[$n$][Dijkstra \ (ms)][Duan \ (ms)][Duan / \ Dijkstra][$L$],
    table.cell(colspan: 5, align: center)[_random, integer weights_],
    [$9.8 dot 10^4$], [31.9], [36.0], [1.13], [3],
    [$3.1 dot 10^5$], [166], [202], [1.22], [4],
    [$9.6 dot 10^5$], [643], [716], [1.11], [3],
    [$3 dot 10^6$], [2089], [2847], [1.36], [4],
    table.cell(colspan: 5, align: center)[_random, real weights_],
    [$9.8 dot 10^4$], [30.4], [34.9], [1.15], [3],
    [$3.1 dot 10^5$], [152], [188], [1.24], [4],
    [$9.6 dot 10^5$], [640], [757], [1.18], [3],
    [$3 dot 10^6$], [2185], [2782], [1.27], [4],
    table.cell(colspan: 5, align: center)[_grid, integer weights_],
    [$9.8 dot 10^4$], [13.7], [25.4], [1.85], [3],
    [$3.1 dot 10^5$], [46.0], [88.2], [1.92], [4],
    [$9.6 dot 10^5$], [170], [243], [1.43], [3],
    [$3 dot 10^6$], [531], [855], [1.61], [4],
  ),
  caption: [Dijkstra vs. Duan et al. (both with our heap) by graph size; $L$ is the recursion depth],
) <tab:scaling>

If the theory described the running time, the ratio Duan / Dijkstra would
fall slowly as $n$ grows, by the factor $log^(1 slash 3) n$, which changes
from $2.55$ to $2.78$ over the range of @tab:scaling. No such trend is
visible. Instead, the ratio follows the recursion depth
$L = ceil(ceil(log_2 n) slash t)$: in all three families it is higher at
$3.1 dot 10^5$ and $3 dot 10^6$ vertices, where the recursion has four
levels, than at the neighbouring sizes with three. Every level relaxes the
edges of the vertices passing through it again, and an extra level costs
more than the slowly growing $log n$ of Dijkstra's heap.

Normalizing by the theoretical bounds shows the same from the other side.
On grids, Dijkstra's time per $m log_2 n$ is constant ($2.0$–$2.2$ ns over
the whole range), exactly as its analysis predicts. On random graphs it
grows from $4.7$–$4.9$ ns at $10^5$ vertices to $8.1$–$8.5$ ns at
$3 dot 10^6$: once the
vertex records and edges no longer fit in the 12 MB L3 cache (between $10^5$
and $3 dot 10^5$ vertices), each relaxation becomes a cache miss, and the
time per operation nearly doubles. Duan et al.'s time per
$m log^(2 slash 3) n$ grows from $13.7$–$14.1$ to $30.0$–$30.7$ ns on random
graphs. Both cost models are
dominated by memory accesses, not by the comparisons that the analysis
counts.

== Experiment 3: Graph Families and Density <sec:e-density>
#outline-note[
  - Sparse vs. dense; integer weights (many ties) vs. float weights;
    grid. Where Duan is closest to Dijkstra and why.
]

The new algorithm is asymptotically better only on sparse graphs, so we
varied the average degree of random graphs with $10^5$ vertices and real
weights (@fig:density, @tab:density). As expected, the gap widens with
density: Duan et al. are 4–32 % slower at degree 2–8, twice as slow at
degree 32 and 64, and $2.2$ to $3.3$ times as slow on complete graphs with
250 to 2,000 vertices. Dijkstra's algorithm becomes _cheaper_ per edge as
the density grows, because more edges are scanned per extracted vertex and
most relaxations fail without touching the heap. Duan et al. scan edges
repeatedly in the Bellman–Ford rounds, so their cost per edge falls much
less.

#figure(
  image("benchmarks/density-random-float.svg", width: 100%),
  placement: top,
  scope: "parent",
  caption: [Median running time on random graphs with $10^5$ vertices and real weights, by average degree. Exported from the Benchmark view; parameters, measurements and chart in `docs/benchmarks/density-random-float.*`.],
) <fig:density>

#figure(
  table(
    columns: 4,
    align: (right, right, right, right),
    table.header[Degree][Dijkstra \ (ms)][Duan \ (ms)][Duan / \ Dijkstra],
    [2], [24.5], [25.5], [1.04],
    [4], [32.1], [35.9], [1.12],
    [8], [42.0], [55.4], [1.32],
    [16], [48.6], [79.7], [1.64],
    [32], [65.8], [130], [1.98],
    [64], [84.9], [172], [2.02],
    [complete#super[a]], [7.1], [21.4], [3.00],
  ),
  caption: [Random graphs with $10^5$ vertices and real weights, by average degree. #super[a]$n = 2000$, from `scaling-complete-float`],
) <tab:density>

Integer weights from $[1, 100]$ give many vertices with equal distances.
In the final implementation they cost Duan et al. no more than real weights
do (@tab:scaling); at $9.6 dot 10^5$ vertices the ratio is $1.11$ against
$1.18$. This was not always the case: before splits in $D$ handled ties,
integer weights made Duan et al. 42 % slower than real weights
(@sec:time).

Grids are the worst case for Duan et al.: their ratio is $1.4$–$1.9$, even
though they are just as sparse as the random graphs. A grid has a large
diameter, so its shortest paths have many edges and its shortest-path tree
is deep and narrow. Dijkstra's frontier stays small (about $sqrt(n)$), so
its heap fits in the cache and is cheap. This takes away exactly what Duan
et al. save: the cost of a large frontier.

== Experiment 4: Parameters $k$ and $t$ <sec:e-params>
#outline-note[
  - Sensitivity to $k$, $t$ around the paper's defaults.
]

The analysis fixes $k = floor(log^(1 slash 3) n)$ and
$t = floor(log^(2 slash 3) n)$, which gives $k = 2$, $t = 7$ for
$n = 10^6$. The constants hidden in the $O$ do not depend on these choices
in the analysis, but they do in practice. @tab:params shows the running
time on a random graph with $10^6$ vertices and real weights for other
values; Dijkstra takes 632 ms on the same graph.

#figure(
  table(
    columns: 7,
    align: right,
    table.header[$k$ \\ $t$][2][3][5][7][10][14],
    [$L$], [10], [7], [4], [3], [2], [2],
    [1], [3070], [2382], [1553], [1380], [1297], [6934],
    [2], [1073], [960], [739], [*725*], [516], [3202],
    [3], [971], [889], [736], [717], [536], [6007],
    [4], [985], [919], [760], [724], [552], [9718],
    [6], [1024], [928], [773], [734], [611], [18983],
  ),
  caption: [Duan et al. in ms for various $k$ and $t$; random graph, $n = 10^6$, real weights. Bold: the paper's defaults. Dijkstra: 632 ms],
) <tab:params>

Three effects are visible. First, $k = 1$ is much slower than any other
value: FindPivots then keeps every source with an outgoing tight edge as a
pivot, so the frontier is not reduced at all. Second, for $k >= 2$ the
time depends mostly on the number of levels $L$: fewer levels mean fewer
repeated relaxations. Third, $t = 14$ collapses. With two levels, the
lower level's $D$ pulls batches of $M = 1$ while it holds up to
$k dot 2^14$ entries, so it consists of tens of thousands of one-entry
blocks; we believe that inserting into this block sequence, which our
implementation keeps in a vector, then dominates.
// TODO verify the t = 14 explanation with a profile.

The surprising cell is $t = 10$ ($L = 2$): there, Duan et al. are _faster_
than Dijkstra, by up to 18 %. We repeated this configuration on other
graphs (@tab:twolevel). With two levels, Duan et al. beat Dijkstra on
random graphs with real weights at $10^6$ and $3 dot 10^6$ vertices (by 18 %
and 15 %), roughly tie on random graphs with integer weights, and still
lose on grids and on small graphs.

#figure(
  table(
    columns: 5,
    align: (left, right, right, right, right),
    table.header[Graph][$n$][Dijkstra][Duan, \ default][Duan, \ $L = 2$],
    [random, int], [$10^5$], [25.8], [34.6], [29.4],
    [random, int], [$10^6$], [630], [730], [600],
    [random, int], [$3 dot 10^6$], [2140], [2844], [2265],
    [random, real], [$10^5$], [31.0], [37.2], [35.6],
    [random, real], [$10^6$], [649], [738], [*531*],
    [random, real], [$3 dot 10^6$], [2215], [2842], [*1876*],
    [grid], [$10^5$], [13.6], [25.0], [31.2],
    [grid], [$10^6$], [163], [243], [267],
    [grid], [$3 dot 10^6$], [534], [866], [860],
  ),
  caption: [Duan et al. with the default parameters and with $t = ceil(ceil(log_2 n) slash 2)$, which gives $L = 2$ ($k$ unchanged); times in ms],
) <tab:twolevel>

This result has to be read with care. It does not confirm the asymptotic
claim: $t approx (log n) slash 2$ is far from the parameters of the
analysis, and with them the algorithm is no longer
$O(m log^(2 slash 3) n)$. What it shows is that a shallow recursion with
batched, unsorted pulls can beat a binary heap on large random graphs,
where Dijkstra's heap no longer fits in the cache. We have not analysed
the cause in detail.
// TODO profile the L = 2 configuration (cache misses, edge visits).

== Experiment 5: Where the Time Goes <sec:time>
#outline-note[
  - Operation counters (relaxations, comparisons, queue operations) vs.
    the theoretical bounds; phase timings (FindPivots, base case, $D$);
    cache misses.
  - Optimization steps and their effect (table from
    `docs/speed_progress.md`).
]

Our first working version of Duan et al. was twice as slow as Dijkstra.
@tab:progress summarizes the optimizations that brought it to within
12–19 % on random graphs at $10^6$ vertices; `docs/speed_progress.md`
describes each step with its evidence. These were measured with
`tools/speed/measure.sh` in one session, against the same Dijkstra
baseline.

#figure(
  table(
    columns: 3,
    align: (left, right, right),
    table.header[Step][Duan \ (ms)][Duan / \ Dijkstra],
    [divide and conquer, heap as $D$], [1386], [2.04],
    [+ FindPivots], [911], [1.33],
    [+ `BatchQueue` as $D$], [1162], [1.72],
    [+ balanced splits under ties], [792], [1.17],
    [+ completion flag], [782], [1.16],
    [+ four cache-layout steps#super[a]], [768], [1.13],
    [+ CSR adjacency#super[b]], [745], [1.19],
  ),
  caption: [Optimization steps; random graph, $n = 10^6$, integer weights. #super[a]no measurable change each. #super[b]Dijkstra also became 8 % faster],
) <tab:progress>

The two big steps were algorithmic. FindPivots reduced the vertices that
pass through $D$: only 0.1–8 % of the sources remain pivots. Balanced
splits removed a pathology caused by ties: with integer weights, a block of
$D$ full of equal keys was split again on almost every insert, moving 56
entries per insert instead of about one.

The remaining steps targeted memory access. They show a pattern:
removing instructions or redundant edge visits (for example, a pivot search
that scanned one vertex too many) brought no measurable gain, because the
data they touched was already in the cache. Only removing _cold_ cache
misses helped. A cache simulation with callgrind at $10^6$ vertices
(@tab:callgrind) explains why the remaining gap is hard to close: Duan et
al. execute only 8 % more instructions than Dijkstra but cause 51 % more
last-level cache misses.

#figure(
  table(
    columns: 4,
    align: (left, right, right, right),
    table.header[][Instructions][LL misses][Mispredicts],
    [Dijkstra], [724 M], [8.7 M], [12.3 M],
    [Duan], [782 M], [13.2 M], [11.9 M],
  ),
  caption: [Callgrind with cache simulation, one run, $n = 10^6$ (before CSR)],
) <tab:callgrind>

Most of these misses come from relaxations. Per run, Duan et al. visit
about $1.1 m$ edges when relaxing from completed sets ($2.1 m$ on the
grid), $1.05 m$ in the Bellman–Ford rounds and up to $m$ in the pivot
search, whereas Dijkstra visits each edge once. Phase timings on the random
graph attribute about 320 ms to FindPivots, 350 ms to relaxing edges out of
completed sets (including inserts into $D$), 55 ms to Pull and 4 ms to the
base case. The part that the theory improves, ordering the frontier, is the
smallest one.

= Discussion <sec:discussion>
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

*Is the speedup real?* Asymptotically, yes; the result is a proof. In our
experiments, with the paper's parameters, no: Duan et al.'s algorithm is
11–36 % slower than Dijkstra's algorithm with a good binary heap on sparse
random graphs, 43–92 % slower on grids, and more on dense graphs. The ratio
shows no trend towards a crossover up to $3 dot 10^6$ vertices; it follows
the depth of the recursion instead.

*Why not?* The theoretical gain is a factor of $log^(1 slash 3) n$, which
is below $3$ for any graph that fits in memory. The analysis counts
comparisons, but on large graphs neither algorithm is limited by
comparisons. Dijkstra's heap is cheap because its top levels stay in the
cache, and both algorithms spend most of their time on cache misses when
they touch a vertex or its edges. Duan et al. save comparisons in the heap
but pay for it with repeated relaxations, two to three times as many edge
visits, and each extra visit to a cold vertex costs as much as many heap
comparisons. A constant factor of 3 is easily lost this way.

*Where does it come close?* The best case for Duan et al. is a large sparse
random graph, where Dijkstra's frontier is large and its heap no longer fits
in the cache. With a shallow recursion ($L = 2$), Duan et al. even beat
Dijkstra there by 15–18 %. This configuration lies outside the
parameters of the analysis, so it is evidence that the algorithm's ideas
(bounded frontier, unsorted batches) can pay off in practice, not evidence
for the $O(m log^(2 slash 3) n)$ bound.

*Assumptions in practice.* The paper assumes constant degree and distinct
path lengths. We skipped the constant-degree transformation, which would
have multiplied $n$ by the average degree; our graphs already have a small
average degree. Ties turned out to matter more: a literal implementation
does not terminate on graphs with equal distances, and a naive one is 42 %
slower on them.

*The library question.* The choice of priority queue matters as much as
the choice of algorithm. Dijkstra with Boost's binary heap is two to three
times slower than with ours on large random graphs, so a comparison against
library heaps alone would have shown Duan et al. as clearly faster.
Conversely, Duan et al. hardly depend on the heap at all.

*Threats to validity.* All measurements come from one laptop; a machine
with a larger cache or different memory latency may move the numbers. We
only used generated graphs; real road networks resemble our grids more than
our random graphs. Each configuration was run five times with one seed.
Finally, Dijkstra's algorithm has had sixty years of engineering, while our
implementation of Duan et al. is the work of a few weeks; a better
implementation may close part of the gap, but the repeated edge visits are
part of the algorithm itself.

= Conclusion
#outline-note[
  - Answer to the assignment in two or three sentences, plus future work.
]

We implemented Dijkstra's algorithm with three priority queues and the
recent algorithm of Duan et al., which breaks the sorting barrier for
directed SSSP. With the parameters from the paper, the new algorithm is
slower than Dijkstra's algorithm with our binary heap on every graph we
measured, by 11–36 % on sparse random graphs and more on grids and dense
graphs. On large graphs it beats Dijkstra only when Dijkstra uses a
library heap: either Boost heap on random graphs, and the Fibonacci heap on
grids. The
theoretical gain of $log^(1 slash 3) n < 3$ is smaller than the constant
factors that come from repeated, cache-missing relaxations. A shallow
two-level recursion, outside the analysed parameters, beat Dijkstra by up
to 18 % on large random graphs with real weights.

Future work: profile the two-level configuration, measure on real road
networks and on a machine with a different cache hierarchy, and try a
$D$ whose block sequence does not degrade for small batches.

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

#figure(
  table(
    columns: 3,
    align: left,
    table.header[Library][Licence][Used for],
    [Boost.Heap @boost-heap], [BSL-1.0], [binary and Fibonacci heap baselines],
    [cpp-httplib 0.67 @httplib], [MIT], [HTTP server],
    [nlohmann/json 3.12 @nlohmann-json], [MIT], [JSON parsing and output],
    [GoogleTest 1.14 @googletest], [BSD-3-Clause], [unit tests],
    [Cytoscape.js 3.30 @cytoscape2016], [MIT], [graph drawing in the UI],
    [charged-ieee @charged-ieee], [MIT-0], [template of this paper],
  ),
  caption: [Third-party software],
) <tab:libs>

The algorithms follow the descriptions in the cited papers
@dijkstra1959 @duan2025 and textbook @cormen2022; we did not use any
existing implementation of Duan et al.'s algorithm. All graphs used in the
experiments are generated by our own generator from fixed seeds. The
parameter files, measured results and charts of the application's benchmarks
are in `docs/benchmarks/`, and the results of `tools/experiments/` in
`docs/data/`.
