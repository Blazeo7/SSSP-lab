# SSSP Lab

Single-source shortest paths: step-by-step visualization and benchmarks.
GAL school project that checks a recent claim of beating Dijkstra's time bound.

- **Algorithms:** Dijkstra; Duan et al. (a fast version for benchmarks and a readable, step-traced one for the visualizer)
- **Priority queues:** our own indexed binary heap, Boost binary heap, Boost Fibonacci heap

## Run

Needs Linux (the backend pins benchmark threads with Linux APIs), CMake, a C++20 compiler,
Boost.Heap (header-only, system install) and Python 3. The UI runs in any modern browser.
GoogleTest, cpp-httplib and nlohmann/json are fetched on the first configure.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build                                  # tests

./build/backend/shortest_path_backend --port 8080       # REST API at http://127.0.0.1:8080/api
python3 -m http.server 5173 -d frontend                 # UI at http://127.0.0.1:5173
```

### Nix

```sh
nix run              # backend + UI under process-compose
nix run .#test       # tests
nix develop          # shell with CMake, Boost, Python and process-compose
nix build .#appimage # the same launcher as one file that runs on Linux without Nix
```

`nix build .#appimage` leaves the AppImage behind the `result` symlink. Copy it out with
`cp -L result sssp-lab.AppImage`, then move that one file to any x86-64 Linux machine and run
`./sssp-lab.AppImage`. It needs unprivileged user namespaces; without FUSE, add `--appimage-extract-and-run`.

The launcher (`nix run -- …` or `./sssp-lab.AppImage …`) takes `--backend-host`, `--backend-port`,
`--frontend-host`, `--frontend-port` and `--api-url`; `--help` lists the defaults. Other arguments go to
process-compose, e.g. `-t=false` runs without its TUI. The UI calls the API on the host it was loaded
from, so `--backend-host 0.0.0.0` makes both reachable from other machines.

## Visualize

Step through an algorithm on a small graph. Draw or generate the graph, pick the algorithm and queue,
then play, step or seek. The queue contents, distances and predecessors update at each step.

![Visualize](docs/screenshots/visualize.png)

## Benchmark

Time every (algorithm × queue) variant on generated graphs of growing size or density.
Shows a chart, the fitted growth exponent, a comparison at the largest size and a table of measurements.
All variants are checked against the same distances. Results export to CSV or JSON, and the chart to SVG or PNG.
The benchmark parameters can be saved to a file and imported again, so a run can be repeated exactly.

![Benchmark](docs/screenshots/benchmark.png)

## More

- [backend/architecture.md](backend/architecture.md): layers, endpoints, design
- [frontend/README.md](frontend/README.md): UI controls and module map

## License

[MIT](LICENSE). Third-party code keeps its own license:
[Boost.Heap](https://www.boost.org/LICENSE_1_0.txt) (BSL-1.0),
[cpp-httplib](https://github.com/yhirose/cpp-httplib) (MIT),
[nlohmann/json](https://github.com/nlohmann/json) (MIT),
[GoogleTest](https://github.com/google/googletest) (BSD-3-Clause, tests only),
[Cytoscape.js](https://github.com/cytoscape/cytoscape.js) (MIT, in `frontend/vendor/`).
