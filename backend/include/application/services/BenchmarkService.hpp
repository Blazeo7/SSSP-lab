#pragma once

#include <cstddef>
#include <mutex>
#include <vector>

#include "application/algorithms/AlgorithmConfig.hpp"
#include "application/graphs/GraphGenerator.hpp"

namespace sp {

struct BenchmarkVariant {
  AlgorithmType algorithm;
  PriorityQueueType queue;
};

struct BenchmarkConfig {
  // Graph family; `vertex_count` is overwritten by each entry of `vertex_counts`.
  GeneratorConfig graph;
  std::vector<int> vertex_counts;
  std::vector<BenchmarkVariant> variants;
  int repetitions{5};
  // Worker threads for the repetitions; 0 = one per available core (see benchmarkWorkerCpus).
  // Sequential by default: parallel workers share L3 and memory bandwidth, which inflates timings.
  int threads{1};
};

struct BenchmarkMeasurement {
  BenchmarkVariant variant;
  int vertex_count{0};
  std::size_t edge_count{0};
  std::vector<double> times_ms;
  double mean_ms{0.0};
  double median_ms{0.0};
  double min_ms{0.0};
  double max_ms{0.0};
  double stddev_ms{0.0};
  // Distances equal those of the first variant on the same graph (sanity check of the speedup).
  bool matches_reference{true};
};

struct BenchmarkResult {
  std::vector<BenchmarkMeasurement> measurements;
  // Worker threads actually used (the requested count capped by the available cores).
  int threads{1};
};

// Half-open range [begin, end) of repetition indices run by one worker.
struct IterationRange {
  int begin;
  int end;
};

// Splits `iterations` into contiguous ranges, one per worker; the first ranges take the remainder.
// Never returns more ranges than iterations, and always at least one.
[[nodiscard]] std::vector<IterationRange> splitIterations(int iterations, int workers);

class BenchmarkService {
 public:
  BenchmarkService();

  // Runs every variant on the same generated graph for each size, source vertex 0.
  // The repetitions of a variant are split across worker threads, each pinned to its own physical
  // core and owning its own algorithm instance over the shared read-only graph. Every worker does
  // one untimed warm-up run, waits for the others, then times `runFast()` for its iteration range.
  // Benchmarks are serialized so concurrent requests don't distort each other's timings.
  [[nodiscard]] BenchmarkResult run(const BenchmarkConfig& config);

 private:
  std::mutex mutex_;
  std::vector<int> worker_cpus_;
};

}  // namespace sp
