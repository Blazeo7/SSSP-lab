#import "@preview/charged-ieee:0.1.3": ieee
#import "@preview/lovelace:0.3.1": pseudocode-list

// Unfinished work: a loud box so it cannot be missed in the PDF. Remove each
// one once its item is done.
#let todo(body) = block(
  width: 100%,
  inset: 7pt,
  radius: 3pt,
  fill: rgb("#fff1f0"),
  stroke: 1.5pt + rgb("#d0021b"),
  text(fill: rgb("#a00010"), [*TODO:* #body]),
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
    Duan et al. recently published the first algorithm for single-source
    shortest paths on directed graphs with real weights that is
    asymptotically faster than Dijkstra's algorithm on sparse graphs. It
    breaks the so-called sorting barrier, which stood for decades. We
    implemented it, together with Dijkstra's algorithm on three priority
    queues (our own binary heap and the Boost binary and Fibonacci heaps).
    We compared them on generated graphs with up to $3 dot 10^6$ vertices.
    With the parameters from the paper, the new algorithm is 15--27 % slower
    than Dijkstra's algorithm with our heap on sparse random graphs, and up
    to twice as slow on grids. On a second machine with a larger cache, it
    was up to 9 % faster on mid-sized random graphs, but still 19 % slower
    at $3 dot 10^6$ vertices. The expected gain is a factor of
    $log^(1 slash 3) n < 3$. Repeated relaxations that miss the cache cost
    more than this gain. However, with a less deep recursion than the paper
    uses, the new algorithm beat Dijkstra by up to 18 % on large random
    graphs.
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

Finding the shortest paths from one source vertex to all other vertices is
one of the oldest problems in algorithms. Routing, network analysis and many
other graph algorithms depend on it. For directed graphs with non-negative
real weights, Dijkstra's algorithm @dijkstra1959 with a Fibonacci heap
@fredman1987 runs in $O(m + n log n)$ time. For almost forty years, people
believed that this was the best possible bound. The reason was that
Dijkstra's algorithm visits the vertices in sorted order, and sorting needs
$Omega(n log n)$ comparisons.

In 2025, Duan et al. @duan2025 showed that this is not true for sparse
graphs. Their deterministic algorithm solves the problem in
$O(m log^(2 slash 3) n)$ time in the comparison–addition model. It does this
by never fully sorting the vertices. The paper won the best paper award at
STOC 2025.

Our task is to test this improvement with experiments. We compare Duan et
al.'s algorithm with Dijkstra's algorithm on three priority queues: our own
binary heap, which we made as fast as we could, and the binary and Fibonacci
heaps from the Boost.Heap library @boost-heap. Then we check critically
whether the theoretical speedup appears in practice.

Our contributions are:
+ implementations of Dijkstra's algorithm with three interchangeable
  priority queues, and of Duan et al.'s algorithm in two versions: a fast
  one for measurements and a readable one that records every step;
+ a web application that shows both algorithms step by step and runs
  benchmarks;
+ experiments on generated graphs with up to $3 dot 10^6$ vertices. We also
  describe the optimizations that the new algorithm needed and explain why
  it is still slower.

@sec:sssp defines the problem, @sec:classic describes the classic algorithms
and @sec:barrier explains the sorting barrier. @sec:duan describes Duan et
al.'s algorithm, @sec:impl our implementation and @sec:guide how to use the
application. @sec:experiments presents the experiments and @sec:discussion
discusses the results.

= The Single-Source Shortest Path Problem <sec:sssp>

In the single-source shortest path (SSSP) problem, we look for the shortest
paths from one vertex to all other vertices of a graph. Formally, let
$G = (V, E)$ be a directed graph with $n = |V|$ vertices and $m = |E|$
edges, and let $w: E -> RR_(>=0)$ give every edge a non-negative weight. The
weight of a path is the sum of the weights of its edges. For a source
$s in V$, the distance $d(v)$ is the smallest weight of a path from $s$ to
$v$, or $infinity$ if there is no such path. The SSSP problem asks for $d(v)$
for every $v in V$. Most algorithms also return a predecessor $pi(v)$ for
every reachable vertex. Together, the predecessors form a shortest-path tree
with the root $s$.

All algorithms in this paper keep a tentative distance $hat(d)(v)$. It
starts at $0$ for $s$ and at $infinity$ for all other vertices. The
algorithms change it only by _relaxing_ an edge $(u, v)$:
$ hat(d)(v) <- min(hat(d)(v), hat(d)(u) + w(u, v)). $
After a relaxation, $hat(d)(v) >= d(v)$ still holds, because $hat(d)(v)$
is always the weight of some path @cormen2022. The algorithms differ only in
the order in which they relax the edges and in how many times they do it.

An undirected graph is handled as a directed graph with two opposite edges
for each undirected edge. We do not allow negative weights, because neither
Dijkstra's algorithm nor Duan et al.'s algorithm supports them.

= Classic Algorithms <sec:classic>

This section describes two classic algorithms for the problem. Duan et al.'s
algorithm is built on both of them, and we use them in our comparisons.

== Bellman–Ford

The Bellman–Ford algorithm @bellman1958 @ford1956 relaxes every edge of the
graph and repeats this for at most $n - 1$ rounds. After $x$ rounds, it has
found all shortest paths that have at most $x + 1$ vertices. One round is
cheap: it needs no extra data structure and no special order of edges. Duan
et al.'s algorithm uses these properties to make the frontier smaller
@duan2025.

== Dijkstra's Algorithm

Dijkstra's algorithm @dijkstra1959 keeps a priority queue of the vertices
whose distance is finite but not yet final. The key of a vertex is its
tentative distance. In every step, the algorithm takes the vertex $u$ with
the smallest tentative distance out of the queue and marks it as final. It
then relaxes all edges that leave $u$ and puts the improved vertices into
the queue. The distance of $u$ is correct, $hat(d)(u) = d(u)$: every other
path to $u$ goes through a vertex in the queue, and that vertex already has
a larger distance.

#figure(
  kind: "algorithm",
  supplement: [Algorithm],
  caption: [Dijkstra's algorithm with decrease-key.],
  placement: auto,
  text(size: 8.5pt, pseudocode-list(
    booktabs: true,
    indentation-guide-stroke: 0.5pt + luma(180),
    title: [
      *function* Dijkstra$(G, s)$
      - *input:* a directed graph $G = (V, E)$ with edge weights $w$ and a
        source $s in V$
      - *requirement:* $w(u, v) >= 0$ for every edge $(u, v) in E$
      - *returns 1:* the distances $hat(d)(v) = d(v)$ for all $v in V$
      - *returns 2:* the predecessors $pi(v)$, which form a shortest-path
        tree rooted at $s$
    ],
  )[
    + $hat(d)(v) <- infinity$ for all $v$; $hat(d)(s) <- 0$; $Q <- {s}$
    + *while* $Q != emptyset$ *do*
      + $u <- $ ExtractMin$(Q)$; mark $u$ settled
      + *for* $(u, v) in E$, $v$ not settled *do*
        + *if* $hat(d)(u) + w(u, v) < hat(d)(v)$ *then*
          + $hat(d)(v) <- hat(d)(u) + w(u, v)$; $pi(v) <- u$
          + *if* $v in Q$ *then* DecreaseKey$(Q, v)$ *else* Insert$(Q, v)$
    + *return* $hat(d), pi$
  ]),
) <alg:dijkstra>

Every vertex is inserted and extracted at most once, and every edge causes
at most one decrease-key. The running time is therefore
$ O(n dot (T_"insert" + T_"extract") + m dot T_"decrease"). $
With a binary heap @williams1964, all three operations take $O(log n)$, so
Dijkstra's algorithm runs in $O((n + m) log n)$. A Fibonacci heap
@fredman1987 makes insert and decrease-key $O(1)$ amortized, and
extract-min stays $O(log n)$ amortized. This gives $O(m + n log n)$. On
sparse graphs, where $m = O(n)$, both bounds are $O(n log n)$, so the
difference does not show. The Fibonacci heap helps in theory only when $m$
is much larger than $n$ ($m >> n$).

== Priority Queues in Practice

The $O$ notation hides constant factors, and for priority queues these
factors are large. A binary heap stored in an array reads memory that lies
close together. Its top levels stay in the cache, and each operation is
only a few comparisons and moves. A Fibonacci heap creates a new node for
every element, connects the nodes with pointers, and merges trees on every
extract-min. Each of these steps can cause a cache miss. Several studies
found that simple array-based heaps are faster than Fibonacci heaps in
Dijkstra's algorithm on realistic inputs @chen2007 @larkin2014.

Our experiments compare our own array-based binary heap (@sec:impl-heap)
with the binary and Fibonacci heaps of Boost.Heap @boost-heap.

= The Sorting Barrier <sec:barrier>

Dijkstra's algorithm takes the vertices out of the queue in order of
increasing distance. So, when it finishes, it has in effect sorted the
vertices @duan2025. The best general sorting algorithms need
$Omega(n log n)$ time. This limit is called the sorting barrier. However,
the SSSP problem asks only for the distances. It does not ask for the
vertices in order of their distance.

If the order of the vertices is required, Dijkstra's algorithm is still the
best possible algorithm @duan2025. Haeupler et al. @haeupler2024 even showed
that, with a suitable heap, it is universally optimal for this task: no
algorithm is asymptotically faster on any fixed graph. So an algorithm that
wants to be faster must not produce the order.

= Duan et al.: Bounded Multi-Source Shortest Paths <sec:duan>

Duan et al. @duan2025 solve SSSP on directed graphs with non-negative real
weights in $O(m log^(2 slash 3) n)$ deterministic time. On sparse graphs
this is asymptotically faster than $O(m + n log n)$. More exactly, it is
faster when $m = o(n log^(1 slash 3) n)$.

*Idea.* Dijkstra's algorithm keeps a _frontier_, the set of vertices in the
queue, and has to find its minimum $n$ times. The frontier can contain
$Theta(n)$ vertices, and keeping them in order costs $log n$ per vertex.
Duan et al. make the frontier smaller instead. If the shortest-path tree
below a frontier vertex is small, a few Bellman–Ford rounds finish the
whole tree without any ordering. Only frontier vertices with large trees,
called _pivots_, have to be ordered, and there are fewer of them. The
algorithm applies this idea recursively and splits the distances into
ranges (divide and conquer).

*Bounded multi-source shortest paths.* The recursive procedure
$"BMSSP"(l, B, S)$ gets a level $l$, an upper bound $B$ and a set of
sources $S$ with $|S| <= 2^(l t)$. It has to settle the vertices whose
shortest path goes through $S$ and whose distance is below $B$. It returns
a bound $B' <= B$ and the set $U$ of the vertices it settled, all with a
distance below $B'$. Either $B' = B$ and the task is finished, or the call
stopped early, after it settled about $k 2^(l t)$ vertices (its _budget_).
The first call is $"BMSSP"(L, infinity, {s})$ with
$L = ceil(log n slash t)$, so the recursion has
$L approx log^(1 slash 3) n$ levels.

*FindPivots.* Each call first runs $k$ rounds of Bellman–Ford from $S$, but
only for distances below $B$. It collects the set $W$ of the vertices that
these rounds reached. The rounds update the tentative distances of these
vertices, but they cannot mark them as final. If $W$ has more than $k |S|$
vertices, every source stays a pivot. Otherwise, the complete vertices of
$W$ form trees of tight edges below the sources. Only sources whose tree has
at least $k$ vertices become pivots. So for the set of pivots $P$, we have
$|P| <= |W| slash k$, and the frontier becomes $k$ times smaller.

*The partial-order queue $D$.* The pivots go into a data structure $D$
(Lemma 3.3 of @duan2025) with three operations. Insert adds one key.
BatchPrepend adds many keys that are smaller than all keys in $D$. Pull
returns the $M = 2^((l - 1) t)$ smallest keys and a bound that separates
them from the other keys. $D$ is a sequence of blocks with about $M$ keys
each. The blocks are in order, but the keys inside a block are not. Pull
returns a block-sized batch without sorting it. This is the place where the
algorithm saves the cost of sorting. The call then runs recursively on the
batch with level $l - 1$, relaxes the edges that leave the returned set
$U_i$, and inserts or prepends the improved vertices into $D$.

*Base case.* At level $0$, the call runs Dijkstra's algorithm from its
single source. It stops when it has settled $k + 1$ vertices or when it
reaches the bound.

*Parameters.* The paper sets $k = floor(log^(1 slash 3) n)$ and
$t = floor(log^(2 slash 3) n)$. With these values, the analysis gives each
vertex $O(log^(2 slash 3) n)$ work, split over $O(log^(1 slash 3) n)$
levels.

*Assumptions.* The analysis assumes that every vertex has a constant
degree. A standard transformation makes this true: it replaces each vertex
with a cycle of zero-weight edges that has one vertex per incident edge, so
$n$ becomes $O(m)$. The analysis also assumes that all paths have different
lengths, so that the tight edges form a forest. @sec:impl-duan explains how
our implementation handles both assumptions.

*Expectation.* On a graph with $m = Theta(n)$, the algorithm should be
faster than Dijkstra's algorithm by a factor of
$log n slash log^(2 slash 3) n = log^(1 slash 3) n$. For $n = 10^6$ this is
$19.9^(1 slash 3) approx 2.7$, and for $n = 10^9$ it is only $3.1$. So if
the new algorithm has a constant factor larger than about $3$, it loses
the gain on every graph that fits in memory. On large graphs, every
relaxation in both algorithms is a random memory access. Duan et al. relax
edges many times: on every level that a vertex passes through, and in up to
$k$ Bellman–Ford rounds. For this reason we did not expect a speedup on
real hardware. The experiments test this expectation.

= Design and Implementation <sec:impl>
== Architecture

The application has two parts that communicate through a REST API
(@fig:architecture). The backend is written in C++20. It contains the
graphs, the algorithms and the priority queues, and it runs simulations and
benchmarks on request. The frontend is a static web page. It draws graphs
with Cytoscape.js @cytoscape2016, replays algorithm runs step by step and
shows benchmark results in charts. The two parts exchange only JSON over
HTTP. This keeps the UI simple, and all measurements run as native code in
the backend.

#figure(
  image("architecture.png", width: 100%),
  placement: top,
  scope: "parent",
  caption: [Architecture of the application: the static frontend and the three layers of the backend. Arrows show calls and data flow; a layer depends only on the layers below it.],
) <fig:architecture>

The backend has three layers. A layer never depends on a layer above it.
The _domain_ layer contains the graph, the algorithms and the queues, and
it does no input or output. The _application_ layer runs simulations and
benchmarks and generates graphs. The _API_ layer checks the requests and
turns the results into JSON. It uses cpp-httplib @httplib and nlohmann/json
@nlohmann-json.

== Interchangeable Priority Queues

We write every algorithm only once, as a template over its priority queue.
So it can run with any of the three queues: our binary heap and the Boost
binary and Fibonacci heaps @boost-heap. The queue is chosen at compile
time, so the compiler can inline its operations into the algorithm's loop.
A benchmark then measures the queue itself and not the cost of calling it.
The user chooses the algorithm and the queue at run time. A factory finds
the matching compiled version. This costs one virtual call per run, not one
per queue operation. In Duan et al.'s algorithm, the chosen queue is used
only in the base case. The structure $D$ is always the same
(@sec:impl-duan).

== Stepped and Benchmark Versions

The visualizer needs every step of a run, but a benchmark needs the
shortest possible running time. So each algorithm runs in two modes. The
stepped mode records an event for every step, for example a vertex taken
from the queue, a relaxed edge, a started recursive call or a pulled batch.
The backend returns the whole list of events, and the UI plays it forwards
and backwards. The benchmark mode runs the same algorithm in a simple, fast
loop. The compiler removes the event code, so it costs nothing. For
Dijkstra's algorithm, both modes are in one class and use the same
relaxation code. Duan et al.'s algorithm has two implementations. The
readable one uses simple containers (a `std::map` as $D$) and records the
steps. The optimized one is used for benchmarks. Tests check that both
compute the same distances.

== Graph Representation

A graph is first built as an adjacency list. Then it is packed into the
compressed sparse row (CSR) format: one array with all edges, sorted by
their start vertex, and one array of offsets. The edges that leave a vertex
then lie next to each other in memory, and one memory access reaches them.
This change made Dijkstra's algorithm 8–12 % faster and Duan et al.'s
algorithm 3–10 % faster. An undirected graph stores every edge in both
directions.

Generated graphs can be created again from the same seed. A _random_ graph
is a random spanning tree with the root $0$, so that every vertex can be
reached, plus random edges until the graph has the requested average
out-degree. A _grid_ is a $sqrt(n) times sqrt(n)$ lattice with edges in
both directions. It is similar to a road network. A _complete_ graph has an
edge for every ordered pair of vertices. The weights are random numbers
from $[1, 100]$, either integers or real numbers. Integer weights create
many equal distances, and this matters for Duan et al.'s algorithm
(@sec:impl-duan).

== Our Binary Heap <sec:impl-heap>

Our heap is a binary heap stored in one array of (vertex, key) pairs. A
second array, indexed by vertex, stores the position of each vertex in the
heap. So decrease-key finds its element directly, and the vertex id is the
handle. When an element moves up or down, the heap does not swap it on
every level. It moves a "hole" instead and writes the element only once, at
the end. Clearing the heap keeps its memory, so repeated runs do not
allocate anything.

It is faster than the Boost heaps because all the data it uses is in two
simple arrays. To support decrease-key, Boost's mutable binary heap stores
its elements in separate nodes, reached through handles. The Fibonacci heap
creates a node for every insert and connects its trees with pointers. On
large graphs, every such pointer can cause a cache miss, while the top
levels of our array stay in the cache. @sec:e-queues measures the
difference.

== Duan et al. <sec:impl-duan>

*Recursion and memory.* Only one call per level is active at any time. So
each level has one $D$ and its working buffers, created in advance, and a
call only resets them. The algorithm often builds and throws away sets of
vertices ($W$, one Bellman–Ford round, one base case). We store them with
epoch numbers: a vertex is in a set if its number is equal to the current
epoch. To empty the set, we only increase the epoch.

*The queue $D$.* Our `BatchQueue` follows Lemma 3.3 of @duan2025. Blocks
created by BatchPrepend form a sequence $D_0$. Blocks filled by Insert form
a sequence $D_1$, ordered by their upper bounds, and we find the right
block by binary search. When a block has more than $M$ keys, we split it at
its median, which we find with `std::nth_element`. Pull takes blocks from
the front of each sequence until one sequence alone has given at least $M$
keys, because the $M$ smallest keys can all come from one sequence. Then it
selects the $M$ smallest keys, again with `std::nth_element`, without
sorting. The paper finds medians with the linear-time selection algorithm
of Blum et al. @blum1973. `std::nth_element` must be linear only on
average. GCC's standard library uses introselect @musser1997, which needs
$O(M log M)$ time in the worst case. So our $D$ meets the bounds of
Lemma 3.3 only on average. We accept this, because the worst-case linear
selection is much slower in practice.

*Ties.* The paper assumes that all path lengths are different. If we follow
the paper exactly and some lengths are equal, the algorithm can run
forever. A base case whose source has the same distance as other vertices
returns an empty set, and the source is prepended again and again. For this
reason, we never split a group of equal keys. Pull returns all keys that
are equal to the largest key it takes, the base case settles whole groups,
and all bounds are strict. Because of ties, the tight edges can also form a
DAG instead of a forest. Then FindPivots can choose more than
$|W| slash k$ pivots. This costs time, but the result is still correct.
Finally, a block full of equal keys cannot be split at its median. So a
split puts the keys that are equal to the median on the side where the two
parts are closer in size. This was our biggest single optimization (32 %
faster with integer weights).

*Old entries.* When a lower level finds a shorter distance for a vertex, the
$D$ of a higher level can still contain the vertex with its old key. Like
the paper, we leave such entries in $D$. A settled vertex is marked with a
1-bit flag, and Pull removes marked vertices from its batch.

*Constant degree.* We do not use the constant-degree transformation. It
would multiply the number of vertices by the average degree. This would use
more memory, reduce the largest graph we can process, and make the
algorithm slower in practice. As @duan2025 explain, the algorithm is still
correct without it.

== Correctness

Every part of the backend has unit tests (GoogleTest @googletest): the
queues, both algorithms, the services and the API. The algorithm tests run
on many generated graphs. They check that the distances are equal to the
reference distances and that the predecessors form a valid shortest-path
tree: every predecessor edge exists and is tight, and when we follow the
predecessors, we get back to the source.

= User Guide <sec:guide>

*Build and run.* The backend needs Linux, a C++20 compiler, CMake and the
header-only Boost.Heap library. CMake downloads the other dependencies the
first time it runs. @lst:build builds and tests the backend. Then it starts
the backend and a static web server for the UI.

#listing()[
  ```sh
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build
  ctest --test-dir build
  ./build/backend/shortest_path_backend --port 8080
  python3 -m http.server 5173 -d frontend
  ```
][Building, testing and starting the backend and the UI.] <lst:build>

