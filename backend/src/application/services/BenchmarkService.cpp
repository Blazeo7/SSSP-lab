#include "application/services/BenchmarkService.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>

#include "application/algorithms/AlgorithmFactory.hpp"

namespace sp {

namespace {

void computeStatistics(BenchmarkMeasurement& m) {
  if (m.times_ms.empty()) {
    return;
  }
  std::vector<double> sorted = m.times_ms;
  std::ranges::sort(sorted);

  const auto count = static_cast<double>(sorted.size());
  m.min_ms = sorted.front();
  m.max_ms = sorted.back();
  m.mean_ms = std::accumulate(sorted.begin(), sorted.end(), 0.0) / count;

  const std::size_t mid = sorted.size() / 2;
  m.median_ms = sorted.size() % 2 == 1 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2.0;

  double variance = 0.0;
  for (double t : sorted) {
    variance += (t - m.mean_ms) * (t - m.mean_ms);
  }
  m.stddev_ms = sorted.size() > 1 ? std::sqrt(variance / (count - 1.0)) : 0.0;
}

bool sameDistances(const std::vector<double>& a, const std::vector<double>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (std::isinf(a[i]) || std::isinf(b[i])) {
      if (a[i] != b[i]) return false;
      continue;
    }
    // Equal-length alternative paths may be summed in a different order.
    if (std::abs(a[i] - b[i]) > 1e-9 * std::max(1.0, std::abs(a[i]))) return false;
  }
  return true;
}

}  // namespace

BenchmarkResult BenchmarkService::run(const BenchmarkConfig& config) {
  std::lock_guard lock(mutex_);
  using Clock = std::chrono::steady_clock;

  BenchmarkResult result;

  for (int vertex_count : config.vertex_counts) {
    GeneratorConfig generator = config.graph;
    generator.vertex_count = vertex_count;
    const GraphConfig graph = GraphGenerator::generate(generator);

    std::vector<double> reference;

    for (const auto& variant : config.variants) {
      BenchmarkMeasurement m;
      m.variant = variant;
      m.vertex_count = vertex_count;
      m.edge_count = graph.edges.size();

      auto algorithm =
          AlgorithmFactory::create({variant.algorithm, variant.queue, 0}, buildGraph(graph));

      algorithm->runFast();  // warm-up: page faults, caches, allocator

      for (int r = 0; r < config.repetitions; ++r) {
        const auto start = Clock::now();
        algorithm->runFast();
        const auto end = Clock::now();
        m.times_ms.push_back(std::chrono::duration<double, std::milli>(end - start).count());
      }
      computeStatistics(m);

      if (reference.empty()) {
        reference = algorithm->distances();
      } else {
        m.matches_reference = sameDistances(reference, algorithm->distances());
      }

      result.measurements.push_back(std::move(m));
    }
  }

  return result;
}

}  // namespace sp
