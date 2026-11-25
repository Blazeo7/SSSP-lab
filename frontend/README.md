# Frontend

A static single-page UI for the SSSP backend. It is plain HTML, CSS and ES modules, with no build step and no dependencies. The Public Sans font loads from Google Fonts and falls back to the system font when you're offline.

## Run

```sh
./build/backend/shortest_path_backend --port 8080        # REST API
python3 -m http.server 5173 -d frontend                  # UI at http://127.0.0.1:5173
```

ES modules don't load from `file://`, so serve the folder over HTTP with any static server.

The UI calls `http://127.0.0.1:8080/api` by default. To use another address, click the backend status in the top bar, or add `?api=http://host:port/api` to the URL. The address is stored in `localStorage`.

## Views

**Visualize**: step through an algorithm on a small graph.

- The graph can be edited on the canvas:
  - **Move** (V): drag vertices. Double-click a vertex to make it the source, or double-click a weight to edit it.
  - **Add vertex** (A): click empty space.
  - **Add edge** (E): drag from one vertex to another, then type the weight. Release on empty space to create a new vertex there and connect it.
  - **Delete** (D): click a vertex or an edge.
  - The **Directed** toggle switches the graph type. Switching to undirected merges u→v and v→u into one edge with the smaller weight.
- After every edit the backend re-runs the simulation (`POST /api/simulations`). The UI keeps your position in the trace.
- Playback: Play/Pause (Space), step (← / →), first/last step (Home / End), the scrubber, and a speed setting.
- Hover a vertex, or its row in the distance table, to highlight its current shortest path from the source.

**Benchmark**: compare (algorithm × queue) variants.

- **Graph size**: vary n at a fixed average degree, for any generator family.
- **Density**: vary the average degree at a fixed n (random graphs only).
- Each point of the sweep is its own `POST /api/benchmarks` request. Results appear as they arrive, and **Stop** cancels the remaining points.
- The y axis can show raw time, time per edge, or time / (m + n log₂ n). If the last of these stays flat, the O(m + n log n) bound describes the growth. The legend shows the fitted log–log slope of each variant.
- A summary compares the variants at the largest common point. It warns when the min–max ranges overlap or when a variant's distances differ from the reference.
- Results can be downloaded as CSV or JSON.

## Code

| File | Responsibility |
|---|---|
| `js/main.js` | Routing between views (`#/visualize`, `#/benchmark`), backend connection and status |
| `js/api.js` | Fetch wrapper; turns the backend error JSON into `ApiError` |
| `js/graph-model.js` | Editable graph (vertices with positions, edges); emits `structure` / `position` changes |
| `js/layout.js` | Force-directed, grid and circle layouts (the backend returns no coordinates) |
| `js/graph-canvas.js` | SVG rendering of the graph and the pointer interaction for the editing tools |
| `js/trace.js` | Replays the step trace into a state (distances, predecessors, queue, settled vertices) and describes each step |
| `js/visualizer.js` | Visualize view controller: settings, generator, playback, queue and distance panels |
| `js/line-chart.js` | SVG line chart with whiskers, direct labels and a crosshair tooltip |
| `js/benchmark.js` | Benchmark view controller: sweep planning, running, summary, table, export |

To support a new algorithm, the frontend needs one change: `trace.js` must handle the step `action`s the new algorithm emits. Algorithms, queues and generator families are read from the backend catalog.