The UI then runs at `http://127.0.0.1:5173` and uses the API at
`http://127.0.0.1:8080/api`. It has two views.

*Visualize* (@fig:visualize) runs one algorithm on a small graph (up to
2,000 vertices) and shows it step by step. The user can generate the graph
(random, grid or complete) or draw it by hand. There are tools to add
vertices, to connect them with weighted edges and to delete them, and
every change can be undone. Tiles choose the algorithm and the priority
queue. For Duan et al.'s algorithm, sliders set $k$ and $t$. Their default
values are $k = 2$ and $t = 1$, so that even a small graph uses the
recursion. After every change, the backend computes the whole trace again.
The player can step forwards and backwards, jump to any step, or play the
trace at up to eight steps per second. The canvas colours the settled
vertices and the shortest-path tree. A side panel shows the queue and the
table of distances. For Duan et al.'s algorithm, it also shows the stack of
recursive calls with their bounds, sources, pivots and the current batch.

#figure(
  image("screenshots/visualize-light.png", width: 100%),
  placement: top,
  scope: "parent",
  caption: [The Visualize view during a run of Duan et al.'s algorithm.],
) <fig:visualize>

*Benchmark* (@fig:benchmark) measures a series of graphs. Either the number
of vertices changes and the average degree stays fixed, or the degree
changes and the size stays fixed. The user chooses the graph family, the
weights, the algorithms and queues, and the number of repetitions. Each
point of the series is one request, so the chart grows as the results
arrive, and the user can stop the run. The chart shows the median, mean or
minimum time. It shows it in milliseconds, per edge, or per
$m + n log_2 n$. For a quick preview, the repetitions can run in parallel
on several cores. Such times are too high, so we do not use them in this
paper.

