# Frontend

A static single-page UI for the SSSP backend. It is plain HTML, CSS and ES modules with no build step. The one dependency is [Cytoscape.js](https://js.cytoscape.org/) 3.30 (MIT), vendored in `vendor/` so the app also works offline. Fonts (JetBrains Mono, IBM Plex Sans) load from Google Fonts and fall back to system fonts.

## Run

```sh
./build/backend/shortest_path_backend --port 8080        # REST API
python3 -m http.server 5173 -d frontend                  # UI at http://127.0.0.1:5173
```

ES modules don't load from `file://`, so serve the folder over HTTP with any static server.

The UI calls `http://127.0.0.1:8080/api` by default. To use another address, click the backend status at the bottom of the sidebar, or add `?api=http://host:port/api` to the URL. The address is stored in `localStorage`.

The sun/moon button in the sidebar switches between the dark (default) and light themes. The choice is stored in `localStorage`.

## Views

**Visualize**: step through an algorithm on a small graph.

- **Algorithm and queue**: pick them with the tiles in the dock. Tiles marked *soon* are planned but not yet in the backend catalog (the Duan et al. algorithm, our own binary heap). They become selectable once the backend lists them.
- **Editing tools**:
  - **Move** (V): drag vertices, pan and zoom. Click a vertex or an edge to open its action popover: *set as source*, *connect to…* and *delete* for a vertex; *edit weight* and *delete* for an edge. Double-clicking a vertex sets the source; double-clicking an edge edits its weight. Delete/Backspace removes the selection.
  - **Node** (A): click empty space to add a vertex.
  - **Link** (E): drag from one vertex to another, or click one and then the other, then type the weight. Releasing on empty space creates a new vertex there.
  - **Delete** (D): click a vertex or an edge.
- **Canvas toolbar** (top left):
  - Directed/undirected toggle. Switching to undirected merges u→v and v→u into one edge with the smaller weight.
  - Rearrange (Cytoscape CoSE layout), fit to view, and clear.
- After every edit the backend re-runs the simulation (`POST /api/simulations`). The UI keeps your position in the trace.
- **HUD** (toggle at top right): the priority queue, sorted by key, and the distance/predecessor table. Hover a row or a vertex to highlight its current shortest path. Double-click a row to make that vertex the source.
- **Playback**: Play/Pause (Space), step (← / →), first/last (Home / End), the scrubber, and the speed (1×–30× steps per second). Each step is shown as a tag (Init, Extract, Examine, Relax, Skip, Settle, Done) and one line of detail.

**Benchmark**: compare (algorithm × queue) variants.

- **Sweep**: either **Size** (n at a fixed average degree, any graph family) or **Density** (average degree at a fixed n, random graphs only).
- Each sweep point is its own `POST /api/benchmarks` request, so the plot fills in as results arrive and **Stop** cancels the remaining points.
- The chart shows the median, mean or minimum as ms, ns per edge, or ns per (m + n log₂ n). If the last of these stays flat, the O(m + n log n) bound explains the growth. The legend shows each variant's fitted log–log slope.
- The verdict card compares the variants at the largest common point. It flags overlapping min–max ranges and distance mismatches against the reference variant.
- Results can be downloaded as CSV or JSON.

## Code

| File | Responsibility |
|---|---|
| `js/main.js` | Routing between views (`#/visualize`, `#/benchmark`), theme switch, backend connection |
| `js/api.js` | Fetch wrapper; turns the backend error JSON into `ApiError` |
| `js/icons.js` | Inline SVG icon set; `data-icon="name"` elements are filled at start-up |
| `js/graph-model.js` | Editable graph (vertices with positions, edges); emits `structure` / `position` changes |
| `js/layout.js` | Initial grid, circle and force layouts (the backend returns no coordinates) |
| `js/graph-canvas.js` | Cytoscape rendering and stylesheet (built from CSS variables), editing tools, action popover, weight editor |
| `js/trace.js` | Replays the step trace into a state (distances, predecessors, queue, settled vertices) and describes each step |
| `js/visualizer.js` | Visualize view controller: tiles, generator, playback, HUD. Holds the display metadata for algorithms and queues (`ALGORITHM_META`, `QUEUE_META`, `PLANNED_*`) |
| `js/line-chart.js` | SVG line chart with whiskers, direct labels and a crosshair tooltip |
| `js/benchmark.js` | Benchmark view controller: sweep planning, running, verdict, table, export |

**New algorithm or queue in the backend**: it appears automatically from the catalog. To give it a proper icon and short label, add an entry to `ALGORITHM_META` or `QUEUE_META`. A new algorithm also needs its step actions handled in `trace.js`. Remove its `PLANNED_*` placeholder once it's real.

**Theme colours**: all colours are CSS variables in `css/style.css`. The Cytoscape stylesheet reads them through `GraphCanvas.stylesheet()`, so changing a variable updates the graph too.

**Debugging**: open the app with `?debug` to expose the view controllers as `window.sp`. For example, `sp.visualize.controller.canvas.cy` is the Cytoscape instance.
