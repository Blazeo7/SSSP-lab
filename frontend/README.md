# Frontend

A static single-page UI for the SSSP backend. It is plain HTML, CSS and ES modules with no build step. The one dependency is [Cytoscape.js](https://js.cytoscape.org/) 3.30 (MIT), vendored in `vendor/` so the app also works offline. Fonts (JetBrains Mono, IBM Plex Sans) load from Google Fonts and fall back to system fonts.

## Run

```sh
./build/backend/shortest_path_backend --port 8080        # REST API
python3 -m http.server 5173 -d frontend                  # UI at http://127.0.0.1:5173
```

ES modules don't load from `file://`, so serve the folder over HTTP with any static server.

The UI calls `http://127.0.0.1:8080/api` by default. `config.js` can change the default: `tools/serve_frontend.py` (what the Nix launcher runs) serves a generated one that points at `--api-url`, or else at `--api-port` on the host the page came from. To use another address, click the backend status in the top bar, or add `?api=http://host:port/api` to the URL. The address is stored in `localStorage`. The UI polls `GET /api/health` (every 5 s while online, 2 s while offline), so it notices a stopped backend and reconnects on its own when it comes back.

The sun/moon button in the sidebar switches between the dark (default) and light themes. The choice is stored in `localStorage`.

## Views

**Visualize**: step through an algorithm on a small graph.

- **Algorithm and queue**: pick them with the tiles in the dock. Tiles marked *soon* are either planned but not yet in the backend catalog, or listed with `traceable: false` (benchmark-only). They become selectable once the backend can trace them.
- **Parameters** (Duan only): sliders for k (1–4) and t (1–3), sent as `parameters` with each simulation. The defaults k = 2, t = 1 give a small graph several recursion levels.
- **Editing tools**:
  - **Move** (V): drag vertices, pan and zoom. Click a vertex or an edge to open its action popover: *set as source*, *connect to…* and *delete* for a vertex; *edit weight* and *delete* for an edge. Double-clicking a vertex sets the source; double-clicking an edge edits its weight. Delete/Backspace removes the selection.
  - **Node** (A): click empty space to add a vertex.
  - **Link** (E): drag from one vertex to another, or click one and then the other, then type the weight. Releasing on empty space creates a new vertex there. A right-click cancels the link, even mid-drag.
  - **Delete** (D): click a vertex or an edge.
- **Directed/Undirected** (below the tools): the toggle shows the current kind; click to switch. Switching to undirected merges u→v and v→u into one edge with the smaller weight.
- **Canvas toolbar** (top left):
  - Rearrange (Cytoscape CoSE layout), fit to view, clear (eraser), undo and redo.
- **Undo/redo**: Ctrl+Z, and Ctrl+Shift+Z or Ctrl+Y (Cmd on macOS), or the toolbar arrows. Every edit is one step: add, delete, link, weight change, direction switch, drag, rearrange, generate and clear. Undo also restores the source vertex.
- After every edit the backend re-runs the simulation (`POST /api/simulations`). The UI keeps your position in the trace.
- **HUD** (toggle at top right): the priority queue, sorted by key, and the distance/predecessor table. For Duan, a **Calls** panel shows the recursion, outermost call first. Each call shows its level (or *base*), bound B, completed / budget, sources S, pivots P, |W|, and the last pulled batch with its bound B_i. The active call is highlighted, and the queue panel shows *its* D (the heap in the base case). On the canvas, the active call's sources have a dashed blue ring and its pivots are filled blue. Hover a row or a vertex to highlight its current shortest path. Double-click a row to make that vertex the source.
- **Playback**: Play/Pause (Space), step (← / →), first/last (Home / End), the scrubber, and the speed (×1, ×2, ×4, ×8 steps per second). Each step is shown as a tag (Dijkstra: Init, Extract, Examine, Relax, Skip, Settle, Done; Duan: Start, Call, Round, Relax, Pivots, Insert, Prepend, Pull, Base, Push, Pop, Complete, Return, Done) and one line of detail.

**Benchmark**: compare (algorithm × queue) variants.

- **Sweep**: either **Size** (N at a fixed average degree, any graph family) or **Density** (average degree at a fixed N, random graphs only), timed at **Steps** (slider, 1–20) values between *from* and *to*; Size spacing is **Geometric** (equal ratios) or **Even** (equal gaps). N is always the number of vertices and M the number of edges. Every parameter has a tooltip.
- **Max weight**: the largest edge weight W (1 to 10⁹, typed in); weights are drawn uniformly from 1 to W. A small W gives many equal path lengths, which matters for Duan. The plan line repeats W.
- **Graph toggles**: Integer/Float weights, Directed/Undirected edges, Reachable/Unreachable from vertex 0. Each shows its current value; click to switch.
- **Variants**: pick algorithms (2 tiles) and heaps (3 tiles); every supported pair of the selection is timed. Repetitions are a 1–10 slider. **Sequential/Parallel** picks the timing mode: parallel splits the repetitions across CPU cores (`threads: 0`). It is faster but inflates timings unevenly, so results get a *parallel* chip, and the CSV export has a `threads` column. The Run button stays pinned at the bottom of the panel.
- Each step is its own `POST /api/benchmarks` request, so the plot fills in as results arrive and **Stop** cancels the remaining steps.
- The chart shows the median, mean or minimum as ms, ns per edge (M), or ns per (M + N log₂ N). If the last of these stays flat, the O(M + N log N) bound explains the growth. The legend shows each variant's fitted log–log slope.
- The verdict card compares the variants at the largest common point. It flags overlapping min–max ranges and distance mismatches against the reference variant.
- **Measurements table**: one shaded headline per graph (N, M and deg, each with a tooltip), then one row per variant, named algorithm + heap (e.g. *Dijkstra Binary*), in alternating shades.
- **Parameters**: the **Name** field names the run, and every exported file is named after it. The two buttons next to it import and export a parameter file (`<name>.params.json`) with every setting of the form, chart options included (format below). A results JSON contains the same parameters, so importing it repeats its run. Ids the backend catalog doesn't know (a removed heap, say) are skipped with a warning; an invalid file changes nothing and shows what is wrong.
- **Exports**: results as CSV or JSON (`<name>.csv`, `<name>.json`), and the chart as SVG or PNG (`<name>.svg`, `<name>.png`). The chart file is drawn 960 px wide in the current theme with its styles inlined, so it needs no stylesheet; with more than four variants it gets a legend below the plot. The PNG is rendered at 2× and uses system fonts.

### Parameter files

```json
{
  "format": "sssp-benchmark-parameters",
  "version": 1,
  "name": "scaling-random-int",
  "sweep": "size",
  "size": { "from": 10000, "to": 3000000, "steps": 6, "spacing": "log", "averageDegree": 4 },
  "density": { "vertexCount": 100000, "from": 2, "to": 64, "steps": 8 },
  "graph": { "type": "random", "integerWeights": true, "directed": true, "connected": true, "minWeight": 1, "maxWeight": 100, "seed": 42 },
  "algorithms": ["dijkstra", "duan"],
  "queues": ["binary_heap", "fibonacci_heap", "custom_binary_heap"],
  "repetitions": 5,
  "timing": "sequential",
  "chart": { "statistic": "median", "measure": "time", "xLog": true, "yLog": true }
}
```

Only `format` and `version` are required; a missing field keeps the form's current value. Both sweeps are stored, and `sweep` picks the one that runs. Values must lie within the form's ranges (steps 1–20, `maxWeight` 1–10⁹, repetitions 1–10). The form always uses `minWeight` 1; a file with another minimum imports with a warning. `measure` is `time`, `perEdge` or `normalized`; `statistic` is `median`, `mean` or `min`.

## Code

| File | Responsibility |
|---|---|
| `js/main.js` | Routing between views (`#/visualize`, `#/benchmark`), theme switch, backend connection |
| `config.js` | Default API address (`window.spConfig`); empty here, generated by `tools/serve_frontend.py` |
| `js/api.js` | Fetch wrapper; turns the backend error JSON into `ApiError` |
| `js/icons.js` | Inline SVG icon set; `data-icon="name"` elements are filled at start-up |
| `js/graph-model.js` | Editable graph (vertices with positions, edges) with undo/redo history; emits `structure` / `position` changes |
| `js/sliders.js` | Range sliders: single value with a live readout, and the two-handle min–max pair |
| `js/layout.js` | Initial grid, circle and force layouts (the backend returns no coordinates) |
| `js/graph-canvas.js` | Cytoscape rendering and stylesheet (built from CSS variables), editing tools, action popover, weight editor |
| `js/trace.js` | Replays the step trace into a state (distances, predecessors, queue, settled vertices) and describes each step |
| `js/duan-trace.js` | The same for Duan: also rebuilds the call stack (each call's bound, sources, pivots, W, batch and its own D) |
| `js/visualizer.js` | Visualize view controller: tiles, generator, playback, HUD. Holds the display metadata for algorithms and queues (`ALGORITHM_META`, `QUEUE_META`, `PLANNED_*`) |
| `js/line-chart.js` | SVG line chart with whiskers, direct labels, a crosshair tooltip and highlight of the line under the pointer |
| `js/benchmark.js` | Benchmark view controller: sweep planning, running, verdict, table, exports, parameter import/export |
| `js/bench-params.js` | Parameter file format: validation of imported files, file names |
| `js/chart-export.js` | Turns a rendered chart into a standalone SVG (computed styles inlined, legend) or a PNG |

**New algorithm or queue in the backend**: it appears automatically from the catalog. To give it a proper icon and short label, add an entry to `ALGORITHM_META` or `QUEUE_META`. A new algorithm also needs a trace replay like `trace.js` / `duan-trace.js`; `Visualizer` picks one by the simulation's `algorithm`. Remove its `PLANNED_*` placeholder once it's real. Until the backend marks it `traceable`, it stays a *soon* tile in Visualize but already runs in Benchmark.

**Theme colours**: all colours are CSS variables in `css/style.css`. The Cytoscape stylesheet reads them through `GraphCanvas.stylesheet()`, so changing a variable updates the graph too.

**Debugging**: open the app with `?debug` to expose the view controllers as `window.sp`. For example, `sp.visualize.controller.canvas.cy` is the Cytoscape instance.