All settings of the form can be saved to a _parameter file_ (JSON) and
loaded again, so a benchmark can be repeated exactly. Each run has a name,
and all its exported files use this name. The measurements can be saved as
CSV or JSON. The JSON file also contains the parameters, so it can be
loaded as well. The chart can be saved as SVG or PNG, at a fixed size and in
the current colour theme. All benchmark figures in @sec:experiments are
such exported charts, and their parameter files are in `docs/benchmarks/`.

#figure(
  image("screenshots/benchmark-light.png", width: 100%),
  placement: top,
  scope: "parent",
  caption: [The Benchmark view.],
) <fig:benchmark>

*REST API.* The frontend uses the endpoints in @tab:api. All request and
response bodies are JSON.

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

Two programs produced the measurements. The size and density experiments
(@sec:e-queues to @sec:e-density) ran in the Benchmark view of the
application (@sec:guide). Each run has a parameter file in
`docs/benchmarks/` (`<name>.params.json`). The measurements and the chart
of the run are in the same folder (`<name>.csv`, `<name>.json`,
`<name>.svg`), and the figures in this section are these charts. To repeat
a run, load its parameter file into the application. The parameter
experiment in @sec:e-params needs Duan et al.'s $k$ and $t$, which the
benchmark API does not offer. So it ran in a small program that uses the
same code (`tools/experiments/`). Its results are in `docs/data/`.

