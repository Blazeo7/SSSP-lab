// The experiments of docs/documentation.typ that the Benchmark UI can't run, because they set
// Duan's parameters k and t (the UI's benchmarks are in docs/benchmarks/). Results are in
// docs/data/. Same method as tools/speed/bench.cpp: one warm-up runFast(), then `runs` timed runs,
// median in ms. Prints CSV.
//
//   experiments params|twolevel|dense [runs]
//
// Build and run with tools/experiments/run.sh.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "application/graphs/GraphGenerator.hpp"
#include "domain/algorithms/dijkstra/Dijkstra.hpp"
#include "domain/algorithms/duan/Duan.hpp"
#include "domain/priority_queue/CustomBinaryHeap.hpp"

namespace {

using Custom = sp::CustomBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;

int runs = 5;

template <typename Algorithm>
double medianMs(Algorithm& algorithm) {
  algorithm.runFast();
  std::vector<double> times;
  for (int i = 0; i < runs; ++i) {
    const auto start = std::chrono::steady_clock::now();
    algorithm.runFast();
    times.push_back(
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  }
  std::ranges::sort(times);
  return times[times.size() / 2];
}

std::shared_ptr<const sp::Graph> build(const sp::GeneratorConfig& config, std::size_t& edges) {
  const sp::GraphConfig generated = sp::GraphGenerator::generate(config);
  sp::Graph graph(generated.vertex_count, generated.directed);
  for (const auto& edge : generated.edges) {
    graph.add_edge(edge.from, edge.to, edge.weight);
  }
  graph.finalize();
  edges = generated.edges.size();
  return std::make_shared<const sp::Graph>(std::move(graph));
}

void check(const std::vector<double>& a, const std::vector<double>& b) {
  if (a != b) {
    std::fprintf(stderr, "distance mismatch\n");
    std::exit(1);
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "params";
  if (argc > 2) runs = std::atoi(argv[2]);

  if (mode == "twolevel") {
    // Paper defaults vs. t chosen so that the recursion has two levels.
    std::printf("family,n,dijkstra_ms,duan_default_ms,k,t,duan_two_level_ms,t2\n");
    for (const int n : {100'000, 1'000'000, 3'000'000}) {
      for (int f = 0; f < 3; ++f) {
        sp::GeneratorConfig config;
        config.vertex_count = n;
        if (f == 1) config.integer_weights = false;
        if (f == 2) config.type = sp::GraphGeneratorType::Grid;
        std::size_t m = 0;
        const auto graph = build(config, m);
        sp::Dijkstra<Custom> reference(graph, Custom{}, sp::NullCommandSink{}, 0);
        const auto defaults = sp::DuanParameters::forVertexCount(n);
        const int log_n = static_cast<int>(std::ceil(std::log2(n)));
        const int t2 = (log_n + 1) / 2;
        sp::Duan<Custom> standard(graph, Custom{}, 0, defaults);
        sp::Duan<Custom> two(graph, Custom{}, 0, sp::DuanParameters{defaults.k, t2});
        const double a = medianMs(reference), b = medianMs(standard), c = medianMs(two);
        check(reference.distances(), standard.distances());
        check(reference.distances(), two.distances());
        const char* names[] = {"random_int", "random_float", "grid"};
        std::printf("%s,%d,%.2f,%.2f,%d,%d,%.2f,%d\n", names[f], n, a, b, defaults.k, defaults.t, c, t2);
        std::fflush(stdout);
      }
    }
  } else if (mode == "dense") {
    // Denser graphs than the UI's density benchmark: random graphs up to degree 1024 and larger
    // complete graphs, real weights, both with our heap.
    std::printf("family,n,degree,m,dijkstra_ms,duan_ms,ratio,levels\n");
    struct Point {
      sp::GraphGeneratorType type;
      int n;
      int degree;
    };
    std::vector<Point> points;
    for (const int d : {4, 16, 64, 256, 1024}) points.push_back({sp::GraphGeneratorType::Random, 100'000, d});
    for (const int d : {4, 16, 64, 128}) points.push_back({sp::GraphGeneratorType::Random, 1'000'000, d});
    for (const int n : {1000, 2000, 4000, 8000}) points.push_back({sp::GraphGeneratorType::Complete, n, n - 1});
    for (const auto& point : points) {
      sp::GeneratorConfig config;
      config.type = point.type;
      config.vertex_count = point.n;
      config.average_degree = point.degree;
      config.integer_weights = false;
      std::size_t m = 0;
      const auto graph = build(config, m);
      sp::Dijkstra<Custom> reference(graph, Custom{}, sp::NullCommandSink{}, 0);
      sp::Duan<Custom> duan(graph, Custom{}, 0, sp::DuanParameters::forVertexCount(point.n));
      const double a = medianMs(reference), b = medianMs(duan);
      check(reference.distances(), duan.distances());
      const bool complete = point.type == sp::GraphGeneratorType::Complete;
      std::printf("%s,%d,%d,%zu,%.2f,%.2f,%.2f,%d\n", complete ? "complete" : "random", point.n,
                  point.degree, m, a, b, b / a, duan.levels());
      std::fflush(stdout);
    }
  } else if (mode == "params") {
    // random graph, float weights, n = 10^6; Dijkstra (custom) is the reference
    sp::GeneratorConfig config;
    config.vertex_count = 1'000'000;
    config.integer_weights = false;
    std::size_t m = 0;
    const auto graph = build(config, m);
    sp::Dijkstra<Custom> reference(graph, Custom{}, sp::NullCommandSink{}, 0);
    std::printf("k,t,levels,duan_ms,dijkstra_ms\n");
    const double dijkstra = medianMs(reference);
    const auto defaults = sp::DuanParameters::forVertexCount(config.vertex_count);
    std::printf("# defaults k=%d t=%d\n", defaults.k, defaults.t);
    for (const int k : {1, 2, 3, 4, 6}) {
      for (const int t : {2, 3, 5, 7, 10, 14}) {
        sp::Duan<Custom> duan(graph, Custom{}, 0, sp::DuanParameters{k, t});
        const double ms = medianMs(duan);
        check(reference.distances(), duan.distances());
        std::printf("%d,%d,%d,%.2f,%.2f\n", k, t, duan.levels(), ms, dijkstra);
        std::fflush(stdout);
      }
    }
  }
  return 0;
}
