// Fixed benchmark for docs/speed_progress.md. Built against any revision by measure.sh, so it only
// uses APIs that every Duan revision has: GraphGenerator, Graph, Dijkstra<Q, Sink>, Duan<Q>.
//
// For each graph: one warm-up run, then `runs` timed runFast() calls; prints the median in ms.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "application/graphs/GraphGenerator.hpp"
#include "domain/algorithms/dijkstra/Dijkstra.hpp"
#include "domain/algorithms/duan/Duan.hpp"
#include "domain/priority_queue/BoostBinaryHeap.hpp"
#include "domain/priority_queue/BoostFibonacciHeap.hpp"
#include "domain/priority_queue/CustomBinaryHeap.hpp"

namespace {

using Custom = sp::CustomBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;
using Binary = sp::BoostBinaryHeap<sp::QueueEntry, sp::QueueEntryCompare>;
using Fibonacci = sp::BoostFibonacciHeap<sp::QueueEntry, sp::QueueEntryCompare>;

template <typename Algorithm>
double medianMs(Algorithm& algorithm, int runs) {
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

struct Family {
  std::string name;
  sp::GeneratorConfig config;
};

}  // namespace

int main(int argc, char** argv) {
  const int vertices = argc > 1 ? std::atoi(argv[1]) : 1'000'000;
  const int runs = argc > 2 ? std::atoi(argv[2]) : 5;

  std::vector<Family> families(3);
  families[0].name = "random, int weights";
  families[1].name = "random, float weights";
  families[1].config.integer_weights = false;
  families[2].name = "grid, int weights";
  families[2].config.type = sp::GraphGeneratorType::Grid;
  for (auto& family : families) {
    family.config.vertex_count = vertices;
    family.config.average_degree = 4.0;
  }

  std::printf("| Graph | Dijkstra custom | Duan custom | Duan Boost binary | Duan Boost Fibonacci |\n");
  std::printf("|---|---|---|---|---|\n");
  for (const auto& family : families) {
    const sp::GraphConfig edges = sp::GraphGenerator::generate(family.config);
    sp::Graph graph(edges.vertex_count, edges.directed);
    for (const auto& edge : edges.edges) {
      graph.add_edge(edge.from, edge.to, edge.weight);
    }
    // CSR adjacency (newer revisions). The generic lambda makes the check dependent, so revisions
    // without finalize() still compile.
    [](auto& g) {
      if constexpr (requires { g.finalize(); }) {
        g.finalize();
      }
    }(graph);
    const auto shared = std::make_shared<const sp::Graph>(std::move(graph));

    sp::Dijkstra<Custom> dijkstra(shared, Custom{}, sp::NullCommandSink{}, 0);
    sp::Duan<Custom> duan_custom(shared, Custom{}, 0);
    sp::Duan<Binary> duan_binary(shared, Binary{}, 0);
    sp::Duan<Fibonacci> duan_fibonacci(shared, Fibonacci{}, 0);

    const double reference = medianMs(dijkstra, runs);
    const double custom = medianMs(duan_custom, runs);
    const double binary = medianMs(duan_binary, runs);
    const double fibonacci = medianMs(duan_fibonacci, runs);
    if (duan_custom.distances() != dijkstra.distances()) {
      std::fprintf(stderr, "distance mismatch on %s\n", family.name.c_str());
      return 1;
    }
    std::printf("| %s | %.0f | %.0f | %.0f | %.0f |\n", family.name.c_str(), reference, custom, binary,
                fibonacci);
  }
  return 0;
}