Unless marked †, all measurements ran on one laptop with an Intel Core
i7-11370H (4 cores, 8 threads, up to 4.8 GHz, 12 MB L3 cache) under Linux.
GCC 16 compiled the backend in a Release build (`-O3`). The benchmarks use
the sequential mode of the backend: one worker thread, pinned to its own
physical core. This core is not the core of CPU 0, which handles most
interrupts. Each variant first does one warm-up run, which is not measured
and also allocates all buffers. Then it does ten measured runs (five in
`tools/experiments/`), and we report the median. We do not measure graph
generation or the HTTP and JSON handling. The distances of every variant
are compared with the distances of the first variant. They were the same in
all runs.

When we repeat a measurement, the result changes by about 3–5 % (because
of turbo frequency and temperature). For runs shorter than about 10 ms, it
changes more. Smaller differences are only noise. Therefore, we compare
variants through ratios measured in the same run. Our first runs in the
application used five repetitions and had one clear outlier (Dijkstra 50 %
slower than its neighbours at $10^5$ vertices). So we repeated all of them
with ten repetitions.

We had to repeat one run on a different machine. In the run with random
graphs and integer weights (`scaling-random-int`), four of the ten runs of
Dijkstra with Boost's binary heap at $3 dot 10^6$ vertices took 11--17 s
instead of 4.7 s. We repeated this run with the same parameters on a second
laptop, an AMD Ryzen 7 7735HS (8 cores, 16 threads, up to 4.8 GHz, 16 MB
L3 cache), with the same compiler and build. All its measurements are
marked †, and we compare them only with each other.

