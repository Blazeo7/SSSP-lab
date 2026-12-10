# frontend/CLAUDE.md

`frontend/` is a static UI: plain ES modules with no build step and no npm (Node isn't installed). The graph is drawn with Cytoscape.js, vendored in `frontend/vendor/`; the benchmark chart is hand-built SVG. Serve it with `python3 -m http.server 5173 -d frontend`. It talks to the API at `http://127.0.0.1:8080/api` by default. See `frontend/README.md` for the module map.

- **Look**: dark black/red theme by default, with a light theme switch. All colours are CSS variables, and the Cytoscape stylesheet is built from them. The UI is terse and icon-led; keep explanatory text out of it.
- **Catalog-driven**: algorithms, queues and generator families come from the backend catalog. Icons and short labels live in `ALGORITHM_META` / `QUEUE_META` in `frontend/js/visualizer.js`. Planned but missing entries (`PLANNED_*`) and catalog algorithms with `traceable: false` show as disabled "soon" tiles in Visualize. A new algorithm also needs a trace replay: `frontend/js/trace.js` (Dijkstra) and `frontend/js/duan-trace.js` (Duan's call stack) turn steps into the state the canvas and HUD draw.
- **Debugging**: `?debug` in the URL exposes the controllers as `window.sp`.
- Benchmarks send one request per sweep point, so the UI can show progress and stop a run.
