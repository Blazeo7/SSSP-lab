#include "application/services/BenchmarkService.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <latch>
#include <memory>
#include <numeric>
#include <thread>

#include "application/algorithms/AlgorithmFactory.hpp"
#include "application/services/CpuTopology.hpp"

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

double timeRun(IAlgorithm& algorithm) {
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  algorithm.runFast();
  const auto end = Clock::now();
  return std::chrono::duration<double, std::milli>(end - start).count();
}

}  // namespace

std::vector<IterationRange> splitIterations(int iterations, int workers) {
  workers = std::clamp(workers, 1, std::max(iterations, 1));
  const int base = iterations / workers;
  const int extra = iterations % workers;

  std::vector<IterationRange> ranges;
  ranges.reserve(static_cast<std::size_t>(workers));
  int begin = 0;
  for (int i = 0; i < workers; ++i) {
    const int end = begin + base + (i < extra ? 1 : 0);
    ranges.push_back({begin, end});
    begin = end;
  }
  return ranges;
}

BenchmarkService::BenchmarkService() : worker_cpus_(benchmarkWorkerCpus()) {}

BenchmarkResult BenchmarkService::run(const BenchmarkConfig& config) {
  std::lock_guard lock(mutex_);

  BenchmarkResult result;
  const int available = static_cast<int>(worker_cpus_.size());
  const std::vector<IterationRange> ranges = splitIterations(
      config.repetitions, config.threads > 0 ? std::min(config.threads, available) : available);
  result.threads = static_cast<int>(ranges.size());

  for (int vertex_count : config.vertex_counts) {
    GeneratorConfig generator = config.graph;
    generator.vertex_count = vertex_count;
    const GraphConfig graph = GraphGenerator::generate(generator);
    const auto shared = std::make_shared<const Graph>(buildGraph(graph));

    std::vector<double> reference;

    for (const auto& variant : config.variants) {
      BenchmarkMeasurement m;
      m.variant = variant;
      m.vertex_count = vertex_count;
      m.edge_count = graph.edges.size();

      m.times_ms.assign(static_cast<std::size_t>(config.repetitions), 0.0);

      // One instance per worker: the run state is written, only the graph is shared.
      std::vector<std::unique_ptr<IAlgorithm>> instances(ranges.size());
      std::vector<std::exception_ptr> errors(ranges.size());
      std::latch start(static_cast<std::ptrdiff_t>(ranges.size()));
      {
        std::vector<std::jthread> workers;
        workers.reserve(ranges.size());
        for (std::size_t i = 0; i < ranges.size(); ++i) {
          auto work = [&, i] {
            try {
              pinCurrentThread(worker_cpus_[i]);
              instances[i] = AlgorithmFactory::create({variant.algorithm, variant.queue, 0}, shared);
              instances[i]->runFast();  // warm-up: page faults, caches, allocator
            } catch (...) {
              errors[i] = std::current_exception();
            }
            start.arrive_and_wait();  // a failed worker still arrives so the others don't hang
            if (errors[i]) {
              return;
            }
            try {
              for (int r = ranges[i].begin; r < ranges[i].end; ++r) {
                m.times_ms[static_cast<std::size_t>(r)] = timeRun(*instances[i]);
              }
            } catch (...) {
              errors[i] = std::current_exception();
            }
          };
          try {
            workers.emplace_back(work);
          } catch (...) {
            start.count_down(static_cast<std::ptrdiff_t>(ranges.size() - i));
            throw;
          }
        }
      }  // joins the workers
      for (const auto& error : errors) {
        if (error) {
          std::rethrow_exception(error);
        }
      }
      computeStatistics(m);

      const std::vector<double>& distances = instances.front()->distances();
      m.matches_reference = std::ranges::all_of(instances, [&](const auto& instance) {
        return sameDistances(distances, instance->distances());
      });
      if (reference.empty()) {
        reference = distances;
      } else if (!sameDistances(reference, distances)) {
        m.matches_reference = false;
      }

      result.measurements.push_back(std::move(m));
    }
  }

  return result;
}

}  // namespace sp