All graphs are generated from seed $42$, and the source is vertex $0$.
Random graphs have an average out-degree of $4$, and grids have edges in
both directions, so both have $m approx 4 n$. The weights are taken from
$[1, 100]$. Every run measures all six variants: Dijkstra's algorithm and
Duan et al.'s algorithm, each with our binary heap and with the two Boost
heaps.

== Experiment 1: Priority Queues for Dijkstra <sec:e-queues>

Our heap is the fastest in every configuration (@tab:queues). From $10^5$
vertices on, the Boost Fibonacci heap is $1.7$--$2.5$ times slower on sparse
graphs. The Boost binary heap is $1.4$--$3.4$ times slower on random graphs.
Only on grids is the Boost binary heap close to ours, within 11 %.

Both binary heaps do the same $O(log n)$ work, so the difference comes from
memory access. Our heap uses the vertex id, an integer, as the handle. The
keys are stored directly in one array of 16-byte entries. So the two
children of a slot are in the same cache line, and the top levels of the
heap stay in the cache. Decrease-key finds its slot with one lookup in an
array indexed by vertex. Boost's mutable heaps use pointers as handles. The
binary heap stores its elements in separate list nodes, and its array
contains only iterators that point to them. So every comparison during a
move up or down follows two pointers into the heap memory. The Fibonacci
heap is a tree of such nodes. Every push also allocates a new node. Our
heap does not do this.

How much these pointers cost depends on the size of the frontier. On a
large random graph, the frontier contains a large part of all vertices.
The nodes do not fit in the cache, and every pointer can cause a cache
miss. There, the Boost binary heap is even slower than the Fibonacci heap.
On a grid, the frontier has only about $sqrt(n)$ vertices. The nodes stay
in the cache, and the pointers cost almost nothing. The $O(1)$ decrease-key
of the Fibonacci heap helps most on complete graphs ($m = n^2$, factor
$1.10$--$1.28$ for $n >= 1000$), but even there it is not faster than our
heap @larkin2014.

#figure(
  table(
    columns: 5,
    align: (left, right, right, right, right),
    table.header[Graph][$n$][Custom \ (ms)][Boost bin. \ (×)][Boost Fib. \ (×)],
    [random, int†], [$9.8 dot 10^4$], [23.7], [1.67], [1.86],
    [random, int†], [$9.6 dot 10^5$], [501], [1.95], [1.94],
    [random, int†], [$3 dot 10^6$], [1816], [2.04], [2.06],
    [random, real], [$9.6 dot 10^5$], [640], [2.50], [1.99],
    [random, real], [$3 dot 10^6$], [2185], [3.36], [2.44],
    [grid], [$9.6 dot 10^5$], [170], [1.01], [1.89],
    [grid], [$3 dot 10^6$], [531], [1.08], [1.98],
    [complete], [$2000$], [7.1], [1.12], [1.28],
  ),
  caption: [Dijkstra's algorithm: median time with our heap, and the Boost heaps relative to it. †Second machine (AMD Ryzen)],
) <tab:queues>

== Experiment 2: Dijkstra vs. Duan et al. by Graph Size

@fig:scaling-random-int to @fig:scaling-grid show all six variants on
graphs with $10^4$ to $3 dot 10^6$ vertices. @tab:scaling compares
Dijkstra's algorithm and Duan et al.'s algorithm, both with our heap. On
the Intel laptop, Duan et al.'s algorithm is slower at every size. On
random graphs with real weights, it is 15–27 % slower from $10^5$ vertices
on. On grids, it is 43–92 % slower. On the smallest graphs it is even
slower, because there the fixed costs of the recursion are the largest
part. On the Ryzen, with integer weights, it is 3–9 % _faster_ from $10^5$
to $10^6$ vertices, and 19 % slower at $3 dot 10^6$. From
$3 dot 10^5$ vertices on, Duan et al.'s algorithm with the Boost heaps is
within 5 % of the same algorithm with our heap. The reason is that the
heap is used only in the base case, which settles at most $k + 1$ vertices
per call. So in the charts, the three Duan lines lie on top of each other.

#figure(
  image("benchmarks/scaling-random-int.svg", width: 100%),
  placement: top,
  scope: "parent",
  caption: [Median running time on random graphs with integer weights, logarithmic $x$-axis, measured on the second machine (AMD Ryzen). Exported from the Benchmark view; parameters, measurements and chart in `docs/benchmarks/scaling-random-int.*`.],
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
    table.cell(colspan: 5, align: center)[_random, integer weights†_],
    [$9.8 dot 10^4$], [23.7], [22.6], [0.95], [3],
    [$3.1 dot 10^5$], [125], [121], [0.97], [4],
    [$9.6 dot 10^5$], [501], [458], [0.91], [3],
    [$3 dot 10^6$], [1816], [2157], [1.19], [4],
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
  caption: [Dijkstra vs. Duan et al. (both with our heap) by graph size; $L$ is the recursion depth. †Second machine (AMD Ryzen)],
) <tab:scaling>

If the theory described the running time well, the ratio Duan / Dijkstra
would fall slowly as $n$ grows, by the factor $log^(1 slash 3) n$. Over the
range of @tab:scaling, this factor changes from $2.55$ to $2.78$. We do not
see such a trend on either machine. Instead, the ratio follows the
recursion depth $L = ceil(ceil(log_2 n) slash t)$. In all three graph
families, the ratio is higher at $3.1 dot 10^5$ and $3 dot 10^6$ vertices,
where the recursion has four levels, than at the sizes next to them, which
have three levels. Every level relaxes the edges of the vertices that pass
through it again. One more level costs more than the slowly growing
$log n$ of Dijkstra's heap.

If we divide the times by the theoretical bounds, we see the same thing.
On grids, Dijkstra's time per $m log_2 n$ stays constant ($2.0$–$2.2$ ns
over the whole range), just as its analysis predicts. On random graphs with
real weights, it grows from $4.7$ ns at $10^5$ vertices to $8.5$ ns at
$3 dot 10^6$. Between $10^5$ and $3 dot 10^5$ vertices, the vertex records
and edges stop fitting in the 12 MB L3 cache. From then on, each
relaxation is a cache miss, and the time per operation almost doubles. Duan
et al.'s time per $m log^(2 slash 3) n$ grows from $13.7$ to $30.0$ ns on
the same graphs. The Ryzen has a 16 MB L3 cache. It shows the same growth
at a lower cost ($3.6$ to $7.0$ ns for Dijkstra, $8.9$ to $23.2$ ns for
Duan et al.), and there too, Duan et al.'s time grows faster. In both
algorithms, memory access decides the running time, not the comparisons
that the analysis counts.

== Experiment 3: Graph Families and Density <sec:e-density>

The new algorithm is better in theory only on sparse graphs. So we changed
the average degree of random graphs with $10^5$ vertices and real weights
(@fig:density, @tab:density). As expected, the gap grows with the density.
Duan et al.'s algorithm is 4–32 % slower at degree 2–8, twice as slow at
degree 32 and 64, and $2.2$ to $3.3$ times as slow on complete graphs with
250 to 2,000 vertices. For Dijkstra's algorithm, the cost per edge goes
_down_ as the density grows. It scans more edges per extracted vertex, and
most relaxations fail without using the heap. Duan et al.'s algorithm scans
the edges many times in the Bellman–Ford rounds, so its cost per edge goes
down much less. It comes closest to Dijkstra on the sparsest graphs (4 % at
degree 2). There, Dijkstra spends the largest part of its time in the heap,
and the heap is the part that Duan et al. replace.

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

Integer weights from $[1, 100]$ create many vertices with equal distances.
In the final implementation, they do not make Duan et al.'s algorithm
slower than real weights do. At $10^6$ vertices on the Intel laptop, the
ratio Duan / Dijkstra is $1.16$ with integer weights and $1.14$ with real
weights (@tab:twolevel). This was not always so. Before the splits in $D$
handled ties, integer weights made Duan et al.'s algorithm 42 % slower
than real weights (@sec:time).

Grids are the worst case for Duan et al.'s algorithm. Its ratio there is
$1.4$–$1.9$, although grids are as sparse as the random graphs. A grid has a
large diameter, so its shortest paths have many edges, and its
shortest-path tree is deep and narrow. Dijkstra's frontier stays small
(about $sqrt(n)$ vertices), so its heap fits in the cache and is cheap. So
on grids, Dijkstra does not pay for a large frontier, and saving this cost
is exactly how Duan et al.'s algorithm wins time.

== Experiment 4: Parameters $k$ and $t$ <sec:e-params>

The analysis sets $k = floor(log^(1 slash 3) n)$ and
$t = floor(log^(2 slash 3) n)$. For $n = 10^6$, this gives $k = 2$ and
$t = 7$. In the analysis, the constants hidden in the $O$ do not depend on
these choices, but in practice they do. @tab:params shows the running time
for other values on a random graph with $10^6$ vertices and real weights.
Dijkstra's algorithm takes 632 ms on the same graph.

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

We see three effects. First, $k = 1$ is much slower than all other values.
With $k = 1$, FindPivots keeps every source with an outgoing tight edge as a
pivot, so the frontier does not get smaller at all. Second, for $k >= 2$,
the time depends mainly on the number of levels $L$. Fewer levels mean
fewer repeated relaxations. Third, $t = 14$ is very slow. With two levels,
the $D$ of the lower level pulls batches of $M = 1$, but it holds up to
$k dot 2^14$ entries. So it consists of tens of thousands of blocks with one
entry each. We think that inserting into this sequence of blocks, which our
implementation keeps in a vector, then takes most of the time.
#todo[Verify the $t = 14$ explanation with a profile; it is only our guess.]

The surprising result is $t = 10$ ($L = 2$). There, Duan et al.'s algorithm
is _faster_ than Dijkstra's algorithm, by up to 18 %. We repeated this
configuration on other graphs (@tab:twolevel). With two levels, Duan et
al.'s algorithm beats Dijkstra on random graphs with real weights at $10^6$
and $3 dot 10^6$ vertices (by 18 % and 15 %). On random graphs with integer
weights, the two are about equal. On grids and on small graphs, Duan et
al.'s algorithm is still slower.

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

This result must be read carefully. It does not confirm the theoretical
claim. The value $t approx (log n) slash 2$ is far from the parameters of
the analysis, and with it the algorithm is no longer
$O(m log^(2 slash 3) n)$. The result only shows that a recursion with few
levels and unsorted batches can beat a binary heap on large random graphs,
where Dijkstra's heap no longer fits in the cache. We have not studied the
reason in detail.
#todo[Profile the $L = 2$ configuration (cache misses, edge visits) and explain why it beats Dijkstra.]

== Experiment 5: Where the Time Goes <sec:time>

Our first working version of Duan et al.'s algorithm was twice as slow as
Dijkstra's algorithm. @tab:progress lists the optimizations that brought it
to 12–19 % slower than Dijkstra on random graphs with $10^6$ vertices. The
file `docs/speed_progress.md` describes each step and the evidence for it.
We measured all steps with `tools/speed/measure.sh` in one session, against
the same Dijkstra baseline.

#figure(
  table(
    columns: 3,
    align: (left, right, right),
    table.header[Step][Duan \ (ms)][Duan / \ Dijkstra],
    [divide and conquer, heap as $D$], [1386], [2.04],
    [\+ FindPivots], [911], [1.33],
    [\+ `BatchQueue` as $D$], [1162], [1.72],
    [\+ balanced splits under ties], [792], [1.17],
    [\+ completion flag], [782], [1.16],
    [\+ four cache-layout steps#super[a]], [768], [1.13],
    [\+ CSR adjacency#super[b]], [745], [1.19],
  ),
  caption: [Optimization steps; random graph, $n = 10^6$, integer weights. #super[a]no measurable change each. #super[b]Dijkstra also became 8 % faster],
) <tab:progress>

The two big steps changed the algorithm itself. FindPivots reduced the
number of vertices that go through $D$: only 0.1–8 % of the sources stay
pivots. Balanced splits removed a problem caused by ties. With integer
weights, a block of $D$ full of equal keys was split again on almost every
insert, and each insert moved 56 entries instead of about one.

The other steps tried to improve memory access, and they show a pattern.
When we removed instructions or extra edge visits (for example, a pivot
search that scanned one vertex too many), the time did not change. The
data that these steps used was already in the cache. Only removing _cold_
cache misses helped. A cache simulation with callgrind at $10^6$ vertices
(@tab:callgrind) shows why the remaining gap is hard to close. Duan et
al.'s algorithm runs only 8 % more instructions than Dijkstra's algorithm,
but it causes 51 % more last-level cache misses.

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

Most of these misses come from relaxations. In one run, Duan et al.'s
algorithm visits about $1.1 m$ edges when it relaxes edges from completed
sets ($2.1 m$ on the grid), $1.05 m$ edges in the Bellman–Ford rounds and up
to $m$ edges in the pivot search. Dijkstra's algorithm visits each edge
once. We also measured how long each phase takes on the random graph:
about 320 ms for FindPivots, 350 ms for relaxing edges out of completed sets
(including inserts into $D$), 55 ms for Pull and 4 ms for the base case.
The part that the theory improves, ordering the frontier, is the smallest
one.

Where the analysis makes claims, our counters agree with it. Only 0.1–8 %
of the sources become pivots, so $D$ handles far fewer than $n$ vertices.
After the fix for ties, a split moves 1.2 entries per insert, which fits
the amortized $O(1)$ of Lemma 3.3. The analysis does not count the cost of
each operation. Dijkstra's heap needs about $log_2 n approx 20$ comparisons
per operation, but on data that is already in the cache. Every extra edge
visit of Duan et al.'s algorithm, on the other hand, can touch a vertex
that is not in the cache. We did not count comparisons directly.

= Discussion <sec:discussion>

*Is the speedup real?* In theory, yes, because the result is a proof. In
our experiments with the paper's parameters, mostly no. On the Intel
laptop, Duan et al.'s algorithm is 15–27 % slower than Dijkstra's algorithm
with a good binary heap on sparse random graphs, 43–92 % slower on grids,
and even slower on dense graphs. On the Ryzen, it was 3–9 % faster on
random graphs with $10^5$ to $10^6$ vertices, but 19 % slower at
$3 dot 10^6$. On neither machine does the ratio move towards a point where
the new algorithm becomes faster, up to $3 dot 10^6$ vertices. Instead,
the ratio follows the depth of the recursion.

*Why not?* The theoretical gain is a factor of $log^(1 slash 3) n$, and
this is less than $3$ for every graph that fits in memory. The analysis
counts comparisons, but on large graphs comparisons do not limit either
algorithm. Dijkstra's heap is cheap because its top levels stay in the
cache. Both algorithms spend most of their time on cache misses when they
access a vertex or its edges. Duan et al.'s algorithm saves comparisons in
the heap, but it pays for this with repeated relaxations: it visits two to
three times as many edges. Each extra visit to a vertex that is not in the
cache costs as much as many heap comparisons. In this way, a factor of 3
is easily lost.

*Where does it come close?* The best case for Duan et al.'s algorithm is a
large sparse random graph. There, Dijkstra's frontier is large, and its
heap no longer fits in the cache. With a recursion of only two levels
($L = 2$), Duan et al.'s algorithm even beat Dijkstra there by 15–18 %.
This configuration is outside the parameters of the analysis. So it shows
that the ideas of the algorithm (a bounded frontier and unsorted batches)
can help in practice. It is not evidence for the
$O(m log^(2 slash 3) n)$ bound.

*Assumptions in practice.* The paper assumes constant degree and different
path lengths. We did not use the constant-degree transformation, because
it would multiply $n$ by the average degree, and our graphs already have a
small average degree. Ties were more important. An implementation that
follows the paper exactly does not finish on graphs with equal distances,
and a simple one is 42 % slower on them.

*The choice of library.* The priority queue is as important as the
algorithm. Dijkstra's algorithm with Boost's binary heap is two to three
times slower than with our heap on large random graphs. If we had compared
only with library heaps, Duan et al.'s algorithm would have looked clearly
faster. On the other hand, Duan et al.'s algorithm hardly depends on the
heap at all.

*Threats to validity.* Almost all measurements come from one laptop. We
repeated one run on a second laptop with a larger L3 cache, and the ratio
Duan / Dijkstra moved by 17--25 percentage points in favour of Duan et
al.'s algorithm. So the hardware matters as much as the implementation. We
used only generated graphs, and real road networks are more similar to our
grids than to our random graphs. Each configuration ran ten times (five in
`tools/experiments/`) with one seed. Finally, Dijkstra's algorithm has
sixty years of engineering behind it, while our implementation of Duan et
al.'s algorithm took a few weeks. A better implementation may close part of
the gap, but the repeated edge visits are part of the algorithm itself.

= Conclusion

We implemented Dijkstra's algorithm with three priority queues and the new
algorithm of Duan et al., which breaks the sorting barrier for directed
SSSP. With the parameters from the paper, the new algorithm was slower than
Dijkstra's algorithm with our binary heap on every graph we measured on our
main machine. It was 15–27 % slower on sparse random graphs, and slower
still on grids and dense graphs. On a second machine with a larger cache,
it was up to 9 % faster on mid-sized random graphs, but not on the largest
one. Against a library heap, it wins much more often: against both Boost
heaps on random graphs, and against the Fibonacci heap on grids. The
theoretical gain of $log^(1 slash 3) n < 3$ is smaller than the constant
factors caused by repeated relaxations that miss the cache. A recursion
with only two levels, outside the parameters of the analysis, beat
Dijkstra by up to 18 % on large random graphs with real weights.

Future work: profile the two-level configuration, measure on real road
networks and on a machine with a different cache hierarchy, and try a $D$
whose block sequence does not become slow for small batches.

= Use of AI Tools

Following the rules of Brno University of Technology on the use of AI
@vut-ai, we declare that we used Claude Code (Anthropic), an AI coding
assistant, during the whole project. We used it for parts of the backend
and its tests, most of the frontend, the benchmark and measurement tools,
the architecture diagram, and drafts of parts of this text. Commits that it
helped to write list it as a co-author in the repository history. We
reviewed every change. All code had to pass the unit tests, and every
benchmark compares the distances of all variants. We measured each
performance claim with the scripts in `tools/`, and we checked the numbers
in this text against the result files in `docs/benchmarks/` and
`docs/data/`. The design decisions, the choice of experiments and the
conclusions are our own.

#todo[Both authors: confirm that this declaration matches what each of you used AI for.]

= Sources and Libraries

@tab:libs lists all third-party software. We use every library without
changes. Boost.Heap is installed on the system, CMake downloads
cpp-httplib, nlohmann/json and GoogleTest, and Cytoscape.js is included in
the frontend. We used Valgrind and Typst only as tools.

#todo[Check the licences of lovelace, Typst, Valgrind and the UI fonts against their sources.]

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
    [lovelace 0.3.1], [MIT], [pseudo-code in this paper],
    [Typst 0.14], [Apache-2.0], [typesetting this paper],
    [Valgrind (callgrind)], [GPL-2.0], [cache simulation (@tab:callgrind)],
    [JetBrains Mono, IBM Plex Sans], [OFL-1.1], [fonts of the UI],
  ),
  caption: [Third-party software],
) <tab:libs>

The algorithms follow the descriptions in the cited papers
@dijkstra1959 @duan2025 and in the textbook @cormen2022. We did not use any
existing implementation of Duan et al.'s algorithm. All graphs in the
experiments come from our own generator with fixed seeds. The parameter
files, results and charts of the application's benchmarks are in
`docs/benchmarks/`, and the results of `tools/experiments/` are in
`docs/data/`.
